#pragma once

#include "Engine/Guard.hpp"
#include "Engine/Log.hpp"
#include "Engine/Math.hpp"

#include <string>
#include <vector>
#include <unordered_map>

namespace Engine
{
	template <typename TData>
	class ResourceData
	{
	private:
		template <typename TData2> friend class Resource;

		static std::unordered_map<std::size_t, TData>& GetDataMap()
		{
			static std::unordered_map<std::size_t, TData> s_dataMap;
			return s_dataMap;
		}

		static bool IsLoaded(std::size_t hash)
		{
			auto& dataMap = GetDataMap();
			return dataMap.find(hash) != dataMap.end();
		}

		static const TData& GetData(std::size_t hash)
		{
			auto& dataMap = GetDataMap();

			auto it = dataMap.find(hash);
			ASSERT(it != dataMap.end() && "Map does not contain data!");
			return it->second;
		}

		static bool Load(std::size_t hash, const std::string& filename)
		{
			auto& dataMap = GetDataMap();

			auto it = dataMap.find(hash);
			if (it != dataMap.end())
				return true;

			TData data;
			if (!LoadImpl(filename, data))
				return false;

			dataMap.insert(std::make_pair(hash, data));
			return true;
		}

		static bool Load(std::size_t hash, const TData& data)
		{
			auto& dataMap = GetDataMap();

			auto it = dataMap.find(hash);
			if (it == dataMap.end())
				dataMap.insert(std::make_pair(hash, data));
			else
				it->second = data;

			return true;
		}

		static bool Unload(std::size_t hash)
		{
			auto& dataMap = GetDataMap();

			auto it = dataMap.find(hash);
			if (it == dataMap.end())
				return false;

			dataMap.erase(it);

			return true;
		}

		static bool LoadImpl(const std::string& filename, TData& data);
	};

	class IResource
	{
	public:
		virtual const std::string& GetFilename() const = 0;
		virtual std::size_t GetHash() const = 0;

		virtual bool IsValid() const = 0;
		virtual bool IsLoaded() const = 0;

		virtual bool Load() const = 0;
		virtual bool Load(void* data) const = 0;
		virtual bool Unload() const = 0;
	};

	enum struct ResourceStorage { NONE, DISK, MEMORY };

	template <typename TData>
	class Resource : public IResource
	{
	public:
		Resource() : m_storage(ResourceStorage::NONE) { }
		Resource(const std::string& filename, ResourceStorage storage = ResourceStorage::DISK)
			: m_filename(filename)
			, m_storage(storage)
		{
			static const std::hash<std::string> s_stringHashFn;
			m_hash = s_stringHashFn(filename);//^ ctti::type_id<TData>().hash();
		}
		~Resource() {}

		inline const std::string& GetFilename() const override
		{
			return m_filename;
		}

		inline std::size_t GetHash() const override
		{
			return m_hash;
		}

		inline bool IsValid() const override
		{
			return m_hash != 0 && !m_filename.empty();
		}

		inline bool IsLoaded() const override
		{
			return ResourceData<TData>::IsLoaded(m_hash);
		}

		inline const TData& GetData() const
		{
			return ResourceData<TData>::GetData(m_hash);
		}

		inline bool Load() const override
		{
			ASSERT(m_storage == ResourceStorage::DISK, "Cannot load embedded resource with filename!");
			if (!ResourceData<TData>::Load(m_hash, m_filename))
			{
				Log::Warning("Failed to load resource data: {}", m_filename);
				return false;
			}
			return true;
		}

		inline bool Load(void* data) const override
		{
			ASSERT(m_storage == ResourceStorage::MEMORY, "Cannot load file resource from memory!");
			if (!ResourceData<TData>::Load(m_hash, *static_cast<TData*>(data)))
			{
				Log::Warning("Failed to load resource data: {}", m_filename);
				return false;
			}
			return true;
		}

		inline bool Unload() const override
		{
			if (!ResourceData<TData>::Unload(m_hash))
			{
				Log::Warning("Failed to unload resource data: {}", m_filename);
				return false;
			}
			return true;
		}

		inline bool operator==(const Resource& r) { return m_hash == r.m_hash; }
		inline bool operator!=(const Resource& r) { return m_hash != r.m_hash; }

	private:
		std::string m_filename;
		ResourceStorage m_storage;
		std::size_t m_hash = 0;
	};
}