#pragma once

#include "Engine/Containers/String.hpp"

namespace Editor
{
	namespace Widget
	{
		bool Edit(const char* label, bool& val);
		bool Edit(const char* label, int& val);
		bool Edit(const char* label, unsigned& val);
		bool Edit(const char* label, float& val);
		bool Edit(const char* label, double& val);
		bool Edit(const char* label, Engine::String& val);
	}
}