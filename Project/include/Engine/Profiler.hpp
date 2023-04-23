#pragma once

#include <string>

#define ENABLE_PROFILER
#ifdef ENABLE_PROFILER
#define PROFILE(func) Profiler::Start(#func); func; Profiler::End(#func);
#else
#define PROFILE(func) func;
#endif

namespace Engine
{
	class Profiler
	{
	public:
		static void Start(const std::string& name);
		static void End(const std::string& name);

		static void DrawUI();
	};
}