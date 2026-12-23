#pragma once

#include "gauntlet/engine/core/asset_id.hpp"
#include "gauntlet/engine/core/asset_header.hpp"
#include "gauntlet/engine/core/guard.hpp"
#include "gauntlet/engine/core/macros.hpp"
#include "gauntlet/engine/core/type.hpp"
#include "gauntlet/engine/containers/string.hpp"
#include "gauntlet/engine/containers/list.hpp"
#include "gauntlet/engine/containers/hash_map.hpp"

#include <functional>

namespace cereal { class JSONOutputArchive; }

// Resources: loaded asset data shared by everything that refers to it, kept in one ResourceCache.
// See RESOURCE_SYSTEM.md. A Resource<T> is a strong, refcounted handle; the asset it names is
// identified by its AssetId (persistent, stored in files), and the handle itself is a slot in the
// cache (index + generation), so getting the data is an array index, and a stale handle reads as
// nothing instead of another resource's data.

enum class ResourceState : u8
{
	UNLOADED,	// known, data not loaded (never seen by users of a handle)
	LOADED,
	FAILED,		// the file is there, its loader failed
	MISSING,	// no asset has this id (or path); the reference is kept so saving doesn't lose it
};

enum class ResourceOrigin : u8
{
	FILE,			// an asset file
	SUBRESOURCE,	// inline in another asset's file
	MEMORY,			// made at runtime (engine materials, script materials); never saved by reference
};

const char* ResourceStateName(ResourceState state);
const char* ResourceOriginName(ResourceOrigin origin);

struct ResourceHandle
{
	u32 index = 0;
	u32 generation = 0;	// 0: no resource

	constexpr bool IsValid() const { return generation != 0; }
	constexpr bool operator==(const ResourceHandle& o) const { return index == o.index && generation == o.generation; }
	constexpr bool operator!=(const ResourceHandle& o) const { return !(*this == o); }
};

// Who holds a reference, for the editor's resource view: "Scene main.scene / Barbarian",
// "GameObject Barrel.gameobject", "Script render.wren". 0 is "unknown".
using ResourceOwner = u32;

// Everything the cache needs to know about a resource type. Resource<T>::MakeTypeInfo fills the
// functions from the type's Load/Save/Unload; RegisterResourceType adds it to the cache and its
// extensions to the asset registry.
struct ResourceTypeInfo
{
	TypeId typeId = INVALID_TYPEID;
	String name;					// "Mesh"; also the header's "type"
	List<String> extensions;		// ".mesh"
	AssetHeaderKind headerKind = AssetHeaderKind::NONE;
	bool inlineable = false;		// its payload is JSON, so it can live inline in another asset

	void* (*create)() = nullptr;
	void (*destroy)(void* data) = nullptr;
	bool (*load)(const String& path, void* data) = nullptr;
	bool (*save)(const String& path, const void* data, const AssetHeader& header) = nullptr;
	void (*unload)(void* data) = nullptr;
	SizeType (*memory)(const void* data) = nullptr;	// optional estimate in bytes

	// Inline resources (RESOURCE_SYSTEM.md, section 5), for types whose payload is JSON: write the
	// payload into a container's archive as "data", and read it back from its JSON text.
	void (*saveInline)(cereal::JSONOutputArchive& ar, const void* data) = nullptr;
	bool (*loadInline)(const String& dataJson, void* data) = nullptr;
};

// A resource living inside a .gameobject or .scene ([container]) under [name].
struct InlineResource
{
	ResourceHandle handle;
	AssetId id;
	const ResourceTypeInfo* info = nullptr;
	String name;
	const void* data = nullptr;
};

// A snapshot of one cache entry, for views.
struct ResourceInfo
{
	ResourceHandle handle;
	AssetId id;
	String type;
	String path;				// display path, or the name of a memory resource
	ResourceState state = ResourceState::UNLOADED;
	ResourceOrigin origin = ResourceOrigin::FILE;
	u32 refCount = 0;
	List<std::pair<ResourceOwner, u32>> holders;
	f64 loadedAt = 0.0;			// seconds since the cache started
	f64 loadMs = 0.0;
	SizeType bytes = 0;
	bool pendingUnload = false;	// unreferenced, goes at the next Collect()
};

