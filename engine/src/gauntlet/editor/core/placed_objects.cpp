#include "gauntlet/editor/core/placed_objects.hpp"
#include "gauntlet/editor/core/command.hpp"

#include <gauntlet/engine/core/asset_registry.hpp>
#include <gauntlet/engine/core/file.hpp>
#include <gauntlet/engine/core/json.hpp>
#include <gauntlet/engine/core/macros.hpp>
#include <gauntlet/framework/gameobject.hpp>

#include <yyjson.h>

#include <map>
#include <memory>

namespace
{
	struct MutDoc
	{
		yyjson_mut_doc* doc = nullptr;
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

	// A component as cereal writes a shared_ptr<ComponentBase>: its type and its "data".
	struct Component
	{
		String type;
		yyjson_mut_val* data = nullptr;
	};

	// An object in a document: its "asset" link and its components.
	struct Object
	{
		yyjson_mut_val* obj = nullptr;
		List<Component> components;
	};

	// Walks the whole document in order (cereal numbers polymorphic types by first appearance in
	// the archive, so the name is only on the first of each type), collecting every object
	// that has "className" and "components".
	void Collect(yyjson_mut_val* val, std::map<u64, String>& types, List<Object>& objects)
	{
		if (yyjson_mut_is_obj(val))
		{
			yyjson_mut_val* comps = yyjson_mut_obj_get(val, "components");
			const bool isObject = yyjson_mut_obj_get(val, "className") && yyjson_mut_is_arr(comps);
			Object object;
			object.obj = val;

			yyjson_mut_obj_iter it = yyjson_mut_obj_iter_with(val);
			yyjson_mut_val* key;
			while ((key = yyjson_mut_obj_iter_next(&it)))
			{
				yyjson_mut_val* child = yyjson_mut_obj_iter_get_val(key);
				if (isObject && child == comps)
				{
					yyjson_mut_arr_iter ait = yyjson_mut_arr_iter_with(comps);
					yyjson_mut_val* cmp;
					while ((cmp = yyjson_mut_arr_iter_next(&ait)))
					{
						if (!yyjson_mut_is_obj(cmp))
							continue;
						const u64 id = yyjson_mut_get_uint(yyjson_mut_obj_get(cmp, "polymorphic_id"));
						yyjson_mut_val* name = yyjson_mut_obj_get(cmp, "polymorphic_name");
						if (name && yyjson_mut_is_str(name))
							types[id] = String(yyjson_mut_get_str(name), yyjson_mut_get_len(name));
						yyjson_mut_val* wrapper = yyjson_mut_obj_get(cmp, "ptr_wrapper");
						yyjson_mut_val* data = wrapper ? yyjson_mut_obj_get(wrapper, "data") : nullptr;
						auto found = types.find(id);
						if (data && found != types.end())
							object.components.push_back({ found->second, data });
					}
					continue;
				}
				Collect(child, types, objects);
			}
			if (isObject)
				objects.emplace_back(std::move(object));
		}
		else if (yyjson_mut_is_arr(val))
		{
			yyjson_mut_arr_iter it = yyjson_mut_arr_iter_with(val);
			yyjson_mut_val* child;
			while ((child = yyjson_mut_arr_iter_next(&it)))
				Collect(child, types, objects);
		}
	}

	String Str(yyjson_mut_val* obj, const char* key)
	{
		yyjson_mut_val* v = obj ? yyjson_mut_obj_get(obj, key) : nullptr;
		return v && yyjson_mut_is_str(v) ? String(yyjson_mut_get_str(v), yyjson_mut_get_len(v)) : String();
	}

	// The k-th component of a type in an object.
	yyjson_mut_val* FindComponent(const Object& object, const String& type, SizeType nth)
	{
		for (const auto& c : object.components)
			if (c.type == type && nth-- == 0)
				return c.data;
		return nullptr;
	}

	// An object whose members are all numbers (a vector, quaternion or colour) is one value.
	bool IsAtomic(yyjson_mut_val* val)
	{
		if (!yyjson_mut_is_obj(val))
			return true;
		if (yyjson_mut_obj_size(val) == 0)
			return true;
		yyjson_mut_obj_iter it = yyjson_mut_obj_iter_with(val);
		yyjson_mut_val* key;
		while ((key = yyjson_mut_obj_iter_next(&it)))
			if (!yyjson_mut_is_num(yyjson_mut_obj_iter_get_val(key)))
				return false;
		return true;
	}

