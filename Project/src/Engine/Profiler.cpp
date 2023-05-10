#include "Engine/Profiler.hpp"

using namespace Engine;

static std::unordered_map<std::string, ProfilerEntry> s_entries;
static Timer timer;

ProfilerSection::ProfilerSection(const std::string& name) : m_name(name)
{
    Profiler::BeginSection(m_name);
}

ProfilerSection::~ProfilerSection()
{
    Profiler::EndSection(m_name);
}

void Profiler::BeginSection(const std::string& name)
{
#if defined(PLATFORM_PC) || defined(PLATFORM_SWITCH)
    s_entries[name].start = Clock::now();
#endif // defined(PLATFORM_PC) || defined(PLATFORM_SWITCH)
}

void Profiler::EndSection(const std::string& name)
{
#if defined(PLATFORM_PC) || defined(PLATFORM_SWITCH)
    auto& e = s_entries[name];
    e.end = Clock::now();
    e.accum += e.end - e.start;
#endif // defined(PLATFORM_PC) || defined(PLATFORM_SWITCH)
}

void Profiler::BeginTiming()
{
    timer.Start();
}

float Profiler::EndTiming()
{
    return timer.Elapsed();
}

std::unordered_map<std::string, ProfilerEntry>& Profiler::GetEntries()
{
    return s_entries;
}