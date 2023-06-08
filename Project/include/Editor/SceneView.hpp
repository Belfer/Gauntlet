#pragma once

#include "Engine/Math.hpp"

namespace Editor
{
	class SceneView
	{
	public:
		static void Update();
		static void Render();
		static void Inspect(bool& show);

		static Engine::Vec3 GetCameraPos();
		static Engine::Mat4 GetCameraView();
		static Engine::Mat4 GetCameraProj();
		static Engine::Mat4 GetCameraViewProj();
	};
}