#pragma once

#include "Engine/Guard.hpp"
#include "Engine/Log.hpp"
#include "Engine/Type.hpp"

#include <cereal/cereal.hpp>
#include <cereal/access.hpp>
#include <cereal/types/vector.hpp>
#include <cereal/types/unordered_map.hpp>

#include <string>
#include <vector>
#include <unordered_map>

namespace Engine
{
	enum struct ResourceStorage { NONE, DISK, MEMORY };

	template <typename TData>
	class ResourceData
	{
	public:
		static std::unordered_map<std::size_t, TData>& GetStorage()
		{
			static std::unordered_map<std::size_t, TData> storage;
			return storage;
		}

		static std::size_t MakeHash(const std::string& filename, ResourceStorage storage)
		{
			static const std::hash<std::string> s_stringHashFn;
			return Type<TData>::Id() ^ s_stringHashFn(filename) ^ (std::size_t)storage;
		}

		static const TData& GetData(std::size_t hash)
		{
			auto it = GetStorage().find(hash);
			ASSERT(it != GetStorage().end());
			return it->second;
		}

		static bool IsValid(std::size_t hash)
		{
			return hash != -1;
		}

		static bool IsLoaded(std::size_t hash)
		{
			return GetStorage().find(hash) != GetStorage().end();
		}

		static bool LoadImpl(std::size_t hash, const std::string& filename)
		{
			TData data;
			auto& storage = GetStorage();

			auto it = storage.find(hash);
			if (it != storage.end())
				return true;

			if (!Load(filename, data))
				return false;

			storage.insert(std::make_pair(hash, data));
			return true;
		}

		static bool LoadDataImpl(std::size_t hash, void* pData)
		{
			const TData& data = *reinterpret_cast<TData*>(pData);
			auto& storage = GetStorage();

			auto it = storage.find(hash);
			if (it != storage.end())
				return true;

			storage.insert(std::make_pair(hash, data));
			return true;
		}

		static bool SaveImpl(std::size_t hash, const std::string& filename)
		{
			auto& storage = GetStorage();

			auto it = storage.find(hash);
			ASSERT(it != storage.end(), "Data for resource not found!");

			if (!Save(filename, it->second))
				return false;

			return true;
		}

		static bool UnloadImpl(std::size_t hash)
		{
			auto& storage = GetStorage();

			auto it = storage.find(hash);
			if (it == storage.end())
				return false;

			storage.erase(it);
			return true;
		}

		static bool Load(const std::string& filename, TData& data);
		static bool Save(const std::string& filename, const TData& data);
	};

	struct MetaResource
	{
		using IsValidFn = bool(*)(std::size_t);
		using IsLoadedFn = bool(*)(std::size_t);
		using LoadFn = bool(*)(std::size_t, const std::string&);
		using LoadDataFn = bool(*)(std::size_t, void*);
		using SaveFn = bool(*)(std::size_t, const std::string& filename);
		using UnloadFn = bool(*)(std::size_t);

		IsValidFn isValidFn = nullptr;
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
		Resource(std::size_t hash, const MetaResource& meta)
			: m_hash(hash)
			, m_meta(meta)
		{}

		template <typename TData>
		static Resource Create(const std::string& filename)
		{
			std::size_t hash = ResourceData<TData>::MakeHash(filename, ResourceStorage::DISK);

			MetaResource meta;
			meta.isValidFn = ResourceData<TData>::IsValid;
			meta.isLoadedFn = ResourceData<TData>::IsLoaded;
			meta.loadFn = ResourceData<TData>::LoadImpl;
			meta.loadDataFn = ResourceData<TData>::LoadDataImpl;
			meta.saveFn = ResourceData<TData>::SaveImpl;
			meta.unloadFn = ResourceData<TData>::UnloadImpl;

			auto res = Resource(hash, meta);
			res.Load(filename);
			return res;
		}

		template <typename TData>
		const TData& GetData()
		{
			return ResourceData<TData>::GetData(m_hash);
		}

		//inline TypeId GetDataType() const {}
		inline std::size_t GetHash() const { return m_hash; }

		inline bool IsValid() const { return m_meta.isValidFn(m_hash); }
		//inline const std::string& GetFilename() const { return GetResource(m_hash).filename; }
		//inline ResourceStorage GetStorageType() const { return GetResource(m_hash).storage; }

		inline bool IsLoaded() const { return m_meta.isLoadedFn(m_hash); }
		inline bool Load(const std::string& filename) const { return m_meta.loadFn(m_hash, filename); }
		inline bool LoadData(void* data) const { return m_meta.loadDataFn(m_hash, data); }
		inline bool Save(const std::string& filename) const { return m_meta.saveFn(m_hash, filename); }
		inline bool Unload() const { return m_meta.unloadFn(m_hash); }

	private:
		std::size_t m_hash = -1;
		MetaResource m_meta;
	};
}

namespace std
{
	template <>
	struct hash<Engine::Resource>
	{
		size_t operator()(const Engine::Resource& x) const
		{
			return x.GetHash();
		}
	};
}