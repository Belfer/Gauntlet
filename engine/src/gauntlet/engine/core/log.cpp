#include "gauntlet/engine/core/log.hpp"

#include <fmt/core.h>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>
#include <cstdarg>
#include <cstdio>
#include <string>
#include <vector>

#define LOG_LEVEL_OUTPUT 4

static std::vector<LogEntry> g_entries;
// Never destroyed: a crash during exit, after static destructors, still reaches the file.
static std::ofstream& g_file = *new std::ofstream();
static std::mutex g_fileMutex;

static void WriteFile(LogLevel level, const String& message)
{
	std::lock_guard<std::mutex> lock(g_fileMutex);
	if (!g_file.is_open())
		return;
	static const char* const LEVELS[] = { "debug", "info", "warning", "error" };
	g_file << "[" << LEVELS[(int)level] << "] " << message << "\n";
	g_file.flush();
}

void Log::OpenFile(const String& path)
{
	std::lock_guard<std::mutex> lock(g_fileMutex);
	namespace fs = std::filesystem;
	const fs::path file = fs::u8path(path);
	std::error_code ec;
	if (fs::exists(file, ec))
	{
		fs::path prev = file;
		prev.replace_extension(".prev" + file.extension().string());
		fs::rename(file, prev, ec);
	}
	g_file.open(file, std::ios::out | std::ios::trunc);
}

void Log::Flush()
{
	std::lock_guard<std::mutex> lock(g_fileMutex);
	if (g_file.is_open())
		g_file.flush();
}

static constexpr size_t MAX_ENTRIES = 5000;
static const auto g_start = std::chrono::steady_clock::now();

static void AddEntry(LogLevel level, const String& message, const String& source)
{
	// A message repeating itself (every frame, say) is one entry with a count.
	if (!g_entries.empty())
	{
		LogEntry& last = g_entries.back();
		if (last.level == level && last.message == message && last.source == source)
		{
			++last.count;
			return;
		}
	}

	const f64 time = std::chrono::duration<f64>(std::chrono::steady_clock::now() - g_start).count();
	g_entries.emplace_back(level, message, source, time);
	if (g_entries.size() > MAX_ENTRIES)
		g_entries.erase(g_entries.begin(), g_entries.begin() + MAX_ENTRIES / 10);
}

void Log::Print(LogLevel level, const String& message)
{
	std::cout << message << std::endl;
	WriteFile(level, message);
	AddEntry(level, message, String());
}

void Log::Print(const char* file, i32 line, const char* func, LogLevel level, const String& message)
{
	// The file and terminal get the source too; the console shows it on hover.
	String name = file;
	const size_t slash = name.find_last_of("/\\");
	if (slash != String::npos)
		name = name.substr(slash + 1);
	const String source = fmt::format("{}:{} ({})", name, line, func);
	const String str = fmt::format("[{}] {}", source, message);
	std::cout << str << std::endl;
	WriteFile(level, str);
	AddEntry(level, message, source);
}

LogEntry* Log::GetLogs(SizeType& count)
{
	count = g_entries.size();
	return g_entries.data();
}

void Log::Clear()
{
	g_entries.clear();
}