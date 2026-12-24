#include "gauntlet/engine/core/resource.hpp"
#include "gauntlet/engine/core/asset_registry.hpp"
#include "gauntlet/engine/core/file.hpp"
#include "gauntlet/engine/core/json.hpp"
#include "gauntlet/engine/core/log.hpp"
#include "gauntlet/engine/core/macros.hpp"
#include "gauntlet/engine/containers/hash_map.hpp"

#include <cereal/archives/json.hpp>

#include <algorithm>
#include <chrono>
#include <deque>
#include <fstream>
#include <sstream>

const char* ResourceStateName(ResourceState state)
{
	switch (state)
	{
	case ResourceState::UNLOADED: return "Unloaded";
	case ResourceState::LOADED: return "Loaded";
	case ResourceState::FAILED: return "Failed";
	case ResourceState::MISSING: return "Missing";
	}
	return "?";
}

const char* ResourceOriginName(ResourceOrigin origin)
{
	switch (origin)
	{
	case ResourceOrigin::FILE: return "File";
	case ResourceOrigin::SUBRESOURCE: return "Inline";
	case ResourceOrigin::MEMORY: return "Memory";
	}
	return "?";
}

const char* ResourceEventKindName(ResourceEvent::Kind kind)
{
	switch (kind)
	{
	case ResourceEvent::Kind::LOAD: return "Load";
	case ResourceEvent::Kind::UNLOAD: return "Unload";
	case ResourceEvent::Kind::FAIL: return "Fail";
	case ResourceEvent::Kind::MISSING: return "Missing";
	case ResourceEvent::Kind::RELOAD: return "Reload";
	case ResourceEvent::Kind::SAVE: return "Save";
	case ResourceEvent::Kind::CREATE: return "Create";
	case ResourceEvent::Kind::LEAK: return "Leak";
	}
	return "?";
}

namespace
{
	constexpr SizeType MAX_EVENTS = 4096;

	struct Entry
	{
		AssetId id;
		const ResourceTypeInfo* info = nullptr;
		void* data = nullptr;
		ResourceState state = ResourceState::UNLOADED;
		ResourceOrigin origin = ResourceOrigin::FILE;
		String path;
		String container;	// inline resources: the .gameobject or .scene they live in
		String name;		// and their name there
		u32 generation = 1;
		u32 refCount = 0;
		List<std::pair<ResourceOwner, u32>> holders;
		f64 loadedAt = 0.0;
		f64 loadMs = 0.0;
		SizeType bytes = 0;
		bool pendingUnload = false;
		bool inUse = false;
	};

	// Never freed: a Resource in a static released after Shutdown (or at exit) still finds it.
	struct CacheState
	{
		// A deque, so entries stay put while a load (a material loading its shader) adds more.
		std::deque<Entry> slots;
		List<u32> freeSlots;
		HashMap<AssetId, u32> byId;
		List<u32> pending;
		HashMap<TypeId, ResourceTypeInfo> types;

		List<String> owners{ "(unknown)" };
		HashMap<String, ResourceOwner> ownerIds;
		List<ResourceOwner> ownerStack;

		List<ResourceEvent> events;
		SizeType eventHead = 0;

		std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
		u64 frame = 0;
		u64 revision = 1;
		bool closed = false;
	};

	CacheState& S()
	{
		static CacheState* s = new CacheState();
		return *s;
	}

	f64 Now()
	{
		return std::chrono::duration<f64>(std::chrono::steady_clock::now() - S().start).count();
	}

	Entry* Get(ResourceHandle handle)
	{
		auto& s = S();
		if (!handle.IsValid() || handle.index >= s.slots.size())
			return nullptr;
		Entry& e = s.slots[handle.index];
		return e.inUse && e.generation == handle.generation ? &e : nullptr;
	}

