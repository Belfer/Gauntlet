#pragma once

#include "Engine/Resource.hpp"

#include <imgui.h>
#include <imgui_internal.h>
#include <misc/cpp/imgui_stdlib.h>

namespace ImGui
{
	template <typename TData>
	bool ResourceInput(Resource<TData>& res)
	{
		return false;
	}
}