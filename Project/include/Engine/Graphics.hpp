#pragma once

#include "Engine/Math.hpp"
#include "Engine/Utils.hpp"
#include "Engine/Resource.hpp"

#include <string>
#include <vector>

namespace Gaun
{
	using Shader = u32;
	constexpr Shader INVALID_SHADER = 0;

	using Buffer = u32;
	constexpr Buffer INVALID_BUFFER = 0;

	using Texture = u32;
	constexpr Texture INVALID_TEXTURE = 0;

	struct Model
	{
		glm::mat4 matrix = glm::mat4(1.0f);
		glm::vec4 diffuse = glm::vec4(1.0f);
		glm::vec4 pad2 = glm::vec4(1.0f);
		glm::vec4 pad3 = glm::vec4(1.0f);
		glm::vec4 pad4 = glm::vec4(1.0f);
	};

	struct Camera
	{
		glm::vec3 position = glm::vec3(0.0f);
		glm::vec3 rotation = glm::vec3(0.0f);
		glm::mat4 view = glm::mat4(1.0f);
		glm::mat4 projection = glm::mat4(1.0f);
	};

	struct DirLight
	{
		glm::vec3 direction = glm::vec3(0.0f);;
		glm::vec3 color = glm::vec3(1.0f);
		f32 intensity = 1.0f;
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
		std::vector<Model> models;
		Resource<MeshData> mesh;
	};

	class Graphics
	{
	public:
		static Shader LoadShader(const Resource<ShaderData>& resource);
		static Buffer LoadBuffer(const std::vector<Resource<MeshData>>& resources);
		static Texture LoadTexture(const std::vector<Resource<TextureData>>& resources);

		static void Queue(const DrawCommand& cmd);
		static void Draw(const Pipeline& pipeline);

		static void DebugLine(const glm::vec3& p1, const glm::vec3& p2, const glm::vec4& color);
		static void DebugShape(const std::vector<glm::mat4>& lines);

	private:
		friend class Application;

		static bool Initialize();
		static void Shutdown();

		static void NewFrame();
		static void Render();
	};
}