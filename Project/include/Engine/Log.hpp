#pragma once

#include <fmt/core.h>

namespace Gaun
{
	enum struct LogLevel { DEBUG, INFO, WARNING, ERROR };

	class Log
	{
	public:
		template <typename... Args>
		static void Print(LogLevel level, const std::string& message, Args&&... args)
		{
			switch (level)
			{
			case LogLevel::DEBUG:
				fmt::print("[DEBUG] " + message + "\n", std::forward<Args>(args)...);
				break;
			case LogLevel::INFO:
				fmt::print("[INFO] " + message + "\n", std::forward<Args>(args)...);
				break;
			case LogLevel::WARNING:
				fmt::print("[WARNING] " + message + "\n", std::forward<Args>(args)...);
				break;
			case LogLevel::ERROR:
				fmt::print("[ERROR] " + message + "\n", std::forward<Args>(args)...);
				break;
			}
		}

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
	};
}