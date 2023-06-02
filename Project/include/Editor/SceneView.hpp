#pragma once

#include "Engine/Ecs.hpp"

namespace Editor
{
	class SceneView
	{
	public:
		static void Inspect(bool& show);

		static Engine::Entity GetSelected();
	};
}