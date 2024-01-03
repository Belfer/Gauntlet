#pragma once

#include "Engine/Core/Object.hpp"

class Selection
{
public:
	static Object GetSelected();
	static void SetSelected(Object selected);

	static void ClearSelection();
};