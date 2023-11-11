#pragma once

#include "Engine/Time.hpp"
#include "Engine/Containers/String.hpp"
#include "Engine/Containers/HashMap.hpp"

#include <deque>

#ifndef _MSC_VER
//https://stackoverflow.com/questions/23230003/something-between-func-and-pretty-function
#include <cstring>
#include <string>
#include <algorithm>
template<size_t FL, size_t PFL>
inline const char* ComputeMethodName(const char(&function)[FL], const char(&prettyFunction)[PFL])
{
	using reverse_ptr = std::reverse_iterator<const char*>;
	thread_local static char result[PFL];
	const char* locFuncName = std::search(prettyFunction, prettyFunction + PFL - 1, function, function + FL - 1);
	const char* locClassName = std::find(reverse_ptr(locFuncName), reverse_ptr(prettyFunction), ' ').base();
	const char* endFuncName = std::find(locFuncName, prettyFunction + PFL - 1, '(');
	std::copy(locClassName, endFuncName, result);
	return result;
}
#define __COMPACT_PRETTY_FUNCTION__ ComputeMethodName(__FUNCTION__,__PRETTY_FUNCTION__)
#else
#define __COMPACT_PRETTY_FUNCTION__ __FUNCTION__
#endif

#define PROFILE_FUNCTION() Engine::ProfilerSection s_sect(__COMPACT_PRETTY_FUNCTION__);
#define PROFILE_SECTION(id) Engine::ProfilerSection s_sect(id);

namespace Engine
{
	class ProfilerSection
	{
	public:
		ProfilerSection(const String& name);
		~ProfilerSection();
	private:
		String m_name;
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
		static void BeginSection(const String& name);
		static void EndSection(const String& name);
		static void BeginTiming();
		static float EndTiming();

		static HashMap<String, ProfilerEntry>& GetEntries();
	};
}