	void Record(ResourceEvent::Kind kind, const Entry& e, ResourceOwner owner, f64 ms = 0.0)
	{
		auto& s = S();
		ResourceEvent ev;
		ev.kind = kind;
		ev.time = Now();
		ev.frame = s.frame;
		ev.id = e.id;
		ev.type = e.info ? e.info->name : String();
		ev.path = e.path;
		ev.owner = owner;
		ev.ms = ms;
		if (s.events.size() < MAX_EVENTS)
			s.events.push_back(std::move(ev));
		else
		{
			s.events[s.eventHead] = std::move(ev);
			s.eventHead = (s.eventHead + 1) % MAX_EVENTS;
		}
		s.revision++;
	}

	u32 NewSlot()
	{
		auto& s = S();
		u32 index;
		if (!s.freeSlots.empty())
		{
			index = s.freeSlots.back();
			s.freeSlots.pop_back();
		}
		else
		{
			index = static_cast<u32>(s.slots.size());
			s.slots.emplace_back();
		}
		Entry& e = s.slots[index];
		const u32 generation = e.generation;
		e = Entry();
		e.generation = generation;
		e.inUse = true;
		return index;
	}

	ResourceHandle HandleOf(u32 index)
	{
		return ResourceHandle{ index, S().slots[index].generation };
	}

	void AddHolder(Entry& e, ResourceOwner owner)
	{
		e.refCount++;
		for (auto& [o, count] : e.holders)
		{
			if (o == owner)
			{
				count++;
				return;
			}
		}
		e.holders.emplace_back(owner, 1);
	}

	void RemoveHolder(Entry& e, ResourceOwner owner)
	{
		if (e.refCount > 0)
			e.refCount--;
		for (SizeType i = 0; i < e.holders.size(); i++)
		{
			if (e.holders[i].first == owner)
			{
				if (--e.holders[i].second == 0)
					e.holders.erase(e.holders.begin() + i);
				return;
			}
		}
		// Released by an owner it never recorded (shouldn't happen); take it from the first.
		if (!e.holders.empty() && --e.holders[0].second == 0)
			e.holders.erase(e.holders.begin());
	}

	void DestroyData(Entry& e)
	{
		if (!e.data)
			return;
		if (e.state == ResourceState::LOADED && e.info->unload)
			e.info->unload(e.data);
		e.info->destroy(e.data);
		e.data = nullptr;
	}

	void FreeSlot(u32 index)
	{
		auto& s = S();
		Entry& e = s.slots[index];
		DestroyData(e);
		const auto it = s.byId.find(e.id);
		if (it != s.byId.end() && it->second == index)
			s.byId.erase(it);
		e.inUse = false;
		e.holders.clear();
		e.path.clear();
		e.generation = e.generation + 1 == 0 ? 1 : e.generation + 1;
		s.freeSlots.push_back(index);
	}

	// Loads [e]'s file into fresh data; on success swaps it in (unloading what was there).
	bool LoadInto(Entry& e, const String& path)
	{
		const auto start = std::chrono::steady_clock::now();
		void* data = e.info->create();
		const bool ok = e.info->load(path, data);
		const f64 ms = std::chrono::duration<f64, std::milli>(std::chrono::steady_clock::now() - start).count();
		if (!ok)
		{
			e.info->destroy(data);
			return false;
		}
		DestroyData(e);
		e.data = data;
		e.state = ResourceState::LOADED;
		e.loadedAt = Now();
		e.loadMs = ms;
		e.bytes = e.info->memory ? e.info->memory(data) : 0;
		return true;
	}

	// Reads [dataJson] into fresh data for an inline entry; on success swaps it in.
	bool LoadInlineData(Entry& e, const String& dataJson)
	{
		if (!e.info->loadInline)
			return false;
		const auto start = std::chrono::steady_clock::now();
		void* data = e.info->create();
		bool ok = false;
		try { ok = e.info->loadInline(dataJson, data); }
		catch (const std::exception& ex) { GAUNTLET_LOGE("Inline {} {}#{}: {}", e.info->name, e.container, e.name, ex.what()); }
		if (!ok)
		{
			e.info->destroy(data);
			return false;
		}
		DestroyData(e);
		e.data = data;
		e.state = ResourceState::LOADED;
		e.loadedAt = Now();
		e.loadMs = std::chrono::duration<f64, std::milli>(std::chrono::steady_clock::now() - start).count();
		e.bytes = e.info->memory ? e.info->memory(data) : 0;
		S().revision++;
		return true;
	}

