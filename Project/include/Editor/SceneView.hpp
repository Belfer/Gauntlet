#pragma once

#include "Engine/Core/Math.hpp"

class SceneView
{
public:
	static void Update();
	static void Render();
	static void Inspect(bool& show);

	static Vec3 GetCameraPos();
	static Mat4 GetCameraView();
	static Mat4 GetCameraProj();
	static Mat4 GetCameraViewProj();
};