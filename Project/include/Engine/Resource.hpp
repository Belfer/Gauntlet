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
		uint width = 0;
		uint height = 0;
		uint channels = 0;
		std::vector<char> pixels;
	};

	struct MeshData
	{
		struct Vertex
		{
			glm::vec3 position;
			glm::vec3 normal;
			glm::vec3 tangent;
			glm::vec2 texcoord;

			bool operator==(const Vertex& v) const
			{
				return position == v.position && normal == v.normal && tangent == v.tangent && texcoord == v.texcoord;
			}

			struct hash_fn
			{
				std::size_t operator() (const Vertex& v) const
				{
					static const std::hash<glm::vec2> s_vec2HashFn;
					static const std::hash<glm::vec3> s_vec3HashFn;
					static const std::hash<glm::vec4> s_vec4HashFn;

					return s_vec3HashFn(v.position)
						^ s_vec3HashFn(v.normal)
						^ s_vec3HashFn(v.tangent)
						^ s_vec2HashFn(v.texcoord);
				}
			};
		};

		std::vector<Vertex> vertices;
		std::vector<ushort> indices;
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