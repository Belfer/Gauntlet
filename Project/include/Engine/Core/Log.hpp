#pragma once

#include "Engine/Containers/Array.hpp"
#include "Engine/Containers/List.hpp"
#include "Engine/Containers/String.hpp"

#include <fmt/core.h>

// TODO: Templates and FMT is a bit messy, honestly a custom solution wouldn't even be that bad at this point.

enum struct LogLevel { DEBUG, INFO, WARNING, ERROR };

struct LogEntry
{
	LogLevel level = LogLevel::INFO;
	String message;
};

class Log
{
public:
	template <typename... Args>
	static void Debug(const String& message, Args&&... args)
	{
		Print(LogLevel::DEBUG, message, std::forward<Args>(args)...);
	}

	template <typename... Args>
	static void Info(const String& message, Args&&... args)
	{
		Print(LogLevel::INFO, message, std::forward<Args>(args)...);
	}

	template <typename... Args>
	static void Warning(const String& message, Args&&... args)
	{
		Print(LogLevel::WARNING, message, std::forward<Args>(args)...);
	}

	template <typename... Args>
	static void Error(const String& message, Args&&... args)
	{
		Print(LogLevel::ERROR, message, std::forward<Args>(args)...);
	}

	template <typename... Args>
	static void Print(LogLevel level, const String& message, Args&&... args)
	{
		PrintImpl(level, fmt::format(message + "\n", std::forward<Args>(args)...));
	}

	static const List<LogEntry>& GetLogs() { return GetLogStorage(); }
	static void Clear() { GetLogStorage().Clear(); }

private:
	static void PrintImpl(LogLevel level, const String& message);

	static List<LogEntry>& GetLogStorage()
	{
		static List<LogEntry> s_logStorage;
		return s_logStorage;
	}
};