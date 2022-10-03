#include "Engine/Loader.hpp"

#include <fstream>
#include <sstream>
#include <cassert>
#include <unordered_map>

namespace Gaun
{
	static std::unordered_map<Resource, TextData> g_textData;
	static std::unordered_map<Resource, AudioData> g_audioData;
	static std::unordered_map<Resource, ImageData> g_imageData;
	static std::unordered_map<Resource, MeshData> g_meshData;

	static void LoadText(Resource resource, const std::string& filepath)
	{
		if (g_textData.find(resource) != g_textData.end())
			return;

		std::ifstream is(filepath);
		std::stringstream buffer;
		buffer << is.rdbuf();

		TextData textData;
		textData.text = buffer.str();

		g_textData.insert(std::make_pair(resource, textData));
	}

	static void LoadAudio(Resource resource, const std::string& filepath)
	{
	}

	static void LoadImage(Resource resource, const std::string& filepath)
	{
	}

	static void LoadMesh(Resource resource, const std::string& filepath)
	{
	}

	Resource Loader::Load(const std::string& filename)
	{
		static std::hash<std::string> s_hashFn;
		Resource resource = s_hashFn(filename);

		const std::string filepath = ASSETS_PATH + filename;
		LoadText(resource, filepath);
		LoadAudio(resource, filepath);
		LoadImage(resource, filepath);
		LoadMesh(resource, filepath);

		return resource;
	}

	template <typename TData>
	static void UnloadDataImpl(std::unordered_map<Resource, TData>& map, Resource resource)
	{
		map.erase(resource);
	}

	void Loader::Unload(Resource resource)
	{
		if (HasData(resource, ctti::type_id<TextData>()))
			UnloadDataImpl<TextData>(g_textData, resource);

		if (HasData(resource, ctti::type_id<AudioData>()))
			UnloadDataImpl<AudioData>(g_audioData, resource);

		if (HasData(resource, ctti::type_id<ImageData>()))
			UnloadDataImpl<ImageData>(g_imageData, resource);

		if (HasData(resource, ctti::type_id<MeshData>()))
			UnloadDataImpl<MeshData>(g_meshData, resource);
	}

	template <typename TData>
	static bool HasDataImpl(std::unordered_map<Resource, TData>& map, Resource resource)
	{
		return map.find(resource) != map.end();
	}

	bool Loader::HasData(Resource resource, ctti::type_id_t type)
	{
		if (type == ctti::type_id<TextData>())
			return HasDataImpl<TextData>(g_textData, resource);

		if (type == ctti::type_id<AudioData>())
			return HasDataImpl<AudioData>(g_audioData, resource);

		if (type == ctti::type_id<ImageData>())
			return HasDataImpl<ImageData>(g_imageData, resource);

		if (type == ctti::type_id<MeshData>())
			return HasDataImpl<MeshData>(g_meshData, resource);

		return false;
	}

	template <typename TData>
	static void* GetDataImpl(std::unordered_map<Resource, TData>& map, Resource resource)
	{
		auto it = map.find(resource);
		assert(it != map.end() && "Data not found!");
		return &it->second;
	}

	void* Loader::GetData(Resource resource, ctti::type_id_t type)
	{
		if (type == ctti::type_id<TextData>())
			return GetDataImpl<TextData>(g_textData, resource);

		if (type == ctti::type_id<AudioData>())
			return GetDataImpl<AudioData>(g_audioData, resource);

		if (type == ctti::type_id<ImageData>())
			return GetDataImpl<ImageData>(g_imageData, resource);

		if (type == ctti::type_id<MeshData>())
			return GetDataImpl<MeshData>(g_meshData, resource);

		return nullptr;
	}
}