	// Reads an inline entry from its container's "resources" section on disk.
	bool LoadInlineFromContainer(Entry& e)
	{
		const JsonDocument doc = JsonDocument::ParseFile(e.container);
		const String id = e.id.ToString();
		String dataJson;
		doc.Root()["resources"].ForEachElement([&](JsonValue entry)
		{
			if (dataJson.empty() && entry["uuid"].GetStringView() == id)
				dataJson = entry["data"].Write();
		});
		return !dataJson.empty() && LoadInlineData(e, dataJson);
	}

	// The payload of a loaded entry as JSON text, through its type's inline writer.
	String InlineDataJson(const Entry& e)
	{
		if (!e.info->saveInline || !e.data || e.state != ResourceState::LOADED)
			return String();
		std::ostringstream stream;
		{
			cereal::JSONOutputArchive ar(stream, cereal::JSONOutputArchive::Options::NoIndent());
			e.info->saveInline(ar, e.data);
		}
		const JsonDocument doc = JsonDocument::Parse(stream.str());
		return doc.Root()["data"].Write();
	}

	// Fills a new or missing entry for [id] from the registry.
	void Resolve(Entry& e, ResourceOwner owner)
	{
		const AssetRecord* rec = AssetRegistry::Find(e.id);
		if (!rec)
		{
			e.state = ResourceState::MISSING;
			GAUNTLET_LOGW("Missing {}: {} ({})", e.info->name, e.path.empty() ? String("no path") : e.path, e.id.ToString());
			Record(ResourceEvent::Kind::MISSING, e, owner);
			return;
		}

		e.path = rec->DisplayPath();
		if (rec->IsSubresource())
		{
			// Inline resources are read from their container (RESOURCE_SYSTEM.md, section 5).
			e.origin = ResourceOrigin::SUBRESOURCE;
			e.container = rec->path;
			e.name = rec->name;
			if (LoadInlineFromContainer(e))
			{
				Record(ResourceEvent::Kind::LOAD, e, owner, e.loadMs);
			}
			else
			{
				e.state = ResourceState::FAILED;
				GAUNTLET_LOGE("Failed to load inline {} {}", e.info->name, e.path);
				AssetRegistry::ReportLoadFailed(e.id, e.path);
				Record(ResourceEvent::Kind::FAIL, e, owner);
			}
			return;
		}

		if (!rec->type.empty() && rec->type != e.info->name)
			GAUNTLET_LOGW("{} is a {}, loaded as a {}", e.path, rec->type, e.info->name);

		if (LoadInto(e, rec->path))
		{
			GAUNTLET_LOGD("Loaded {} {} in {:.2f} ms", e.info->name, e.path, e.loadMs);
			Record(ResourceEvent::Kind::LOAD, e, owner, e.loadMs);
		}
		else
		{
			e.state = ResourceState::FAILED;
			GAUNTLET_LOGE("Failed to load {} {}", e.info->name, e.path);
			AssetRegistry::ReportLoadFailed(e.id, e.path);
			Record(ResourceEvent::Kind::FAIL, e, owner);
		}
	}
}

void ResourceCache::Initialize()
{
	S().closed = false;
}

void ResourceCache::Shutdown()
{
	auto& s = S();
	SizeType leaks = 0;
	for (u32 i = 0; i < s.slots.size(); i++)
	{
		Entry& e = s.slots[i];
		if (!e.inUse)
			continue;
		if (e.refCount > 0 && e.origin != ResourceOrigin::MEMORY)
		{
			leaks++;
			String holders;
			for (const auto& [owner, count] : e.holders)
				holders += (holders.empty() ? "" : ", ") + s.owners[owner] + " x" + std::to_string(count);
			GAUNTLET_LOGD("Still held at shutdown: {} {} ({})", e.info->name, e.path, holders);
			Record(ResourceEvent::Kind::LEAK, e, e.holders.empty() ? 0 : e.holders[0].first);
		}
		DestroyData(e);
		e.state = ResourceState::UNLOADED;
	}
	if (leaks)
		GAUNTLET_LOGI("{} resources were still held at shutdown (statics and editor state)", leaks);
	s.pending.clear();
	s.closed = true;
}

