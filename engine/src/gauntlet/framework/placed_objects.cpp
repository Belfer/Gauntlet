#include "gauntlet/framework/placed_objects.hpp"

#include <gauntlet/engine/core/asset_registry.hpp>
#include <gauntlet/engine/core/file.hpp>
#include <gauntlet/engine/core/macros.hpp>
#include <gauntlet/engine/modules/script.hpp>
#include <gauntlet/framework/gameobject.hpp>

#include <yyjson.h>

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <map>
#include <memory>
#include <system_error>
#include <unordered_map>
#include <vector>

namespace
{
	constexpr u64 MSB = 0x80000000u;

	struct MutDoc
	{
		yyjson_mut_doc* doc = nullptr;
		MutDoc() = default;
		MutDoc(const MutDoc&) = delete;
		MutDoc& operator=(const MutDoc&) = delete;
		~MutDoc() { if (doc) yyjson_mut_doc_free(doc); }
	};

	bool ParseMut(const String& text, MutDoc& out)
	{
		const yyjson_read_flag flags = YYJSON_READ_ALLOW_COMMENTS | YYJSON_READ_ALLOW_TRAILING_COMMAS | YYJSON_READ_ALLOW_INF_AND_NAN;
		yyjson_doc* doc = yyjson_read(text.data(), text.size(), flags);
		if (!doc)
			return false;
		out.doc = yyjson_doc_mut_copy(doc, nullptr);
		yyjson_doc_free(doc);
		return out.doc != nullptr;
	}

	String Write(yyjson_mut_doc* doc)
	{
		size_t len = 0;
		char* out = yyjson_mut_write(doc, YYJSON_WRITE_PRETTY | YYJSON_WRITE_ALLOW_INF_AND_NAN, &len);
		if (!out)
			return String();
		String text(out, len);
		free(out);
		return text;
	}

	String Str(yyjson_mut_val* obj, const char* key)
	{
		yyjson_mut_val* v = yyjson_mut_is_obj(obj) ? yyjson_mut_obj_get(obj, key) : nullptr;
		return v && yyjson_mut_is_str(v) ? String(yyjson_mut_get_str(v), yyjson_mut_get_len(v)) : String();
	}

	bool IsPolymorphic(yyjson_mut_val* val)
	{
		return yyjson_mut_is_obj(val) && yyjson_mut_obj_get(val, "polymorphic_id") && yyjson_mut_obj_get(val, "ptr_wrapper");
	}

	// Cereal names a polymorphic type only where it first appears in an archive. Gives every
	// polymorphic value in [val] its name, so values can move between documents.
	void NameTypes(yyjson_mut_doc* doc, yyjson_mut_val* val, std::unordered_map<u64, String>& names)
	{
		if (yyjson_mut_is_obj(val))
		{
			if (IsPolymorphic(val))
			{
				const u64 id = yyjson_mut_get_uint(yyjson_mut_obj_get(val, "polymorphic_id"));
				const String name = Str(val, "polymorphic_name");
				if (!name.empty())
					names[id & ~MSB] = name;
				else
				{
					auto it = names.find(id & ~MSB);
					if (it != names.end())
						yyjson_mut_obj_put(val, yyjson_mut_str(doc, "polymorphic_name"), yyjson_mut_strncpy(doc, it->second.data(), it->second.size()));
				}
			}
			yyjson_mut_obj_iter it = yyjson_mut_obj_iter_with(val);
			yyjson_mut_val* key;
			while ((key = yyjson_mut_obj_iter_next(&it)))
				NameTypes(doc, yyjson_mut_obj_iter_get_val(key), names);
		}
		else if (yyjson_mut_is_arr(val))
		{
			yyjson_mut_arr_iter it = yyjson_mut_arr_iter_with(val);
			yyjson_mut_val* child;
			while ((child = yyjson_mut_arr_iter_next(&it)))
				NameTypes(doc, child, names);
		}
	}

	// Numbers types and pointers again in document order, as cereal would have written them:
	// a type's first appearance gets MSB|k and its name, later ones k alone; each pointer MSB|n.
	struct Renumber
	{
		yyjson_mut_doc* doc;
		std::unordered_map<String, u64> types;
		u64 pointers = 0;
		bool warned = false;

