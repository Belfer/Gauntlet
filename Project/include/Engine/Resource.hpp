#pragma once

#include "Engine/Guard.hpp"
#include "Engine/Log.hpp"
#include "Engine/TypeId.hpp"

#include <cereal/cereal.hpp>
#include <cereal/access.hpp>
#include <cereal/types/vector.hpp>
#include <cereal/types/unordered_map.hpp>

#include <string>
#include <vector>
#include <unordered_map>

namespace Engine
{
	// See: https://docs.unity3d.com/ScriptReference/Resources.html

	enum struct ResourceStorage { NONE, DISK, MEMORY };

	struct ResourceInfo
	{
		std::string filename;
		ResourceStorage storage = ResourceStorage::NONE;
		std::size_t hash = 0;
	};

	class IResource
	{
	public:
		IResource(std::size_t hash)
			: m_hash(hash)
		{}

		virtual TypeId GetDataType() const = 0;
		inline std::size_t GetHash() const { return m_hash; }

		inline bool IsValid() const { return m_hash != 0; }
		inline const std::string& GetFilename() const { return GetResource(m_hash).filename; }
		inline ResourceStorage GetStorageType() const { return GetResource(m_hash).storage; }

		virtual bool IsLoaded() const = 0;

		virtual bool Load() const = 0;
		virtual bool Load(void* data) const = 0;
		virtual bool Save(const std::string& filename) const = 0;
		virtual bool Unload() const = 0;

	protected:
		static std::unordered_map<std::size_t, ResourceInfo>& GetResources()
		{
			static std::unordered_map<std::size_t, ResourceInfo> s_resources;
			return s_resources;
		}

		static bool HasResource(std::size_t hash)
		{
			auto& resources = GetResources();
			return resources.find(hash) != resources.end();
		}

		static const ResourceInfo& GetResource(std::size_t hash)
		{
			auto& resources = GetResources();
			auto it = resources.find(hash);
			ASSERT(it != resources.end(), "Resource not found!");
			return it->second;
		}

		static void RegisterResource(std::size_t hash, const ResourceInfo& resource)
		{
			auto& resources = GetResources();
			ASSERT(resources.find(hash) == resources.end(), "Registering already existing hash with new filename!");
			resources.insert(std::make_pair(hash, resource));
		}

	private:
		std::size_t m_hash = 0;
	};

	template <typename TData>
	class Resource : public IResource
	{
	public:
		Resource();
		Resource(std::size_t hash);
		Resource(const std::string& filename, ResourceStorage storage = ResourceStorage::DISK);
		~Resource();

		inline TypeId GetDataType() const override;

		inline bool IsLoaded() const override;

		inline TData& GetData() const;

		inline bool Load() const override;
		inline bool Load(void* data) const override;
		inline bool Save(const std::string& filename) const override;
		inline bool Unload() const override;

		inline bool operator==(const Resource<TData>& r) const { return GetHash() == r.GetHash(); }
		inline bool operator!=(const Resource<TData>& r) const { return GetHash() != r.GetHash(); }

	private:
		static std::size_t MakeHash(const std::string& filename, ResourceStorage storage);

		static std::unordered_map<std::size_t, TData>& GetStorage();

		static bool LoadImpl(const Resource<TData>& res);
		static bool LoadImpl(const Resource<TData>& res, TData& data);
		static bool SaveImpl(const std::string& filename, const Resource<TData>& res);
		static bool UnloadImpl(const Resource<TData>& res);

		static bool Load(const Resource<TData>& res, TData& data);
		static bool Unload(const Resource<TData>& res, TData& data);
		static bool Save(const std::string& filename, const Resource<TData>& res, const TData& data);
	};

	struct ResourceLoadingStatus
	{
		float percent = 0;
	};

	class ResourceManager
	{
	public:
		static void Load();
		static void AsyncLoad();

		static bool IsLoadComplete();
		static ResourceLoadingStatus GetLoadingStatus();
	};

	// Resource implementation

	template <typename TData>
	Resource<TData>::Resource() : IResource(0) {}

	template <typename TData>
	Resource<TData>::Resource(std::size_t hash) : IResource(hash) {}