struct ResourceEvent
{
	enum class Kind : u8 { LOAD, UNLOAD, FAIL, MISSING, RELOAD, SAVE, CREATE, LEAK };

	Kind kind = Kind::LOAD;
	f64 time = 0.0;
	u64 frame = 0;
	AssetId id;
	String type;
	String path;
	ResourceOwner owner = 0;
	f64 ms = 0.0;
};

const char* ResourceEventKindName(ResourceEvent::Kind kind);

class ResourceCache
{
public:
	static void Initialize();
	// Unloads everything (GPU objects go while the context exists). Handles released later are
	// ignored: the cache itself is never freed.
	static void Shutdown();

	// Unloads what nothing refers to any more. Called at the end of every frame, so a scene change
	// (old objects released, new ones acquiring the same meshes in the same frame) reloads nothing.
	static void Collect();

	static void RegisterType(const ResourceTypeInfo& info);
	static const ResourceTypeInfo* FindType(TypeId typeId);
	static const ResourceTypeInfo* FindTypeByName(const String& name);
	static List<const ResourceTypeInfo*> GetTypes();

	// Takes a reference to the asset [id] as a [typeId], loading it if needed. [pathHint] is kept
	// for display when the id is missing. Always gives a handle for a valid id, even a missing one.
	static ResourceHandle Acquire(TypeId typeId, const AssetId& id, const String& pathHint, ResourceOwner owner);
	// By path or "uuid:..." text, resolved through the asset registry.
	static ResourceHandle AcquirePath(TypeId typeId, const String& pathOrId, ResourceOwner owner);
	// A resource made at runtime; the cache takes [data] (made by the type's create function).
	static ResourceHandle CreateMemory(TypeId typeId, void* data, const String& name, ResourceOwner owner);

	static void AddRef(ResourceHandle handle, ResourceOwner owner);
	static void Release(ResourceHandle handle, ResourceOwner owner);

	// The data, or null when the handle is stale or the resource isn't loaded (or is another type).
	static void* GetData(ResourceHandle handle, TypeId typeId);
	static ResourceState GetState(ResourceHandle handle);
	static ResourceOrigin GetOrigin(ResourceHandle handle);
	static AssetId GetId(ResourceHandle handle);
	static String GetPath(ResourceHandle handle);

	// Saves the resource's data to [path] with its header. Saving a file resource to its own path
	// keeps its id; to another path, writes a copy with a new id. A memory resource becomes that
	// file's resource. [header] overrides the header (the importer's derived ids).
	static bool Save(ResourceHandle handle, const String& path, const AssetHeader* header = nullptr);

	// Loads the asset's file again into the same entry, so every handle sees the new data.
	static bool Reload(const AssetId& id);

	// Inline resources ---------------------------------------------------------
	// A new inline resource in [container] (normalized path) with a new id; the cache takes [data].
	static ResourceHandle CreateInline(TypeId typeId, void* data, const String& container, const String& name, ResourceOwner owner);
	// A unique copy of [source] (a file, inline or memory resource) inline in [container], new id.
	static ResourceHandle CopyInline(ResourceHandle source, const String& container, const String& name, ResourceOwner owner);
	// The inline resources in [container] that something refers to, by name: what saving it writes.
	static List<InlineResource> GetInline(const String& container);
	// The inline resources in [container] as the JSON array a container's "resources" holds.
	static String WriteInline(const String& container);
	// Creates or updates [container]'s inline resources from a "resources" array's JSON text, as
	// loading a container (or undoing an edit) does. Entries nothing refers to go at Collect().
	static void RestoreInline(const String& container, const String& resourcesJson);
	// A name no inline resource in [container] has yet: [base], "[base] 2", ...
	static String UniqueInlineName(const String& container, const String& base);
	// The container an inline resource lives in, "" for others.
	static String GetContainer(ResourceHandle handle);
	// Moves [handle] (inline) into [container], keeping its id.
	static void SetContainer(ResourceHandle handle, const String& container);
	// A container moved or was saved under another name: its inline resources go with it.
	static void RenameContainer(const String& from, const String& to);