		void Walk(yyjson_mut_val* val)
		{
			if (yyjson_mut_is_obj(val))
			{
				if (IsPolymorphic(val))
				{
					// Rebuilt as cereal writes it: id, the name on a type's first use, the pointer.
					const String name = Str(val, "polymorphic_name");
					yyjson_mut_val* ptr = yyjson_mut_obj_get(val, "ptr_wrapper");
					yyjson_mut_obj_clear(val);
					auto it = types.find(name);
					if (it == types.end())
					{
						const u64 k = types.size() + 1;
						types.emplace(name, k);
						yyjson_mut_obj_add_uint(doc, val, "polymorphic_id", MSB | k);
						yyjson_mut_obj_add_strncpy(doc, val, "polymorphic_name", name.data(), name.size());
					}
					else
						yyjson_mut_obj_add_uint(doc, val, "polymorphic_id", it->second);
					yyjson_mut_obj_add_val(doc, val, "ptr_wrapper", ptr);
				}
				yyjson_mut_val* wrapper = yyjson_mut_obj_get(val, "ptr_wrapper");
				if (yyjson_mut_is_obj(wrapper))
				{
					yyjson_mut_val* id = yyjson_mut_obj_get(wrapper, "id");
					if (id && (yyjson_mut_get_uint(id) & MSB))
						yyjson_mut_obj_replace(wrapper, yyjson_mut_str(doc, "id"), yyjson_mut_uint(doc, MSB | ++pointers));
					else if (!warned)
					{
						GAUNTLET_LOGW("PlacedObjects: a shared pointer refers back to another one; renumbering leaves it as it was");
						warned = true;
					}
				}
				yyjson_mut_obj_iter it = yyjson_mut_obj_iter_with(val);
				yyjson_mut_val* key;
				while ((key = yyjson_mut_obj_iter_next(&it)))
					Walk(yyjson_mut_obj_iter_get_val(key));
			}
			else if (yyjson_mut_is_arr(val))
			{
				yyjson_mut_arr_iter it = yyjson_mut_arr_iter_with(val);
				yyjson_mut_val* child;
				while ((child = yyjson_mut_arr_iter_next(&it)))
					Walk(child);
			}
		}
	};

	// A component: its type, its key in overrides ("Light", "Light#1") and the polymorphic value.
	struct PlacedComponent
	{
		String type;
		String key;
		yyjson_mut_val* value = nullptr;

		yyjson_mut_val* Data() const
		{
			yyjson_mut_val* wrapper = yyjson_mut_obj_get(value, "ptr_wrapper");
			return wrapper ? yyjson_mut_obj_get(wrapper, "data") : nullptr;
		}
	};

	List<PlacedComponent> Components(yyjson_mut_val* arr)
	{
		List<PlacedComponent> out;
		std::map<String, SizeType> seen;
		yyjson_mut_arr_iter it = yyjson_mut_arr_iter_with(arr);
		yyjson_mut_val* cmp;
		while ((cmp = yyjson_mut_arr_iter_next(&it)))
		{
			if (!IsPolymorphic(cmp))
				continue;
			PlacedComponent c;
			c.type = Str(cmp, "polymorphic_name");
			const SizeType nth = seen[c.type]++;
			c.key = nth == 0 ? c.type : c.type + "#" + std::to_string(nth);
			c.value = cmp;
			out.push_back(c);
		}
		return out;
	}

	const PlacedComponent* Find(const List<PlacedComponent>& list, const String& key)
	{
		for (const auto& c : list)
			if (c.key == key)
				return &c;
		return nullptr;
	}

