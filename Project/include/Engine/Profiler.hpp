#pragma once

#include "Engine/Time.hpp"
#include <string>
#include <unordered_map>
#include <deque>

#define PROFILE_FUNCTION() Engine::ProfilerSection s_sect(__FUNCTION__);
#define PROFILE_SECTION(id) Engine::ProfilerSection s_sect(id);

namespace Engine
{
	class ProfilerSection
	{
	public:
		ProfilerSection(const std::string& name);
		~ProfilerSection();
	private:
		std::string m_name;
	};

	struct ProfilerEntry
	{
		TimePoint start{};
		TimePoint end{};
		TimeSpan accum{};
		float avg = 0.0f;
		std::deque<float> history;
	};

	class Profiler
	{
	public:
		static void BeginSection(const std::string& name);
		static void EndSection(const std::string& name);
		static void BeginTiming();
		static float EndTiming();

		static std::unordered_map<std::string, ProfilerEntry>& GetEntries();
	};
}