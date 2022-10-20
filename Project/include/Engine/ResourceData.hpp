#pragma once

#include "Engine/Resource.hpp"

namespace Gaun
{
	struct ShaderData
	{
		std::string text;
	};

	struct TextureData
	{
		i32 width = 0;
		i32 height = 0;
		i32 channels = 0;
		std::vector<unsigned char> pixels;
	};

	struct ModelData
	{
		struct Vertex
		{
			glm::vec4 position = glm::vec4(0, 0, 0, 1);
			glm::vec4 normal = glm::vec4(0, 0, 0, 1);
			glm::vec4 tangent = glm::vec4(0, 0, 0, 1);
			glm::vec2 texcoord = glm::vec2(0, 0);
			glm::vec2 bones = glm::vec2(0, 0);
		};

		struct Material
		{
			glm::vec3 diffuse = glm::vec3(1.0f);
			Resource<TextureData> diffuseMap;

			f32 metallic = 0.5f;
			f32 roughness = 0.5f;
			f32 ao = 0.5f;
			f32 emmision = 0.0f;

			Resource<TextureData> metallicMap;
			Resource<TextureData> roughnessMap;
			Resource<TextureData> aoMap;
			Resource<TextureData> emmisionMap;
		};

		struct Mesh
		{
			i32 materialIdx = -1;
			std::vector<Vertex> vertices;
			std::vector<u16> indices;
		};

		std::vector<Mesh> meshes;
		std::vector<Material> materials;
	};
}