	// Components keep floats, and a hand-written 0.2 is the float a component writes as
	// 0.20000000298023224: reals are the same when they are the same float. Integers (ids)
	// compare exactly.
	bool Same(yyjson_mut_val* a, yyjson_mut_val* b)
	{
		if (yyjson_mut_is_num(a) && yyjson_mut_is_num(b))
		{
			if (yyjson_mut_is_real(a) || yyjson_mut_is_real(b))
				return static_cast<f32>(yyjson_mut_get_num(a)) == static_cast<f32>(yyjson_mut_get_num(b));
			return yyjson_mut_equals(a, b);
		}
		if (yyjson_mut_is_obj(a) && yyjson_mut_is_obj(b))
		{
			if (yyjson_mut_obj_size(a) != yyjson_mut_obj_size(b))
				return false;
			yyjson_mut_obj_iter it = yyjson_mut_obj_iter_with(a);
			yyjson_mut_val* key;
			while ((key = yyjson_mut_obj_iter_next(&it)))
			{
				yyjson_mut_val* other = yyjson_mut_obj_getn(b, yyjson_mut_get_str(key), yyjson_mut_get_len(key));
				if (!other || !Same(yyjson_mut_obj_iter_get_val(key), other))
					return false;
			}
			return true;
		}
		if (yyjson_mut_is_arr(a) && yyjson_mut_is_arr(b))
		{
			if (yyjson_mut_arr_size(a) != yyjson_mut_arr_size(b))
				return false;
			yyjson_mut_arr_iter ia = yyjson_mut_arr_iter_with(a), ib = yyjson_mut_arr_iter_with(b);
			yyjson_mut_val *x, *y;
			while ((x = yyjson_mut_arr_iter_next(&ia)) && (y = yyjson_mut_arr_iter_next(&ib)))
				if (!Same(x, y))
					return false;
			return true;
		}
		return yyjson_mut_equals(a, b);
	}

	// An object made only of numbers (a vector, quaternion or colour) is one value, like a list.
	bool IsAtomic(yyjson_mut_val* val)
	{
		if (!yyjson_mut_is_obj(val) || yyjson_mut_obj_size(val) == 0)
			return true;
		yyjson_mut_obj_iter it = yyjson_mut_obj_iter_with(val);
		yyjson_mut_val* key;
		while ((key = yyjson_mut_obj_iter_next(&it)))
			if (!yyjson_mut_is_num(yyjson_mut_obj_iter_get_val(key)))
				return false;
		return true;
	}

	bool Recurses(yyjson_mut_val* base, yyjson_mut_val* other)
	{
		return yyjson_mut_is_obj(base) && !IsAtomic(base) && yyjson_mut_is_obj(other);
	}

	// The members of [instance] that differ from [base] (null when none). A member [base] lacks
	// is kept whole; one [instance] lacks is left out (its format is older).
	yyjson_mut_val* Diff(yyjson_mut_doc* doc, yyjson_mut_val* instance, yyjson_mut_val* base)
	{
		yyjson_mut_val* out = nullptr;
		yyjson_mut_obj_iter it = yyjson_mut_obj_iter_with(instance);
		yyjson_mut_val* key;
		while ((key = yyjson_mut_obj_iter_next(&it)))
		{
			const char* name = yyjson_mut_get_str(key);
			yyjson_mut_val* i = yyjson_mut_obj_iter_get_val(key);
			yyjson_mut_val* b = yyjson_mut_obj_get(base, name);
			yyjson_mut_val* changed = nullptr;
			if (!b)
				changed = yyjson_mut_val_mut_copy(doc, i);
			else if (Recurses(b, i))
				changed = Diff(doc, i, b);
			else if (!Same(i, b))
				changed = yyjson_mut_val_mut_copy(doc, i);
			if (!changed)
				continue;
			if (!out)
				out = yyjson_mut_obj(doc);
			yyjson_mut_obj_add(out, yyjson_mut_strcpy(doc, name), changed);
		}
		return out;
	}

