#pragma once

#include <fmt/core.h>

#define LOG_LEVEL_OUTPUT 3

namespace Gaun
{
	enum struct LogLevel { DEBUG, INFO, WARNING, ERROR };

	class Log
	{
	public:
		template <typename... Args>
		static void Debug(const std::string& message, Args&&... args)
		{
			Print(LogLevel::DEBUG, message, std::forward<Args>(args)...);
		}

		template <typename... Args>
		static void Info(const std::string& message, Args&&... args)
		{
			Print(LogLevel::INFO, message, std::forward<Args>(args)...);
		}

		template <typename... Args>
		static void Warning(const std::string& message, Args&&... args)
		{
			Print(LogLevel::WARNING, message, std::forward<Args>(args)...);
		}

		template <typename... Args>
		static void Error(const std::string& message, Args&&... args)
		{
			Print(LogLevel::ERROR, message, std::forward<Args>(args)...);
		}

		template <typename... Args>
		static void Print(LogLevel level, const std::string& message, Args&&... args)
		{
			switch (level)
			{
#if LOG_LEVEL_OUTPUT > 3
			case LogLevel::DEBUG:
				PrintImpl(fmt::format("[DEBUG] " + message + "\n", std::forward<Args>(args)...));
				break;
#endif

#if LOG_LEVEL_OUTPUT > 2
			case LogLevel::INFO:
				PrintImpl(fmt::format("[INFO] " + message + "\n", std::forward<Args>(args)...));
				break;
#endif

#if LOG_LEVEL_OUTPUT > 1
			case LogLevel::WARNING:
				PrintImpl(fmt::format("[WARNING] " + message + "\n", std::forward<Args>(args)...));
				break;
#endif

#if LOG_LEVEL_OUTPUT > 0
			case LogLevel::ERROR:
				PrintImpl(fmt::format("[ERROR] " + message + "\n", std::forward<Args>(args)...));
				break;
#endif
			}
		}

	private:
		static void PrintImpl(const std::string& message);
	};
}