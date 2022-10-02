#pragma once

#include "Engine/Math.hpp"

namespace Gaun
{
	using ushort = unsigned short;
	using uint = unsigned int;
	using cstring = const char*;

	using Shader = uint;
	using Buffer = uint;
	using Texture = uint;

	constexpr uint INVALID_HANDLE = 0;

	struct Camera
	{
		Texture target = INVALID_HANDLE;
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
	};

	class Graphics
	{
	public:
		static Shader CreateShader(cstring* vert, cstring* frag, cstring* geom);
		static Buffer CreateBuffer();
		static Texture CreateTexture();

		static void SetPipeline(const Pipeline& pipeline);

	private:
		friend class Application;

		static bool Initialize();
		static void Shutdown();

		static void NewFrame();
		static void Render();
	};
}