	// The reverse: [base] (a copy the caller owns) takes the values in [diff].
	void Apply(yyjson_mut_doc* doc, yyjson_mut_val* base, yyjson_mut_val* diff)
	{
		yyjson_mut_obj_iter it = yyjson_mut_obj_iter_with(diff);
		yyjson_mut_val* key;
		while ((key = yyjson_mut_obj_iter_next(&it)))
		{
			const char* name = yyjson_mut_get_str(key);
			yyjson_mut_val* d = yyjson_mut_obj_iter_get_val(key);
			yyjson_mut_val* b = yyjson_mut_obj_get(base, name);
			if (b && Recurses(b, d))
				Apply(doc, b, d);
			else if (b)
				yyjson_mut_obj_replace(base, yyjson_mut_strcpy(doc, name), yyjson_mut_val_mut_copy(doc, d));
			else
				yyjson_mut_obj_add(base, yyjson_mut_strcpy(doc, name), yyjson_mut_val_mut_copy(doc, d));
		}
	}

	// What an instance is compared with: its asset's components as the file has them, and a
	// default one for each component its class declares that the file lacks. Kept until the file
	// changes (or the scripts are registered again).
	struct Asset
	{
		std::filesystem::file_time_type time;
		MutDoc doc;
		String className;
		List<PlacedComponent> components;
	};

	std::unordered_map<String, std::unique_ptr<Asset>> g_assets;
	std::unordered_map<String, std::unique_ptr<Asset>> g_classOnly;	// by class, for objects whose asset is missing

	// A default component of a type as cereal writes it in a .gameobject ("" if no such type).
	const String& DefaultComponentText(const String& type)
	{
		static std::unordered_map<String, String> s_texts;
		auto found = s_texts.find(type);
		if (found != s_texts.end())
			return found->second;
		String text;
		if (const ComponentClassWrapper* cls = Script::FindComponentClass(type); cls && cls->make)
		{
			GameObjectData data;
			data.components.push_back(cls->make());
			text = GameObjectData::ToText(data);
		}
		return s_texts[type] = text;
	}

	void AddDeclared(Asset& asset)
	{
		if (!GameObject::IsRegistered(asset.className))
			return;
		for (const String& name : GameObject::GetClassMetaData(asset.className).components)
		{
			if (std::any_of(asset.components.begin(), asset.components.end(), [&name](const PlacedComponent& c) { return c.type == name; }))
				continue;
			MutDoc def;
			if (!ParseMut(DefaultComponentText(name), def))
				continue;
			std::unordered_map<u64, String> names;
			NameTypes(def.doc, yyjson_mut_doc_get_root(def.doc), names);
			yyjson_mut_val* object = yyjson_mut_obj_get(yyjson_mut_doc_get_root(def.doc), "gameobject");
			yyjson_mut_val* comps = yyjson_mut_is_obj(object) ? yyjson_mut_obj_get(object, "components") : nullptr;
			yyjson_mut_val* first = yyjson_mut_is_arr(comps) ? yyjson_mut_arr_get_first(comps) : nullptr;
			if (!IsPolymorphic(first))
				continue;
			PlacedComponent c;
			c.type = name;
			c.key = name;
			c.value = yyjson_mut_val_mut_copy(asset.doc.doc, first);
			asset.components.push_back(c);
		}
	}

	// Only the class's declared components: the base of an object whose asset can't be read.
	const Asset* ClassOnly(const String& className)
	{
		auto& slot = g_classOnly[className];
		if (!slot)
		{
			slot = std::make_unique<Asset>();
			slot->doc.doc = yyjson_mut_doc_new(nullptr);
			slot->className = className;
			AddDeclared(*slot);
		}
		return slot.get();
	}

	// Overrides of instances whose asset couldn't be read, by entity id, so saving the scene
	// before the asset comes back doesn't lose them.
	std::unordered_map<u64, String> g_unresolved;

	std::filesystem::file_time_type FileTime(const String& path)
	{
		std::error_code ec;
		const auto time = std::filesystem::last_write_time(std::filesystem::u8path(File::GetPath(path)), ec);
		return ec ? std::filesystem::file_time_type() : time;
	}