void ResourceCache::Collect()
{
	auto& s = S();
	s.frame++;
	if (s.closed || s.pending.empty())
		return;
	List<u32> pending;
	pending.swap(s.pending);
	for (u32 index : pending)
	{
		Entry& e = s.slots[index];
		if (!e.inUse || !e.pendingUnload)
			continue;
		e.pendingUnload = false;
		if (e.refCount > 0)
			continue;
		if (e.state == ResourceState::LOADED)
		{
			GAUNTLET_LOGD("Unloaded {} {}", e.info->name, e.path);
			Record(ResourceEvent::Kind::UNLOAD, e, 0);
		}
		FreeSlot(index);
	}
}

void ResourceCache::RegisterType(const ResourceTypeInfo& info)
{
	GAUNTLET_ASSERT(info.typeId != INVALID_TYPEID && info.create && info.destroy && info.load, "Incomplete resource type!");
	S().types[info.typeId] = info;
	for (const String& ext : info.extensions)
		AssetRegistry::RegisterExtension(ext, info.name, info.headerKind);
}

const ResourceTypeInfo* ResourceCache::FindType(TypeId typeId)
{
	auto& types = S().types;
	const auto it = types.find(typeId);
	return it != types.end() ? &it->second : nullptr;
}

const ResourceTypeInfo* ResourceCache::FindTypeByName(const String& name)
{
	for (const auto& [id, info] : S().types)
		if (info.name == name)
			return &info;
	return nullptr;
}

List<const ResourceTypeInfo*> ResourceCache::GetTypes()
{
	List<const ResourceTypeInfo*> types;
	for (const auto& [id, info] : S().types)
		types.push_back(&info);
	std::sort(types.begin(), types.end(), [](const ResourceTypeInfo* a, const ResourceTypeInfo* b) { return a->name < b->name; });
	return types;
}

ResourceHandle ResourceCache::Acquire(TypeId typeId, const AssetId& id, const String& pathHint, ResourceOwner owner)
{
	auto& s = S();
	if (s.closed || !id.IsValid())
		return ResourceHandle();
	const ResourceTypeInfo* info = FindType(typeId);
	if (!info)
	{
		GAUNTLET_LOGE("Resource type of {} isn't registered", pathHint.empty() ? id.ToString() : pathHint);
		return ResourceHandle();
	}

	const auto it = s.byId.find(id);
	if (it != s.byId.end())
	{
		Entry& e = s.slots[it->second];
		if (e.info != info)
		{
			GAUNTLET_LOGE("{} is a {}, not a {}", e.path, e.info->name, info->name);
			return ResourceHandle();
		}
		// It was missing: the asset may have appeared since (created, or the registry rescanned).
		if (e.state == ResourceState::MISSING && AssetRegistry::Find(id))
			Resolve(e, owner);
		AddHolder(e, owner);
		e.pendingUnload = false;
		return HandleOf(it->second);
	}

	const u32 index = NewSlot();
	Entry& e = s.slots[index];
	e.id = id;
	e.info = info;
	e.path = pathHint;
	s.byId[id] = index;
	Resolve(s.slots[index], owner);
	AddHolder(s.slots[index], owner);
	return HandleOf(index);
}

ResourceHandle ResourceCache::AcquirePath(TypeId typeId, const String& pathOrId, ResourceOwner owner)
{
	const AssetId id = AssetRegistry::Resolve(pathOrId);
	if (id.IsValid())
		return Acquire(typeId, id, pathOrId, owner);

	// Nothing at that path: remember the path so the reference isn't lost, under the id the file
	// would have until it gets a header.
	AssetRegistry::ReportPathLookupFailed(pathOrId, S().owners[owner]);
	const String normal = AssetRegistry::NormalizePath(pathOrId);
	if (AssetRegistry::GetHeaderKind(normal) == AssetHeaderKind::NAMED)
		return Acquire(typeId, AssetId::FromName(normal.substr(normal.find_last_of('/') + 1)), pathOrId, owner);
	return Acquire(typeId, AssetId::FromLegacyPath(normal), pathOrId, owner);
}

