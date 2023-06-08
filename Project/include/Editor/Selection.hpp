#pragma once

#include "Engine/Handle.hpp"

namespace Editor
{
	class Selection
	{
	public:
		static Engine::Handle GetSelected();
		static void SetSelected(Engine::Handle selected);

		static void ClearSelection();
	};
}