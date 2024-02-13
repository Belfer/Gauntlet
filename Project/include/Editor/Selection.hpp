#pragma once

#include "Engine/Core/Object.hpp"

class Selection
{
public:
	static ObjectRef GetSelected();
	static void SetSelected(ObjectRef selected);

	static void ClearSelection();
};