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

	struct MeshData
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
			class Resource<TextureData> diffuse;
		};

		struct Model
		{
			std::string name;
			std::size_t materialIdx = 0;
			std::vector<Vertex> vertices;
			std::vector<u16> indices;
		};

		std::vector<Model> models;
		std::vector<Material> materials;
	};
}