	const Asset* LoadAsset(const String& path)
	{
		if (path.size() < 11 || path.compare(path.size() - 11, 11, ".gameobject") != 0 || !File::Exists(path))
			return nullptr;
		const auto time = FileTime(path);
		auto found = g_assets.find(path);
		if (found != g_assets.end())
		{
			if (found->second && found->second->time == time)
				return found->second.get();
			g_assets.erase(found);
		}

		auto asset = std::make_unique<Asset>();
		asset->time = time;
		const String text = File::ReadTextFile(path);
		yyjson_mut_val* object = nullptr;
		if (ParseMut(text, asset->doc))
		{
			yyjson_mut_val* root = yyjson_mut_doc_get_root(asset->doc.doc);
			std::unordered_map<u64, String> names;
			NameTypes(asset->doc.doc, root, names);
			object = yyjson_mut_obj_get(root, "gameobject");
		}
		yyjson_mut_val* comps = yyjson_mut_is_obj(object) ? yyjson_mut_obj_get(object, "components") : nullptr;
		if (!yyjson_mut_is_arr(comps))
		{
			GAUNTLET_LOGW("Can't read the components of {}", path);
			g_assets[path] = nullptr;
			return nullptr;
		}
		asset->className = Str(object, "className");
		asset->components = Components(comps);
		AddDeclared(*asset);
		return (g_assets[path] = std::move(asset)).get();
	}

	// What [comps] (an object's components) change from [asset]: { components: { key: changed fields } }.
	// An instance has its asset's components: one it has beyond them isn't kept (with [warnAbout],
	// the object's name, it says so), and one it lacks comes back when the scene loads.
	yyjson_mut_val* BuildOverrides(yyjson_mut_doc* doc, yyjson_mut_val* comps, const Asset& asset, const String& warnAbout = String())
	{
		const List<PlacedComponent> own = Components(comps);
		yyjson_mut_val* changed = nullptr;
		for (const PlacedComponent& c : own)
		{
			const PlacedComponent* base = Find(asset.components, c.key);
			if (!base || base->type != c.type)
			{
				if (!warnAbout.empty())
					GAUNTLET_LOGW("{} has a {} that its asset doesn't: not kept, as objects placed in a scene keep their asset's components (add it to the asset)", warnAbout, c.type);
				continue;
			}
			yyjson_mut_val* mine = c.Data();
			yyjson_mut_val* theirs = base->Data();
			yyjson_mut_val* diff = nullptr;
			if (yyjson_mut_is_obj(mine) && yyjson_mut_is_obj(theirs))
				diff = Diff(doc, mine, theirs);
			else if (mine && (!theirs || !Same(mine, theirs)))
				diff = yyjson_mut_val_mut_copy(doc, mine);
			if (!diff)
				continue;
			if (!changed)
				changed = yyjson_mut_obj(doc);
			yyjson_mut_obj_add(changed, yyjson_mut_strncpy(doc, c.key.data(), c.key.size()), diff);
		}

		yyjson_mut_val* overrides = yyjson_mut_obj(doc);
		if (changed)
			yyjson_mut_obj_add_val(doc, overrides, "components", changed);
		return overrides;
	}

	// The asset an object was placed from, following its id if the file moved.
	String AssetPath(yyjson_mut_val* obj)
	{
		const String path = Str(obj, "asset");
		const String uuid = Str(obj, "assetUuid");
		return uuid.empty() ? path : AssetRegistry::FollowId(uuid, path);
	}

	u64 EntityIdOf(yyjson_mut_val* obj)
	{
		yyjson_mut_val* entity = yyjson_mut_obj_get(obj, "entity");
		return yyjson_mut_get_uint(yyjson_mut_is_obj(entity) ? yyjson_mut_obj_get(entity, "id") : nullptr);
	}

	List<yyjson_mut_val*> SceneObjects(yyjson_mut_doc* doc)
	{
		List<yyjson_mut_val*> out;
		yyjson_mut_val* scene = yyjson_mut_obj_get(yyjson_mut_doc_get_root(doc), "scene");
		yyjson_mut_val* objects = yyjson_mut_is_obj(scene) ? yyjson_mut_obj_get(scene, "gameObjects") : nullptr;
		yyjson_mut_arr_iter it = yyjson_mut_arr_iter_with(objects);
		yyjson_mut_val* obj;
		while (objects && (obj = yyjson_mut_arr_iter_next(&it)))
			if (yyjson_mut_is_obj(obj))
				out.push_back(obj);
		return out;
	}