ResourceHandle ResourceCache::CreateMemory(TypeId typeId, void* data, const String& name, ResourceOwner owner)
{
	auto& s = S();
	const ResourceTypeInfo* info = FindType(typeId);
	if (s.closed || !info)
	{
		if (info)
			info->destroy(data);
		return ResourceHandle();
	}
	const u32 index = NewSlot();
	Entry& e = s.slots[index];
	e.id = AssetId::Generate();
	e.info = info;
	e.data = data;
	e.state = ResourceState::LOADED;
	e.origin = ResourceOrigin::MEMORY;
	e.path = name.empty() ? info->name + " (memory)" : name;
	e.loadedAt = Now();
	e.bytes = info->memory ? info->memory(data) : 0;
	s.byId[e.id] = index;
	Record(ResourceEvent::Kind::CREATE, e, owner);
	AddHolder(e, owner);
	return HandleOf(index);
}

void ResourceCache::AddRef(ResourceHandle handle, ResourceOwner owner)
{
	if (S().closed)
		return;
	if (Entry* e = Get(handle))
	{
		AddHolder(*e, owner);
		e->pendingUnload = false;
	}
}

void ResourceCache::Release(ResourceHandle handle, ResourceOwner owner)
{
	auto& s = S();
	if (s.closed)
		return;
	Entry* e = Get(handle);
	if (!e)
		return;
	RemoveHolder(*e, owner);
	if (e->refCount == 0 && !e->pendingUnload)
	{
		e->pendingUnload = true;
		s.pending.push_back(handle.index);
	}
}

void* ResourceCache::GetData(ResourceHandle handle, TypeId typeId)
{
	const Entry* e = Get(handle);
	if (!e || e->state != ResourceState::LOADED || e->info->typeId != typeId)
		return nullptr;
	return e->data;
}

ResourceState ResourceCache::GetState(ResourceHandle handle)
{
	const Entry* e = Get(handle);
	return e ? e->state : ResourceState::UNLOADED;
}

ResourceOrigin ResourceCache::GetOrigin(ResourceHandle handle)
{
	const Entry* e = Get(handle);
	return e ? e->origin : ResourceOrigin::FILE;
}

AssetId ResourceCache::GetId(ResourceHandle handle)
{
	const Entry* e = Get(handle);
	return e ? e->id : AssetId();
}

String ResourceCache::GetPath(ResourceHandle handle)
{
	const Entry* e = Get(handle);
	if (!e)
		return String();
	if (e->origin == ResourceOrigin::SUBRESOURCE)
		return e->container + "#" + e->name;
	if (e->origin != ResourceOrigin::MEMORY)
	{
		// The registry has the current path, even after a move.
		const String path = AssetRegistry::GetPath(e->id);
		if (!path.empty())
			return path;
	}
	return e->path;
}

