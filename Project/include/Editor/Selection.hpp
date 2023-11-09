#pragma once

#include "Engine/Object.hpp"

namespace Editor
{
	class Selection
	{
	public:
		static Engine::Object GetSelected();
		static void SetSelected(Engine::Object selected);

		static void ClearSelection();
	};
}