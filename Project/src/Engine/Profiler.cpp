#include "Engine/Profiler.hpp"

using namespace Engine;

static HashMap<String, ProfilerEntry> s_entries;
static Timer timer;

ProfilerSection::ProfilerSection(const String& name) : m_name(name)
{
    Profiler::BeginSection(m_name);
}

ProfilerSection::~ProfilerSection()
{
    Profiler::EndSection(m_name);
}

void Profiler::BeginSection(const String& name)
{
//#ifdef BUILD_DEBUG
    s_entries[name].start = Clock::now();
//#endif
}

void Profiler::EndSection(const String& name)
{
//#ifdef BUILD_DEBUG
    auto& e = s_entries[name];
    e.end = Clock::now();
    e.accum += e.end - e.start;
//#endif
}

void Profiler::BeginTiming()
{
    timer.Start();
}

float Profiler::EndTiming()
{
    return timer.Elapsed();
}

HashMap<String, ProfilerEntry>& Profiler::GetEntries()
{
    return s_entries;
}