	// Puts [value] under [key] where [before] is, keeping the member order cereal reads.
	void ReplaceKey(yyjson_mut_doc* doc, yyjson_mut_val* obj, const char* before, const char* key, yyjson_mut_val* value)
	{
		std::vector<std::pair<yyjson_mut_val*, yyjson_mut_val*>> members;
		yyjson_mut_obj_iter it = yyjson_mut_obj_iter_with(obj);
		yyjson_mut_val* k;
		while ((k = yyjson_mut_obj_iter_next(&it)))
			members.emplace_back(k, yyjson_mut_obj_iter_get_val(k));
		yyjson_mut_obj_clear(obj);
		for (const auto& [name, val] : members)
		{
			if (strcmp(yyjson_mut_get_str(name), before) == 0)
				yyjson_mut_obj_add(obj, yyjson_mut_str(doc, key), value);
			else
				yyjson_mut_obj_add(obj, name, val);
		}
	}

	String Finish(yyjson_mut_doc* doc)
	{
		Renumber renumber{ doc };
		renumber.Walk(yyjson_mut_doc_get_root(doc));
		return Write(doc);
	}
}

String PlacedObjects::Compact(const String& sceneText, Stats* stats)
{
	if (sceneText.find("\"asset\"") == String::npos)
		return sceneText;
	MutDoc target;
	if (!ParseMut(sceneText, target))
		return sceneText;
	yyjson_mut_doc* doc = target.doc;
	std::unordered_map<u64, String> names;
	NameTypes(doc, yyjson_mut_doc_get_root(doc), names);

	SizeType instances = 0, missing = 0;
	for (yyjson_mut_val* obj : SceneObjects(doc))
	{
		yyjson_mut_val* comps = yyjson_mut_obj_get(obj, "components");
		const String path = AssetPath(obj);
		if (!yyjson_mut_is_arr(comps) || path.empty())
			continue;
		const Asset* asset = LoadAsset(path);
		if (!asset || asset->className != Str(obj, "className"))
		{
			missing++;
			auto stashed = g_unresolved.find(EntityIdOf(obj));
			if (stashed == g_unresolved.end())
				continue; // kept whole: there's nothing to compare it with
			MutDoc overrides;
			if (!ParseMut(stashed->second, overrides))
				continue;
			ReplaceKey(doc, obj, "components", "overrides", yyjson_mut_val_mut_copy(doc, yyjson_mut_doc_get_root(overrides.doc)));
			continue;
		}

		yyjson_mut_val* overrides = BuildOverrides(doc, comps, *asset, Str(obj, "name"));
		ReplaceKey(doc, obj, "components", "overrides", overrides);
		instances++;
	}

	if (stats)
	{
		stats->instances = instances;
		stats->missing = missing;
	}
	return Finish(doc);
}

