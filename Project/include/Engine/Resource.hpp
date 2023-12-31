#pragma once

#include "Engine/Guard.hpp"
#include "Engine/Log.hpp"
#include "Engine/Type.hpp"
#include "Engine/Containers/String.hpp"
#include "Engine/Containers/List.hpp"
#include "Engine/Containers/HashMap.hpp"

#include <cereal/cereal.hpp>
#include <cereal/access.hpp>
#include <cereal/types/vector.hpp>
#include <cereal/types/unordered_map.hpp>

enum struct ResourceStorage { NONE, DISK, MEMORY };

template <typename TData>
class ResourceData
{
public:
	static HashMap<SizeType, TData>& GetStorage()
	{
		static HashMap<SizeType, TData> storage;
		return storage;
	}

	static SizeType MakeHash(const String& filename, ResourceStorage storage)
	{
		static const std::hash<String> s_stringHashFn;
		return Type<TData>::Id() ^ s_stringHashFn(filename) ^ (SizeType)storage;
	}

	static const TData& GetData(SizeType hash)
	{
		auto it = GetStorage().Find(hash);
		ENGINE_ASSERT(it != GetStorage().end());
		return it->value;
	}

	static bool IsLoaded(SizeType hash)
	{
		return GetStorage().Contains(hash);
	}

	static bool LoadImpl(SizeType hash, const String& filename)
	{
		TData data;
		auto& storage = GetStorage();

		auto it = storage.Find(hash);
		if (it != storage.end())
			return true;

		if (!Load(filename, data))
			return false;

		storage.Insert(hash, data);
		return true;
	}

	static bool LoadDataImpl(SizeType hash, void* pData)
	{
		const TData& data = *reinterpret_cast<TData*>(pData);
		auto& storage = GetStorage();

		auto it = storage.Find(hash);
		if (it != storage.end())
			return true;

		storage.Insert(hash, data);
		return true;
	}

	static bool SaveImpl(SizeType hash, const String& filename)
	{
		auto& storage = GetStorage();

		auto it = storage.Find(hash);
		ENGINE_ASSERT(it != storage.end(), "Data for resource not found!");

		if (!Save(filename, it->value))
			return false;

		return true;
	}

	static bool UnloadImpl(SizeType hash)
	{
		auto& storage = GetStorage();

		auto it = storage.Find(hash);
		if (it == storage.end())
			return false;

		storage.Remove(it);
		return true;
	}

	static bool Load(const String& filename, TData& data);
	static bool Save(const String& filename, const TData& data);
};

struct MetaResource
{
	using IsLoadedFn = bool(*)(SizeType);
	using LoadFn = bool(*)(SizeType, const String&);
	using LoadDataFn = bool(*)(SizeType, void*);
	using SaveFn = bool(*)(SizeType, const String& filename);
	using UnloadFn = bool(*)(SizeType);

	IsLoadedFn isLoadedFn = nullptr;
	LoadFn loadFn = nullptr;
	LoadDataFn loadDataFn = nullptr;
	SaveFn saveFn = nullptr;
	UnloadFn unloadFn = nullptr;
};

class Resource
{
public:
	Resource() {}
	Resource(SizeType hash, const MetaResource& meta)
		: m_hash(hash)
		, m_meta(meta)
	{}

	template <typename TData>
	static Resource Create(const String& filename)
	{
		SizeType hash = ResourceData<TData>::MakeHash(filename, ResourceStorage::DISK);

		MetaResource meta;
		meta.isLoadedFn = ResourceData<TData>::IsLoaded;
		meta.loadFn = ResourceData<TData>::LoadImpl;
		meta.loadDataFn = ResourceData<TData>::LoadDataImpl;
		meta.saveFn = ResourceData<TData>::SaveImpl;
		meta.unloadFn = ResourceData<TData>::UnloadImpl;

		auto res = Resource(hash, meta);

		auto& resources = GetResources();
		resources.Add(res);

		res.Load(filename);
		return res;
	}

	static void Clear()
	{
		auto& resources = GetResources();
		for (auto& it : resources)
		{
			it.m_meta.unloadFn(it.GetHash());
		}

		resources.Clear();
	}

	template <typename TData>
	const TData& GetData() const
	{
		return ResourceData<TData>::GetData(m_hash);
	}

	//inline TypeId GetDataType() const {}
		
	inline SizeType GetHash() const { return m_hash; }
	inline bool IsValid() const { return m_hash != -1; }

	//inline const String& GetFilename() const { return GetResource(m_hash).filename; }
	//inline ResourceStorage GetStorageType() const { return GetResource(m_hash).storage; }

	inline bool IsLoaded() const { return m_meta.isLoadedFn(m_hash); }
	inline bool Load(const String& filename) const { return m_meta.loadFn(m_hash, filename); }
	inline bool LoadData(void* data) const { return m_meta.loadDataFn(m_hash, data); }
	inline bool Save(const String& filename) const { return m_meta.saveFn(m_hash, filename); }
	inline bool Unload() const { return m_meta.unloadFn(m_hash); }

private:
	static List<Resource>& GetResources()
	{
		static List<Resource> s_resources;
		return s_resources;
	}

private:
	SizeType m_hash = -1;
	MetaResource m_meta;
};

namespace std
{
	template <>
	struct hash<Resource>
	{
		size_t operator()(const Resource& x) const
		{
			return x.GetHash();
		}
	};
}