bool ResourceCache::Save(ResourceHandle handle, const String& path, const AssetHeader* headerOverride)
{
	auto& s = S();
	Entry* e = Get(handle);
	if (!e || e->state != ResourceState::LOADED || !e->info->save)
		return false;

	const String target = AssetRegistry::NormalizePath(path);
	AssetHeader header;
	if (headerOverride)
		header = *headerOverride;
	else
	{
		header = AssetRegistry::HeaderForSave(target, e->info->name);
		const AssetRecord* own = AssetRegistry::Find(e->id);
		if (e->origin == ResourceOrigin::FILE && own && own->path == target)
			header.id = e->id;	// its own file: same id, also for one without a header yet
		// An inline resource saved as a file keeps its id, so every reference to it holds; its
		// container stops listing it (on disk once the container is saved again).
		if (e->origin == ResourceOrigin::SUBRESOURCE)
		{
			header.id = e->id;
			AssetRegistry::ForgetSubresource(e->id);
		}
	}
	header.type = e->info->name;

	if (!e->info->save(target, e->data, header))
	{
		GAUNTLET_LOGE("Failed to save {} {}", e->info->name, target);
		return false;
	}
	AssetRegistry::NotifySaved(target);
	Record(ResourceEvent::Kind::SAVE, *e, GetCurrentOwner());

	if (e->origin == ResourceOrigin::SUBRESOURCE && header.id == e->id)
	{
		e->origin = ResourceOrigin::FILE;
		e->path = target;
		e->container.clear();
		e->name.clear();
		s.revision++;
	}
	else if (e->origin == ResourceOrigin::MEMORY)
	{
		// The file now holds this data. If that file's asset is already loaded (a reimport), it is
		// reloaded so its users see the new data; otherwise this entry becomes the file's.
		const auto loaded = s.byId.find(header.id);
		if (loaded != s.byId.end() && loaded->second != handle.index)
			Reload(header.id);
		else
		{
			s.byId.erase(e->id);
			e->id = header.id;
			e->origin = ResourceOrigin::FILE;
			e->path = target;
			s.byId[e->id] = handle.index;
		}
	}
	return true;
}

bool ResourceCache::Reload(const AssetId& id)
{
	auto& s = S();
	const auto it = s.byId.find(id);
	if (it == s.byId.end())
		return false;
	Entry& e = s.slots[it->second];
	if (e.origin == ResourceOrigin::SUBRESOURCE)
	{
		if (!LoadInlineFromContainer(e))
		{
			GAUNTLET_LOGE("Failed to reload inline {} {}#{}", e.info->name, e.container, e.name);
			return false;
		}
		Record(ResourceEvent::Kind::RELOAD, e, GetCurrentOwner(), e.loadMs);
		return true;
	}
	const AssetRecord* rec = AssetRegistry::Find(id);
	if (!rec || rec->IsSubresource())
		return false;
	if (!LoadInto(e, rec->path))
	{
		GAUNTLET_LOGE("Failed to reload {} {}", e.info->name, rec->path);
		return false;
	}
	e.path = rec->DisplayPath();
	Record(ResourceEvent::Kind::RELOAD, e, GetCurrentOwner(), e.loadMs);
	return true;
}

// Inline resources -------------------------------------------------------------

ResourceHandle ResourceCache::CreateInline(TypeId typeId, void* data, const String& container, const String& name, ResourceOwner owner)
{
	auto& s = S();
	const ResourceTypeInfo* info = FindType(typeId);
	if (s.closed || !info || !info->inlineable)
	{
		if (info)
			info->destroy(data);
		return ResourceHandle();
	}
	const u32 index = NewSlot();
	Entry& e = s.slots[index];
	e.id = AssetId::Generate();
	e.info = info;
	e.data = data;
	e.state = ResourceState::LOADED;
	e.origin = ResourceOrigin::SUBRESOURCE;
	e.container = AssetRegistry::NormalizePath(container);
	e.name = name;
	e.loadedAt = Now();
	e.bytes = info->memory ? info->memory(data) : 0;
	s.byId[e.id] = index;
	s.revision++;
	Record(ResourceEvent::Kind::CREATE, e, owner);
	AddHolder(e, owner);
	return HandleOf(index);
}

ResourceHandle ResourceCache::CopyInline(ResourceHandle source, const String& container, const String& name, ResourceOwner owner)
{
	const Entry* src = Get(source);
	if (!src || !src->info->inlineable || !src->info->loadInline)
		return ResourceHandle();
	// Through JSON, so the copy owns its own GPU objects.
	const String json = InlineDataJson(*src);
	if (json.empty())
		return ResourceHandle();
	void* data = src->info->create();
	bool ok = false;
	try { ok = src->info->loadInline(json, data); }
	catch (const std::exception&) {}
	if (!ok)
	{
		src->info->destroy(data);
		return ResourceHandle();
	}
	return CreateInline(src->info->typeId, data, container, name, owner);
}