String PlacedObjects::Expand(const String& sceneText, Stats* stats)
{
	if (sceneText.find("\"overrides\"") == String::npos)
		return sceneText;
	MutDoc target;
	if (!ParseMut(sceneText, target))
		return sceneText;
	yyjson_mut_doc* doc = target.doc;
	std::unordered_map<u64, String> names;
	NameTypes(doc, yyjson_mut_doc_get_root(doc), names);

	SizeType instances = 0, missing = 0;
	for (yyjson_mut_val* obj : SceneObjects(doc))
	{
		yyjson_mut_val* overrides = yyjson_mut_obj_get(obj, "overrides");
		if (!yyjson_mut_is_obj(overrides))
			continue;
		const String path = AssetPath(obj);
		const String className = Str(obj, "className");
		const Asset* asset = LoadAsset(path);
		if (asset && asset->className == className)
		{
			instances++;
			g_unresolved.erase(EntityIdOf(obj));
		}
		else
		{
			GAUNTLET_LOGW("{} is placed from {}, which can't be read: it loads with its class's own components", Str(obj, "name"), path);
			g_unresolved[EntityIdOf(obj)] = [&] {
				yyjson_mut_doc* copy = yyjson_mut_doc_new(nullptr);
				yyjson_mut_doc_set_root(copy, yyjson_mut_val_mut_copy(copy, overrides));
				String text = Write(copy);
				yyjson_mut_doc_free(copy);
				return text;
			}();
			asset = ClassOnly(className);
			missing++;
		}

		// Scenes from before instances kept their asset's components list "added" ones (whole)
		// and "removed" ones: an added one the base has is read as its changes, others are dropped.
		yyjson_mut_val* changed = yyjson_mut_obj_get(overrides, "components");
		yyjson_mut_val* added = yyjson_mut_obj_get(overrides, "added");
		if (yyjson_mut_is_arr(added))
		{
			if (!yyjson_mut_is_obj(changed))
				changed = yyjson_mut_obj(doc);
			yyjson_mut_arr_iter ait = yyjson_mut_arr_iter_with(added);
			yyjson_mut_val* entry;
			while ((entry = yyjson_mut_arr_iter_next(&ait)))
			{
				const String type = Str(entry, "type");
				yyjson_mut_val* data = yyjson_mut_obj_get(entry, "data");
				if (Find(asset->components, type) && yyjson_mut_is_obj(data) && !yyjson_mut_obj_get(changed, type.c_str()))
					yyjson_mut_obj_add(changed, yyjson_mut_strncpy(doc, type.data(), type.size()), yyjson_mut_val_mut_copy(doc, data));
				else
					GAUNTLET_LOGW("{} added a {} in its scene: not kept, as objects placed in a scene keep their asset's components", Str(obj, "name"), type);
			}
		}

		yyjson_mut_val* comps = yyjson_mut_arr(doc);
		for (const PlacedComponent& base : asset->components)
		{
			yyjson_mut_val* value = yyjson_mut_val_mut_copy(doc, base.value);
			yyjson_mut_val* diff = yyjson_mut_is_obj(changed) ? yyjson_mut_obj_getn(changed, base.key.data(), base.key.size()) : nullptr;
			if (diff)
			{
				yyjson_mut_val* wrapper = yyjson_mut_obj_get(value, "ptr_wrapper");
				yyjson_mut_val* data = yyjson_mut_obj_get(wrapper, "data");
				if (yyjson_mut_is_obj(data) && yyjson_mut_is_obj(diff))
					Apply(doc, data, diff);
				else
					yyjson_mut_obj_put(wrapper, yyjson_mut_str(doc, "data"), yyjson_mut_val_mut_copy(doc, diff));
			}
			yyjson_mut_arr_append(comps, value);
		}
		ReplaceKey(doc, obj, "overrides", "components", comps);
	}

	if (stats)
	{
		stats->instances = instances;
		stats->missing = missing;
	}
	return Finish(doc);
}

void PlacedObjects::InvalidateAsset(const String& path)
{
	g_classOnly.clear();
	if (path.empty())
		g_assets.clear();
	else
		g_assets.erase(path);
}

SizeType PlacedObjects::SaveAsset(const String& path, const std::function<void()>& write)
{
	SizeType count = 0;
	if (!Scene::GetCurrentPath().empty())
	{
		const String normalized = AssetRegistry::NormalizePath(path);
		for (const GameObjectBase* obj : Scene::GetCurrent().GetGameObjects())
			if (!obj->GetAsset().empty() && AssetRegistry::NormalizePath(obj->GetAsset()) == normalized)
				count++;
	}
	if (count == 0)
	{
		write();
		GameObject::InvalidateAsset(path);
		return 0;
	}
	const String snapshot = Scene::SaveToString(); // overrides against the asset as it was
	write();
	GameObject::InvalidateAsset(path);
	Scene::LoadFromString(snapshot);
	return count;
}

namespace
{
	// An object's components as cereal writes them, under "gameobject".
	String ObjectText(const GameObjectBase& obj)
	{
		GameObjectData data;
		data.name = obj.GetName();
		data.className = obj.GetClassName();
		for (ComponentBase* cmp : obj.GetEntity().GetComponents())
			data.components.emplace_back(cmp, [](ComponentBase*) {});
		return GameObjectData::ToText(data);
	}

