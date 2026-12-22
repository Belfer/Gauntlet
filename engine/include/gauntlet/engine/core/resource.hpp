#pragma once

#include "gauntlet/engine/core/guard.hpp"
#include "gauntlet/engine/core/macros.hpp"
#include "gauntlet/engine/core/type.hpp"
#include "gauntlet/engine/containers/string.hpp"
#include "gauntlet/engine/containers/list.hpp"
#include "gauntlet/engine/containers/hash_map.hpp"

using ResourceHandle = SizeType;
constexpr ResourceHandle RESOURCE_HANDLE_INVALID = 0;

enum struct ResourceStorage { NONE, DISK, MEMORY };

//class IResource;

template <typename TData>
class Resource;

class ResourceManager
{
public:
	static void Initialize();
	static void Shutdown();

private:
	//friend class IResource;

	static void IncreaseRefCount(ResourceHandle handle);
	static bool DecreaseRefCount(ResourceHandle handle);

private:
	template <typename T>
	friend class Resource;

	static HashMap<ResourceHandle, SizeType>& GetRefCountMap();

};

template <typename TData>
struct ResourceData
{
	ResourceData() {}
	ResourceData(ResourceStorage storage, const String& filename, const TData& data)
		: storage(storage)
		, filename(filename)
		, data(data)
	{}

	SizeType refCount = 0;
	ResourceStorage storage = ResourceStorage::NONE;
	String filename;
	TData data;
};

class IResourceDatabase
{
public:
	IResourceDatabase()
	{
		GetDatabaseRecord().emplace_back(this);
	}

	virtual ~IResourceDatabase() {}

	virtual void Shutdown() = 0;

private:
	friend class ResourceManager;

	static List<IResourceDatabase*>& GetDatabaseRecord()
	{
		static List<IResourceDatabase*> databases;
		return databases;
	}
};

template <typename TData>
class ResourceDatabase : public IResourceDatabase
{
public:
	using LoadFn = bool(*)(const String&, TData&);
	using SaveFn = bool(*)(const String&, const TData&);
	using UnloadFn = void(*)(const TData&);

	inline void Shutdown() override
	{
		m_database.clear();
		s_closed = true;
	}

	~ResourceDatabase() override { s_closed = true; }

	// After Shutdown, or once this (function-local static) database is destroyed at exit, a Resource
	// still alive somewhere (a static, a component nobody destroyed) has nothing left to release:
	// it must not touch the map, which is empty or gone (libstdc++ crashed on exit).
	static inline bool s_closed = false;

	inline TData& GetData(ResourceHandle handle)
	{
		GAUNTLET_ASSERT(handle != RESOURCE_HANDLE_INVALID, "Resource handle is invalid!");
		auto it = m_database.find(handle);
		GAUNTLET_ENSURE(it != m_database.end());
		return it->second.data;
	}

	inline TData* GetDataPtr(ResourceHandle handle)
	{
		GAUNTLET_ASSERT(handle != RESOURCE_HANDLE_INVALID, "Resource handle is invalid!");
		auto it = m_database.find(handle);
		GAUNTLET_ENSURE(it != m_database.end());
		return &it->second.data;
	}

	inline const ResourceData<TData>& GetResourceData(ResourceHandle handle)
	{
		GAUNTLET_ASSERT(handle != RESOURCE_HANDLE_INVALID, "Resource handle is invalid!");
		auto it = m_database.find(handle);
		GAUNTLET_ENSURE(it != m_database.end());
		return it->second;
	}

	inline bool IsLoaded(ResourceHandle handle)
	{
		return handle != RESOURCE_HANDLE_INVALID
			&& m_database.find(handle) != m_database.end();
	}

	inline bool Load(ResourceHandle handle, const String& filename, LoadFn loadFn)
	{
		GAUNTLET_ASSERT(handle != RESOURCE_HANDLE_INVALID, "Resource handle is invalid!");
		TData data{};
		
		auto it = m_database.find(handle);
		if (it != m_database.end())
			return true;

		if (!loadFn(filename, data))
		{
			GAUNTLET_LOGE("Failed to load resource ({} | {})", handle, filename);
			return false;
		}

		auto entry = ResourceData<TData>(ResourceStorage::DISK, filename, data);
		m_database.insert(std::make_pair(handle, entry));

		GAUNTLET_LOGD("Loaded resource ({} | {})", handle, filename);
		return true;
	}

	inline void LoadData(ResourceHandle handle, const TData& data)
	{
		GAUNTLET_ASSERT(handle != RESOURCE_HANDLE_INVALID, "Resource handle is invalid!");

		auto it = m_database.find(handle);
		if (it != m_database.end())
			return;

		auto entry = ResourceData<TData>(ResourceStorage::MEMORY, "", data);
		m_database.insert(std::make_pair(handle, entry));

		GAUNTLET_LOGD("Loaded resource ({})", handle);
	}

	inline void Save(ResourceHandle handle, const String& filename, SaveFn saveFn)
	{
		GAUNTLET_ASSERT(handle != RESOURCE_HANDLE_INVALID, "Resource handle is invalid!");

		auto it = m_database.find(handle);
		GAUNTLET_ASSERT(it != m_database.end(), "Data for handle not found!");

		if (!saveFn(filename, it->second.data))
		{
			GAUNTLET_LOGE("Failed to save resource ({} | {})", handle, filename);
			return;
		}

		it->second.storage = ResourceStorage::DISK;
		it->second.filename = filename;

		GAUNTLET_LOGD("Saved resource ({} | {})", handle, filename);
	}

