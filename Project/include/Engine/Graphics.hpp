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
		Texture target = INVALID_TEXTURE;
		glm::mat4 view = glm::mat4(1.0f);;
		glm::mat4 projection = glm::mat4(1.0f);;
	};

	struct DirectionalLight
	{
		glm::vec3 direction = glm::vec3(0.0f);;
		glm::vec3 color = glm::vec3(1.0f);
		float intensity = 1.0f;
	};

	struct PointLight
	{
	};

	struct Pipeline
	{
		Camera camera;
		Shader shader;
	};

	struct DrawCommand
	{
		std::vector<Texture> textures;
		Buffer buffer;
	};

	class Graphics
	{
	public:
		static Shader LoadShader(const Resource<ShaderData>& resource);
		static Buffer LoadBuffer(const std::string& filename);
		static Texture LoadTexture(const std::string& filename);

		static void SetPipeline(const Pipeline& pipeline);

	private:
		friend class Application;

		static bool Initialize();
		static void Shutdown();

		static void NewFrame();
		static void Render();

		static void Update(float dt);
	};
}