List<InlineResource> ResourceCache::GetInline(const String& container)
{
	auto& s = S();
	const String normal = AssetRegistry::NormalizePath(container);
	List<InlineResource> list;
	for (u32 i = 0; i < s.slots.size(); i++)
	{
		const Entry& e = s.slots[i];
		if (!e.inUse || e.origin != ResourceOrigin::SUBRESOURCE || e.container != normal || e.refCount == 0 || e.state != ResourceState::LOADED)
			continue;
		list.push_back({ HandleOf(i), e.id, e.info, e.name, e.data });
	}
	std::sort(list.begin(), list.end(), [](const InlineResource& a, const InlineResource& b) { return a.name < b.name; });
	return list;
}

String ResourceCache::WriteInline(const String& container)
{
	auto& s = S();
	String out = "[";
	for (const InlineResource& res : GetInline(container))
	{
		const String data = InlineDataJson(s.slots[res.handle.index]);
		if (data.empty())
			continue;
		JsonWriter writer;
		JsonMutValue root = writer.Root();
		root.Set("uuid", res.id.ToString());
		root.Set("type", res.info->name);
		root.Set("name", res.name);
		String entry = writer.Write(false);
		entry.insert(entry.size() - 1, ",\"data\":" + data);
		out += (out.size() > 1 ? "," : "") + entry;
	}
	return out + "]";
}

void ResourceCache::RestoreInline(const String& container, const String& resourcesJson)
{
	auto& s = S();
	const String normal = AssetRegistry::NormalizePath(container);
	const JsonDocument doc = JsonDocument::Parse(resourcesJson);
	doc.Root().ForEachElement([&](JsonValue entry)
	{
		AssetId id;
		if (!AssetId::Parse(entry["uuid"].GetStringView(), id))
			return;
		const ResourceTypeInfo* info = FindTypeByName(entry["type"].GetString());
		if (!info || !info->loadInline)
			return;
		const String dataJson = entry["data"].Write();

		const auto it = s.byId.find(id);
		if (it != s.byId.end())
		{
			Entry& e = s.slots[it->second];
			if (e.info != info)
				return;
			e.origin = ResourceOrigin::SUBRESOURCE;
			e.container = normal;
			e.name = entry["name"].GetString();
			// Unchanged data stays as it is (no new GPU objects on every undo).
			if (e.state != ResourceState::LOADED || InlineDataJson(e) != dataJson)
				LoadInlineData(e, dataJson);
			return;
		}

		const u32 index = NewSlot();
		Entry& e = s.slots[index];
		e.id = id;
		e.info = info;
		e.origin = ResourceOrigin::SUBRESOURCE;
		e.container = normal;
		e.name = entry["name"].GetString();
		s.byId[id] = index;
		if (LoadInlineData(s.slots[index], dataJson))
			Record(ResourceEvent::Kind::LOAD, s.slots[index], GetCurrentOwner(), s.slots[index].loadMs);
		else
			s.slots[index].state = ResourceState::FAILED;
		// Nothing holds it yet: unless the container's objects refer to it this frame, it goes.
		s.slots[index].pendingUnload = true;
		s.pending.push_back(index);
	});
}

String ResourceCache::UniqueInlineName(const String& container, const String& base)
{
	auto& s = S();
	const String normal = AssetRegistry::NormalizePath(container);
	auto taken = [&](const String& name)
	{
		for (const Entry& e : s.slots)
			if (e.inUse && e.origin == ResourceOrigin::SUBRESOURCE && e.container == normal && e.name == name)
				return true;
		return false;
	};
	if (!taken(base))
		return base;
	for (int i = 2;; i++)
	{
		const String name = base + " " + std::to_string(i);
		if (!taken(name))
			return name;
	}
}

String ResourceCache::GetContainer(ResourceHandle handle)
{
	const Entry* e = Get(handle);
	return e && e->origin == ResourceOrigin::SUBRESOURCE ? e->container : String();
}

