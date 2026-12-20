#include "gauntlet/engine/core/log.hpp"

#include <fmt/core.h>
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

void Log::Print(LogLevel level, const String& message)
{
	std::cout << message << std::endl;
	WriteFile(level, message);

	if (level == LogLevel::LOG_DEBUG)
		return;

	// Output the formatted string to the console
	g_entries.emplace_back(level, message);

	if (g_entries.size() > 1024)
		g_entries.erase(g_entries.begin());
}

void Log::Print(const char* file, i32 line, const char* func, LogLevel level, const String& message)
{
	String str = fmt::format("[{}:{} ({})]\n{}", file, line, func, message);
	Print(level, str);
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