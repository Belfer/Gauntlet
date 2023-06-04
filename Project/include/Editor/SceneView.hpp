#pragma once

#include "Engine/Ecs.hpp"
#include "Engine/Components/Camera.hpp"

namespace Editor
{
	class SceneView
	{
	public:
		static void Inspect(bool& show);

		static Engine::Camera GetCamera();
		static Engine::Entity GetSelected();
	};
}