void ResourceCache::SetContainer(ResourceHandle handle, const String& container)
{
	Entry* e = Get(handle);
	if (!e || e->origin != ResourceOrigin::SUBRESOURCE)
		return;
	const String normal = AssetRegistry::NormalizePath(container);
	if (e->container == normal)
		return;
	AssetRegistry::ForgetSubresource(e->id);	// the old container lists it until it is saved again
	e->container = normal;
	S().revision++;
}

void ResourceCache::RenameContainer(const String& from, const String& to)
{
	auto& s = S();
	const String src = AssetRegistry::NormalizePath(from);
	const String dst = AssetRegistry::NormalizePath(to);
	for (Entry& e : s.slots)
		if (e.inUse && e.origin == ResourceOrigin::SUBRESOURCE && e.container == src)
			e.container = dst;
	s.revision++;
}

void ResourceCache::Rebind()
{
	auto& s = S();
	SizeType rebound = 0;
	for (u32 i = 0; i < s.slots.size(); i++)
	{
		Entry& e = s.slots[i];
		if (!e.inUse || e.origin != ResourceOrigin::FILE || AssetRegistry::Find(e.id) || e.path.empty())
			continue;
		const AssetId id = AssetRegistry::Resolve(e.path);
		if (!id.IsValid() || id == e.id || s.byId.count(id))
			continue;
		s.byId.erase(e.id);
		e.id = id;
		s.byId[id] = i;
		if (e.state == ResourceState::MISSING)
			Resolve(e, 0);
		rebound++;
	}
	if (rebound)
	{
		s.revision++;
		GAUNTLET_LOGI("{} loaded resources took their new ids", rebound);
	}
}

ResourceOwner ResourceCache::GetOwner(const String& name)
{
	auto& s = S();
	const auto it = s.ownerIds.find(name);
	if (it != s.ownerIds.end())
		return it->second;
	const ResourceOwner owner = static_cast<ResourceOwner>(s.owners.size());
	s.owners.push_back(name);
	s.ownerIds[name] = owner;
	return owner;
}

const String& ResourceCache::GetOwnerName(ResourceOwner owner)
{
	auto& s = S();
	return owner < s.owners.size() ? s.owners[owner] : s.owners[0];
}

ResourceOwner ResourceCache::GetCurrentOwner()
{
	auto& s = S();
	return s.ownerStack.empty() ? 0 : s.ownerStack.back();
}

void ResourceCache::PushOwner(ResourceOwner owner)
{
	S().ownerStack.push_back(owner);
}

void ResourceCache::PopOwner()
{
	auto& s = S();
	if (!s.ownerStack.empty())
		s.ownerStack.pop_back();
}

void ResourceCache::ForEach(const std::function<void(const ResourceInfo&)>& fn)
{
	auto& s = S();
	for (u32 i = 0; i < s.slots.size(); i++)
	{
		const Entry& e = s.slots[i];
		if (!e.inUse)
			continue;
		ResourceInfo info;
		info.handle = HandleOf(i);
		info.id = e.id;
		info.type = e.info->name;
		info.path = GetPath(info.handle);
		info.state = e.state;
		info.origin = e.origin;
		info.refCount = e.refCount;
		info.holders = e.holders;
		info.loadedAt = e.loadedAt;
		info.loadMs = e.loadMs;
		info.bytes = e.bytes;
		info.pendingUnload = e.pendingUnload;
		fn(info);
	}
}

SizeType ResourceCache::GetCount()
{
	auto& s = S();
	return s.slots.size() - s.freeSlots.size();
}

List<ResourceEvent> ResourceCache::GetEvents()
{
	auto& s = S();
	List<ResourceEvent> events;
	events.reserve(s.events.size());
	for (SizeType i = 0; i < s.events.size(); i++)
		events.push_back(s.events[(s.eventHead + i) % s.events.size()]);
	return events;
}

u64 ResourceCache::GetRevision()
{
	return S().revision;
}

u64 ResourceCache::GetFrame()
{
	return S().frame;
}

f64 ResourceCache::GetTime()
{
	return Now();
}