	inline void Unload(ResourceHandle handle, UnloadFn unloadFn)
	{
		GAUNTLET_ASSERT(handle != RESOURCE_HANDLE_INVALID, "Resource handle is invalid!");

		auto it = m_database.find(handle);
		if (it == m_database.end())
			return;

		unloadFn(it->second.data);

		m_database.erase(it);
		GAUNTLET_LOGD("Unloaded resource ({})", handle);
	}

	inline void IncreaseRefCount(ResourceHandle handle)
	{
		GAUNTLET_ENSURE(handle != RESOURCE_HANDLE_INVALID);

		auto it = m_database.find(handle);
		GAUNTLET_ENSURE(it != m_database.end());

		it->second.refCount++;
		GAUNTLET_LOGD("Resource ({}) increment ref count {}", handle, it->second.refCount);
	}

	inline void DecreaseRefCount(ResourceHandle handle, UnloadFn unloadFn)
	{
		GAUNTLET_ENSURE(handle != RESOURCE_HANDLE_INVALID);
		if (s_closed)
			return;

		auto it = m_database.find(handle);
		GAUNTLET_ENSURE(it != m_database.end());
		if (it == m_database.end())
			return;

		GAUNTLET_ENSURE(it->second.refCount > 0);
		it->second.refCount--;
		GAUNTLET_LOGD("Resource ({}) decrement ref count {}", handle, it->second.refCount);

		if (it->second.refCount == 0)
		{
			Unload(handle, unloadFn);
		}
	}

private:
	HashMap<ResourceHandle, ResourceData<TData>> m_database;
};

template <typename TData>
class Resource
{
public:
	Resource() {}

	Resource(const String& filename)
		: m_handle(MakeHandle(filename))
	{
		if (IsValid())
		{
			if (!Load(filename))
			{
				m_handle = RESOURCE_HANDLE_INVALID;
				return;
			}

			IncreaseRefCount();
		}
	}

	Resource(ResourceHandle handle, const TData& data)
		: m_handle(handle)
	{
		if (IsValid())
		{
			LoadData(data);
			IncreaseRefCount();
		}
	}

	~Resource()
	{
		if (IsValid())
			DecreaseRefCount();
	}

	Resource(const Resource& other)
		: m_handle(other.m_handle)
	{
		if (IsValid())
			IncreaseRefCount();
	}

	Resource(Resource&& other) noexcept
		: m_handle(other.m_handle)
	{
		other.m_handle = RESOURCE_HANDLE_INVALID;
	}

	Resource& operator=(const Resource& other)
	{
		if (m_handle != other.m_handle)
		{
			if (IsValid())
				DecreaseRefCount();

			m_handle = other.m_handle;

			if (IsValid())
				IncreaseRefCount();
		}
		return *this;
	}

	Resource& operator=(Resource&& other) noexcept
	{
		if (this != &other)
		{
			if (IsValid())
				DecreaseRefCount();

			m_handle = other.m_handle;
			other.m_handle = RESOURCE_HANDLE_INVALID;
		}
		return *this;
	}

	inline ResourceHandle GetHandle() const { return m_handle; }
	inline bool IsValid() const { return m_handle != RESOURCE_HANDLE_INVALID; }

	inline bool operator==(const Resource& other) const { return m_handle == other.m_handle; }
	//inline bool operator==(const IResource& other) const { return m_handle == other.m_handle; }

	// Utility operators for ease of use
	inline operator bool() const { return IsValid() && IsLoaded(); }
	inline const TData* operator->() const { return GetDataPtr(); }

	inline TData& GetData() const
	{
		return GetDatabase().GetData(m_handle);
	}

	inline const TData* GetDataPtr() const
	{
		return GetDatabase().GetDataPtr(m_handle);
	}

	inline const ResourceData<TData>& GetResourceData() const
	{
		return GetDatabase().GetResourceData(m_handle);
	}

	inline bool IsLoaded() const
	{
		return GetDatabase().IsLoaded(m_handle);
	}

	inline void Save(const String& filename) const
	{
		GetDatabase().Save(m_handle, filename, &Resource::Save);
	}

private:
	inline bool Load(const String& filename) const
	{
		return GetDatabase().Load(m_handle, filename, &Resource::Load);
	}

	inline void LoadData(const TData& data) const
	{
		return GetDatabase().LoadData(m_handle, data);
	}

	inline void Unload() const
	{
		GetDatabase().Unload(m_handle, &Resource::Unload);
	}

	inline void IncreaseRefCount() const
	{
		GetDatabase().IncreaseRefCount(m_handle);
	}

	inline void DecreaseRefCount() const
	{
		GetDatabase().DecreaseRefCount(m_handle, &Resource::Unload);
	}

public:
	static ResourceHandle MakeHandle(const String& filename)
	{
		static const Hash<String> s_stringHashFn;
		return Type<TData>::Id() ^ s_stringHashFn(filename);
	}

	static bool Save(const String& filename, const TData& data);
	static bool Load(const String& filename, TData& data);
	static void Unload(const TData& data);

private:
	template <typename T>
	friend class Serial;

	static ResourceDatabase<TData>& GetDatabase()
	{
		static ResourceDatabase<TData> database;
		return database;
	}

private:
	ResourceHandle m_handle = RESOURCE_HANDLE_INVALID;
};