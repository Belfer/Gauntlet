#pragma once

#include "Engine/Resource.hpp"

#include <imgui.h>
#include <imgui_internal.h>
#include <misc/cpp/imgui_stdlib.h>

namespace Editor
{
	namespace ImGui
	{
		template <typename TData>
		bool ResourceInput(Engine::Resource<TData>& res)
		{
			return false;
		}
	}
}