	// After the registry's ids changed under loaded resources (a project converted to ids): each
	// file resource whose id the registry no longer knows takes the id now at its path.
	static void Rebind();

	// Owners -------------------------------------------------------------------
	static ResourceOwner GetOwner(const String& name);
	static const String& GetOwnerName(ResourceOwner owner);
	static ResourceOwner GetCurrentOwner();
	static void PushOwner(ResourceOwner owner);
	static void PopOwner();

	// Views ---------------------------------------------------------------------
	static void ForEach(const std::function<void(const ResourceInfo&)>& fn);
	static SizeType GetCount();
	static List<ResourceEvent> GetEvents();	// oldest first, up to the last 4096
	static u64 GetRevision();					// bumped on every load, unload and save
	static u64 GetFrame();
	static f64 GetTime();						// seconds since the cache started, as in loadedAt
};

// Everything a Resource<T> acquired while this lives is attributed to [name].
class ResourceOwnerScope
{
public:
	explicit ResourceOwnerScope(const String& name) { ResourceCache::PushOwner(ResourceCache::GetOwner(name)); }
	explicit ResourceOwnerScope(ResourceOwner owner) { ResourceCache::PushOwner(owner); }
	~ResourceOwnerScope() { ResourceCache::PopOwner(); }
	ResourceOwnerScope(const ResourceOwnerScope&) = delete;
	ResourceOwnerScope& operator=(const ResourceOwnerScope&) = delete;
};

// Kept for the runtimes' start-up and shutdown order.
class ResourceManager
{
public:
	static void Initialize() { ResourceCache::Initialize(); }
	static void Shutdown() { ResourceCache::Shutdown(); }
};

template <typename TData>
class Resource
{
public:
	Resource() = default;

	// By path ("[assets]/x.mesh"), "uuid:<id>" or a bare id. Missing assets give a handle that
	// isn't valid but remembers what it named.
	Resource(const String& pathOrId)
		: m_owner(ResourceCache::GetCurrentOwner())
	{
		if (!pathOrId.empty())
			m_handle = ResourceCache::AcquirePath(Type<TData>::Id(), pathOrId, m_owner);
	}

	Resource(const char* pathOrId) : Resource(String(pathOrId ? pathOrId : "")) {}

	explicit Resource(const AssetId& id, const String& pathHint = String())
		: m_owner(ResourceCache::GetCurrentOwner())
	{
		if (id.IsValid())
			m_handle = ResourceCache::Acquire(Type<TData>::Id(), id, pathHint, m_owner);
	}

	// A resource made at runtime from [data], shown as [name] in the resource view.
	static Resource Create(const TData& data, const String& name = String())
	{
		Resource res;
		res.m_owner = ResourceCache::GetCurrentOwner();
		res.m_handle = ResourceCache::CreateMemory(Type<TData>::Id(), new TData(data), name, res.m_owner);
		return res;
	}

	// A new resource inline in [container] (a .gameobject or .scene; RESOURCE_SYSTEM.md, section 5),
	// saved inside it under [name]. The cache takes [data].
	static Resource CreateInline(TData* data, const String& container, const String& name)
	{
		Resource res;
		res.m_owner = ResourceCache::GetCurrentOwner();
		res.m_handle = ResourceCache::CreateInline(Type<TData>::Id(), data, container, name, res.m_owner);
		return res;
	}

	// A unique copy of this resource inline in [container], with its own id.
	Resource CopyInline(const String& container, const String& name) const
	{
		Resource res;
		res.m_owner = ResourceCache::GetCurrentOwner();
		res.m_handle = ResourceCache::CopyInline(m_handle, container, name, res.m_owner);
		return res;
	}

	~Resource()
	{
		if (m_handle.IsValid())
			ResourceCache::Release(m_handle, m_owner);
	}

	Resource(const Resource& other)
		: m_handle(other.m_handle)
		, m_owner(OwnerForCopy(other))
	{
		if (m_handle.IsValid())
			ResourceCache::AddRef(m_handle, m_owner);
	}

