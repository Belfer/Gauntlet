#pragma once

#include "Engine/Math.hpp"
#include "Engine/Utils.hpp"
#include "Engine/Resource.hpp"

#include <string>
#include <vector>

namespace Gaun
{
	using Shader = uint;
	constexpr Shader INVALID_SHADER = 0;

	using Buffer = uint;
	constexpr Buffer INVALID_BUFFER = 0;

	using Texture = uint;
	constexpr Texture INVALID_TEXTURE = 0;

	struct Camera
	{
		glm::vec3 position = glm::vec3(0.0f);
		glm::vec3 rotation = glm::vec3(0.0f);
		glm::mat4 view = glm::mat4(1.0f);;
		glm::mat4 projection = glm::mat4(1.0f);;
	};

	struct DirLight
	{
		glm::vec3 direction = glm::vec3(0.0f);;
		glm::vec3 color = glm::vec3(1.0f);
		float intensity = 1.0f;
	};

	struct Pipeline
	{
		Camera camera;
		DirLight dirLight;

		Shader shader = INVALID_SHADER;
		Texture texture = INVALID_TEXTURE;
		Buffer buffer = INVALID_BUFFER;
	};

	struct DrawCommand
	{
		glm::mat4 model;
		Resource<TextureData> diffuse;
		Resource<MeshData> mesh;
	};

	class Graphics
	{
	public:
		static Shader LoadShader(const Resource<ShaderData>& resource);
		static Buffer LoadBuffer(const std::vector<Resource<MeshData>>& resources);
		static Texture LoadTexture(const std::vector<Resource<TextureData>>& resources);

		static void Draw(const Pipeline& pipeline, const std::vector<DrawCommand>& cmds);

	private:
		friend class Application;

		static bool Initialize();
		static void Shutdown();

		static void NewFrame();
		static void Render();
	};
}