	// instance = merge(base, updated): fields of [instance] equal to [base] take [updated]'s.
	SizeType MergeFields(yyjson_mut_doc* doc, yyjson_mut_val* instance, yyjson_mut_val* base, yyjson_mut_val* updated)
	{
		SizeType changed = 0;
		yyjson_mut_obj_iter it = yyjson_mut_obj_iter_with(updated);
		yyjson_mut_val* key;
		while ((key = yyjson_mut_obj_iter_next(&it)))
		{
			const char* name = yyjson_mut_get_str(key);
			yyjson_mut_val* u = yyjson_mut_obj_iter_get_val(key);
			yyjson_mut_val* b = yyjson_mut_obj_get(base, name);
			yyjson_mut_val* i = yyjson_mut_obj_get(instance, name);
			if (!b || !i)
				continue; // a field the asset just gained, or the object's format lacks
			if (yyjson_mut_equals(b, u))
				continue; // the asset didn't change it
			if (!IsAtomic(u) && yyjson_mut_is_obj(b) && yyjson_mut_is_obj(i))
			{
				changed += MergeFields(doc, i, b, u);
				continue;
			}
			if (!yyjson_mut_equals(i, b))
				continue; // the object set its own value
			yyjson_mut_obj_replace(instance, yyjson_mut_strcpy(doc, name), yyjson_mut_val_mut_copy(doc, u));
			changed++;
		}
		return changed;
	}

	bool SameAsset(yyjson_mut_val* obj, const String& assetPath, const String& assetUuid)
	{
		const String uuid = Str(obj, "assetUuid");
		if (!uuid.empty() && !assetUuid.empty())
			return uuid == assetUuid;
		return AssetRegistry::NormalizePath(Str(obj, "asset")) == AssetRegistry::NormalizePath(assetPath);
	}
}

PlacedObjects::Result PlacedObjects::UpdateText(String& text, const String& assetPath, const String& baseText, const String& updatedText)
{
	Result result;
	MutDoc target, base, updated;
	if (!ParseMut(text, target) || !ParseMut(baseText, base) || !ParseMut(updatedText, updated))
		return result;

	std::map<u64, String> types;
	List<Object> baseObjects, updatedObjects, objects;
	Collect(yyjson_mut_doc_get_root(base.doc), types, baseObjects);
	types.clear();
	Collect(yyjson_mut_doc_get_root(updated.doc), types, updatedObjects);
	types.clear();
	Collect(yyjson_mut_doc_get_root(target.doc), types, objects);
	if (baseObjects.empty() || updatedObjects.empty())
		return result;
	const Object& b = baseObjects.front();
	const Object& u = updatedObjects.front();

	const String uuid = AssetRegistry::PersistentId(assetPath);
	for (const auto& object : objects)
	{
		if (!SameAsset(object.obj, assetPath, uuid))
			continue;
		SizeType fields = 0;
		std::map<String, SizeType> seen;
		for (const auto& cmp : u.components)
		{
			const SizeType nth = seen[cmp.type]++;
			yyjson_mut_val* bc = FindComponent(b, cmp.type, nth);
			yyjson_mut_val* ic = FindComponent(object, cmp.type, nth);
			if (bc && ic && yyjson_mut_is_obj(bc) && yyjson_mut_is_obj(ic) && yyjson_mut_is_obj(cmp.data))
				fields += MergeFields(target.doc, ic, bc, cmp.data);
		}
		if (fields > 0)
		{
			result.objects++;
			result.fields += fields;
		}
	}

	if (result.fields > 0)
	{
		size_t len = 0;
		char* out = yyjson_mut_write(target.doc, YYJSON_WRITE_PRETTY, &len);
		if (!out)
			return Result();
		text.assign(out, len);
		text += "\n";
		free(out);
	}
	return result;
}

PlacedObjects::Result PlacedObjects::UpdateOpenScene(const String& assetPath, const String& baseText, const String& updatedText)
{
	if (Scene::GetCurrentPath().empty())
		return Result();
	String text = Scene::SaveToString();
	const Result result = UpdateText(text, assetPath, baseText, updatedText);
	if (result.fields > 0)
	{
		Scene::LoadFromString(text);
		SceneUndo::MarkChanged(("Update objects from " + assetPath.substr(assetPath.find_last_of('/') + 1)).c_str());
	}
	return result;
}

PlacedObjects::Result PlacedObjects::UpdateSceneFiles(const String& assetPath, const String& baseText, const String& updatedText, List<String>* changedScenes)
{
	Result total;
	const AssetId id = AssetRegistry::Resolve(assetPath);
	if (!id.IsValid())
		return total;
	const String open = AssetRegistry::NormalizePath(Scene::GetCurrentPath());
	for (const AssetId& user : AssetRegistry::GetReferencedBy(id))
	{
		const String path = AssetRegistry::GetPath(user);
		if (path.size() < 6 || path.compare(path.size() - 6, 6, ".scene") != 0 || AssetRegistry::NormalizePath(path) == open)
			continue;
		String text = File::ReadTextFile(path);
		const Result result = UpdateText(text, assetPath, baseText, updatedText);
		if (result.fields == 0)
			continue;
		if (!WriteFileAtomic(path, text))
		{
			GAUNTLET_LOGW("Couldn't write {} while updating objects placed from {}", path, assetPath);
			continue;
		}
		AssetRegistry::NotifySaved(path);
		total.objects += result.objects;
		total.fields += result.fields;
		if (changedScenes)
			changedScenes->push_back(path);
	}
	return total;
}
