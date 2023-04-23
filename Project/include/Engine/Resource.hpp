#pragma once

#include "Engine/Utils.hpp"
#include "Engine/Log.hpp"
#include "Engine/Math.hpp"

#include <ctti/type_id.hpp>

#include <string>
#include <vector>

namespace Engine
{
	template <typename TData>
	class ResourceDatabase
	{
	private:
		template<typename TData2> friend class Resource;

		static bool HasData(std::size_t hash);
		static const TData& GetData(std::size_t hash);
	};

	template <typename TData>
	class ResourceLoader
	{
	private:
		template<typename TData2> friend class Resource;

		static bool Load(std::size_t hash, const std::string& filename)
		{
			if (!LoadImpl(hash, filename))
			{
				Log::Warning("Failed to load resource data: {}", filename);
				return false;
			}
			return true;
		}

		static bool Unload(std::size_t hash, const std::string& filename)
		{
			if (!UnloadImpl(hash, filename))
			{
				Log::Warning("Failed to unload resource data: {}", filename);
				return false;
			}
			return true;
		}

		static bool LoadImpl(std::size_t hash, const std::string& filename);
		static bool UnloadImpl(std::size_t hash, const std::string& filename);
	};

	template <typename TData>
	class Resource
	{
	public:
		Resource() { }
		Resource(const std::string& filename)
			: m_filename(filename)
		{
			static const std::hash<std::string> s_stringHashFn;
			m_hash = s_stringHashFn(filename) ^ ctti::type_id<TData>().hash();
		}
		~Resource() {}

		inline const std::string& GetFilename() const
		{
			return m_filename;
		}

		inline std::size_t GetHash() const
		{
			return m_hash;
		}

		inline bool IsValid() const
		{
			return !m_filename.empty();
		}

		inline bool Load() const
		{
			return ResourceLoader<TData>::Load(m_hash, m_filename);
		}

		inline bool Unload() const
		{
			return ResourceLoader<TData>::Unload(m_hash, m_filename);
		}

		inline bool HasData() const
		{
			return ResourceDatabase<TData>::HasData(m_hash);
		}

		inline const TData& GetData() const
		{
			return ResourceDatabase<TData>::GetData(m_hash);
		}

	private:
		std::string m_filename;
		std::size_t m_hash = 0;
	};
}