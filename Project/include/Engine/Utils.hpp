#pragma once

#include <string>

namespace Engine
{
	using u16 = unsigned short;
	using u32 = unsigned int;
	using u64 = unsigned long long;

	using i16 = short;
	using i32 = int;
	using i64 = long long;

	using f32 = float;

	using cchar = const char*;

	class Utils
	{
	public:
		static std::string StringReplace(const std::string& subject, const std::string& search, const std::string& replace)
		{
			std::string result(subject);
			size_t pos = 0;

			while ((pos = subject.find(search, pos)) != std::string::npos)
			{
				result.replace(pos, search.length(), replace);
				pos += search.length();
			}

			return result;
		}
	};
}