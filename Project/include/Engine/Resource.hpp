#pragma once

#include "Engine/Utils.hpp"
#include "Engine/Log.hpp"
#include "Engine/Math.hpp"

#include <ctti/type_id.hpp>

#include <string>
#include <vector>

namespace Gaun
{
	struct ShaderData
	{
		std::string text;
	};

	struct TextureData
	{
		u32 width = 0;
		u32 height = 0;
		u32 channels = 0;
		std::vector<char> pixels;
	};

	struct MeshData
	{
		struct Vertex
		{
			glm::vec4 position = glm::vec4(0);
			glm::vec4 normal = glm::vec4(0);
			glm::vec4 tangent = glm::vec4(0);
			glm::vec2 texcoord = glm::vec2(0);
			glm::vec2 bones = glm::vec2(0);
		};

		std::vector<Vertex> vertices;
		std::vector<u16> indices;
	};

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
			Log::Debug("Load resource data: {}", filename);
			return LoadImpl(hash, filename);
		}

		static bool Unload(std::size_t hash, const std::string& filename)
		{
			Log::Debug("Unload resource data: {}", filename);
			return UnloadImpl(hash, filename);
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