	template <typename TData>
	Resource<TData>::Resource(const std::string& filename, ResourceStorage storage)
		: IResource(MakeHash(filename, storage))
	{
		if (!IResource::HasResource(GetHash()))
		{
			ResourceInfo resource;
			resource.filename = filename;
			resource.storage = storage;
			resource.hash = GetHash();
			IResource::RegisterResource(GetHash(), resource);
		}
	}

	template <typename TData>
	Resource<TData>::~Resource() {}

	template <typename TData>
	inline TypeId Resource<TData>::GetDataType() const
	{
		return Type<TData>::Id();
	}

	template <typename TData>
	inline bool Resource<TData>::IsLoaded() const
	{
		auto& storage = GetStorage();
		return storage.find(GetHash()) != storage.end();
	}

	template <typename TData>
	inline TData& Resource<TData>::GetData() const
	{
		auto& storage = GetStorage();

		auto it = storage.find(GetHash());
		ASSERT(it != storage.end() && "Map does not contain data!");
		return it->second;
	}

	template <typename TData>
	inline bool Resource<TData>::Load() const
	{
		ASSERT(GetStorageType() == ResourceStorage::DISK, "Cannot load embedded resource with filename!");
		if (!LoadImpl(*this))
		{
			Log::Warning("Failed to load resource data: {}", GetFilename());
			return false;
		}
		return true;
	}

	template <typename TData>
	inline bool Resource<TData>::Load(void* data) const
	{
		ASSERT(GetStorageType() == ResourceStorage::MEMORY, "Cannot load file resource from memory!");
		if (!LoadImpl(*this, *static_cast<TData*>(data)))
		{
			Log::Warning("Failed to load resource data: {}", GetFilename());
			return false;
		}
		return true;
	}

	template <typename TData>
	inline bool Resource<TData>::Save(const std::string& filename) const
	{
		if (!SaveImpl(filename, *this))
		{
			Log::Warning("Failed to load resource data: {}", GetFilename());
			return false;
		}
		return true;
	}

	template <typename TData>
	inline bool Resource<TData>::Unload() const
	{
		if (!UnloadImpl(*this))
		{
			Log::Warning("Failed to unload resource data: {}", GetFilename());
			return false;
		}
		return true;
	}

	template <typename TData>
	std::size_t Resource<TData>::MakeHash(const std::string& filename, ResourceStorage storage)
	{
		static const std::hash<std::string> s_stringHashFn;
		return Type<TData>::Id() ^ s_stringHashFn(filename) ^ (std::size_t)storage;
	}

	template <typename TData>
	std::unordered_map<std::size_t, TData>& Resource<TData>::GetStorage()
	{
		static std::unordered_map<std::size_t, TData> s_storage;
		return s_storage;
	}

	template <typename TData>
	bool Resource<TData>::LoadImpl(const Resource<TData>& res)
	{
		TData data;
		return LoadImpl(res, data);
	}

	template <typename TData>
	bool Resource<TData>::LoadImpl(const Resource<TData>& res, TData& data)
	{
		auto& storage = GetStorage();

		auto it = storage.find(res.GetHash());
		if (it != storage.end())
			return true;

		if (!Load(res, data))
			return false;

		storage.insert(std::make_pair(res.GetHash(), data));

		return true;
	}

	template <typename TData>
	bool Resource<TData>::SaveImpl(const std::string& filename, const Resource<TData>& res)
	{
		auto& storage = GetStorage();

		auto it = storage.find(res.GetHash());
		ASSERT(it != storage.end(), "Data for resource not found!");

		if (!Save(filename, res, it->second))
			return false;

		return true;
	}

	template <typename TData>
	bool Resource<TData>::UnloadImpl(const Resource<TData>& res)
	{
		auto& storage = GetStorage();

		auto it = storage.find(res.GetHash());
		if (it == storage.end())
			return false;

		if (!Unload(res, it->second))
			return false;

		storage.erase(it);
		return true;
	}
}

namespace std
{
	template <typename TData>
	struct hash<Engine::Resource<TData>>
	{
		size_t operator()(const Engine::Resource<TData>& x) const
		{
			return x.GetHash();
		}
	};
}