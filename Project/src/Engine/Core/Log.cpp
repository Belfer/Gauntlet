#include "Engine/Core/Log.hpp"

//#ifdef BUILD_DEBUG
#define LOG_LEVEL_OUTPUT 4
//#else
//#define LOG_LEVEL_OUTPUT 3
//#endif

void Log::PrintImpl(LogLevel level, const String& message)
{
	LogEntry entry;
	entry.level = level;

	switch (level)
	{
#if LOG_LEVEL_OUTPUT > 3
	case LogLevel::DEBUG:
		entry.message = "[DEBUG] " + message;
		break;
#endif

#if LOG_LEVEL_OUTPUT > 2
	case LogLevel::INFO:
		entry.message = "[INFO] " + message;
		break;
#endif

#if LOG_LEVEL_OUTPUT > 1
	case LogLevel::WARNING:
		entry.message = "[WARNING] " + message;
		break;
#endif

#if LOG_LEVEL_OUTPUT > 0
	case LogLevel::ERROR:
		entry.message = "[ERROR] " + message;
		break;
#endif
	}

	GetLogStorage().Add(entry);

#ifndef EDITOR_BUILD
	fmt::print(entry.message);
#endif
}