	Resource(Resource&& other) noexcept
		: m_handle(other.m_handle)
		, m_owner(other.m_owner)
	{
		other.m_handle = ResourceHandle();
	}

	Resource& operator=(const Resource& other)
	{
		if (this != &other)
		{
			const ResourceOwner owner = OwnerForCopy(other);
			if (other.m_handle.IsValid())
				ResourceCache::AddRef(other.m_handle, owner);
			if (m_handle.IsValid())
				ResourceCache::Release(m_handle, m_owner);
			m_handle = other.m_handle;
			m_owner = owner;
		}
		return *this;
	}

	Resource& operator=(Resource&& other) noexcept
	{
		if (this != &other)
		{
			if (m_handle.IsValid())
				ResourceCache::Release(m_handle, m_owner);
			m_handle = other.m_handle;
			m_owner = other.m_owner;
			other.m_handle = ResourceHandle();
		}
		return *this;
	}

	inline ResourceHandle GetHandle() const { return m_handle; }
	inline ResourceOwner GetOwner() const { return m_owner; }

	// The asset this names, even when it's missing or failed; nil for no reference.
	inline AssetId GetId() const { return ResourceCache::GetId(m_handle); }
	// Display path ("[assets]/x.mesh", "[assets]/y.gameobject#Glow"), or a memory resource's name.
	inline String GetPath() const { return ResourceCache::GetPath(m_handle); }
	inline ResourceState GetState() const { return ResourceCache::GetState(m_handle); }
	inline ResourceOrigin GetOrigin() const { return ResourceCache::GetOrigin(m_handle); }

	// True when it names something, loaded or not.
	inline bool HasReference() const { return m_handle.IsValid(); }
	// True when the data is loaded and usable.
	inline bool IsValid() const { return GetDataPtr() != nullptr; }
	inline bool IsLoaded() const { return IsValid(); }
	inline explicit operator bool() const { return IsValid(); }

	inline bool operator==(const Resource& other) const { return m_handle == other.m_handle; }
	inline bool operator!=(const Resource& other) const { return m_handle != other.m_handle; }

	inline TData* GetDataPtr() const
	{
		return static_cast<TData*>(ResourceCache::GetData(m_handle, Type<TData>::Id()));
	}

	inline TData& GetData() const
	{
		TData* data = GetDataPtr();
		GAUNTLET_ASSERT(data != nullptr, "Resource is not loaded!");
		return *data;
	}

	inline const TData* operator->() const { return GetDataPtr(); }

	inline bool Save(const String& path, const AssetHeader* header = nullptr) const
	{
		return ResourceCache::Save(m_handle, path, header);
	}

	// Each resource type specialises these. Load gets the file path (the payload follows the
	// header, which binary and comment loaders skip); Save writes [header] then the payload.
	static bool Load(const String& filename, TData& data);
	static bool Save(const String& filename, const TData& data, const AssetHeader& header);
	static void Unload(const TData& data);

	static ResourceTypeInfo MakeTypeInfo(const String& name, const List<String>& extensions, AssetHeaderKind headerKind,
		bool inlineable = false, SizeType (*memory)(const void*) = nullptr)
	{
		ResourceTypeInfo info;
		info.typeId = Type<TData>::Id();
		info.name = name;
		info.extensions = extensions;
		info.headerKind = headerKind;
		info.inlineable = inlineable;
		info.create = []() -> void* { return new TData(); };
		info.destroy = [](void* data) { delete static_cast<TData*>(data); };
		info.load = [](const String& path, void* data) { return Load(path, *static_cast<TData*>(data)); };
		info.save = [](const String& path, const void* data, const AssetHeader& header) { return Save(path, *static_cast<const TData*>(data), header); };
		info.unload = [](void* data) { Unload(*static_cast<TData*>(data)); };
		info.memory = memory;
		return info;
	}

private:
	static ResourceOwner OwnerForCopy(const Resource& other)
	{
		const ResourceOwner current = ResourceCache::GetCurrentOwner();
		return current != 0 ? current : other.m_owner;
	}

	ResourceHandle m_handle;
	ResourceOwner m_owner = 0;
};