	const Asset* AssetOf(const GameObjectBase& obj)
	{
		if (obj.GetAsset().empty())
			return nullptr;
		const Asset* asset = LoadAsset(obj.GetAsset());
		return asset && asset->className == obj.GetClassName() ? asset : nullptr;
	}
}

String PlacedObjects::ObjectOverrides(const GameObjectBase& obj)
{
	const Asset* asset = AssetOf(obj);
	if (!asset || !obj.GetEntity().IsValid())
		return String();
	MutDoc target;
	if (!ParseMut(ObjectText(obj), target))
		return String();
	std::unordered_map<u64, String> names;
	NameTypes(target.doc, yyjson_mut_doc_get_root(target.doc), names);
	yyjson_mut_val* object = yyjson_mut_obj_get(yyjson_mut_doc_get_root(target.doc), "gameobject");
	yyjson_mut_val* comps = yyjson_mut_is_obj(object) ? yyjson_mut_obj_get(object, "components") : nullptr;
	if (!yyjson_mut_is_arr(comps))
		return String();
	yyjson_mut_doc_set_root(target.doc, BuildOverrides(target.doc, comps, *asset));
	return Write(target.doc);
}

bool PlacedObjects::Revert(GameObjectBase& obj, const String& component, const String& field)
{
	const Asset* asset = AssetOf(obj);
	if (!asset || !obj.GetEntity().IsValid())
		return false;
	MutDoc target;
	if (!ParseMut(ObjectText(obj), target))
		return false;
	yyjson_mut_doc* doc = target.doc;
	std::unordered_map<u64, String> names;
	NameTypes(doc, yyjson_mut_doc_get_root(doc), names);
	yyjson_mut_val* object = yyjson_mut_obj_get(yyjson_mut_doc_get_root(doc), "gameobject");
	yyjson_mut_val* comps = yyjson_mut_is_obj(object) ? yyjson_mut_obj_get(object, "components") : nullptr;
	if (!yyjson_mut_is_arr(comps))
		return false;

	List<SizeType> changed;
	const List<PlacedComponent> own = Components(comps);
	for (SizeType i = 0; i < own.size(); ++i)
	{
		const PlacedComponent& c = own[i];
		if (!component.empty() && c.key != component)
			continue;
		const PlacedComponent* base = Find(asset->components, c.key);
		yyjson_mut_val* mine = c.Data();
		yyjson_mut_val* theirs = base ? base->Data() : nullptr;
		if (!theirs || !mine)
			continue;
		if (field.empty())
		{
			if (Same(mine, theirs))
				continue;
			yyjson_mut_obj_put(yyjson_mut_obj_get(c.value, "ptr_wrapper"), yyjson_mut_str(doc, "data"), yyjson_mut_val_mut_copy(doc, theirs));
		}
		else
		{
			yyjson_mut_val* value = yyjson_mut_obj_getn(theirs, field.data(), field.size());
			yyjson_mut_val* current = yyjson_mut_obj_getn(mine, field.data(), field.size());
			if (!value || (current && Same(current, value)))
				continue;
			if (current)
				yyjson_mut_obj_replace(mine, yyjson_mut_strncpy(doc, field.data(), field.size()), yyjson_mut_val_mut_copy(doc, value));
			else
				yyjson_mut_obj_add(mine, yyjson_mut_strncpy(doc, field.data(), field.size()), yyjson_mut_val_mut_copy(doc, value));
		}
		changed.push_back(i);
	}
	if (changed.empty())
		return false;

	try
	{
		const GameObjectData loaded = GameObjectData::FromText(Write(doc));
		const auto& cmps = obj.GetEntity().GetComponents();
		for (SizeType i : changed)
			if (i < cmps.size() && i < loaded.components.size() && loaded.components[i])
				cmps[i]->Copy(*loaded.components[i]);
	}
	catch (std::exception& e)
	{
		GAUNTLET_LOGW("Couldn't revert {} to its asset: {}", obj.GetName(), e.what());
		return false;
	}
	return true;
}
