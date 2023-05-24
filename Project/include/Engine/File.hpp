#pragma once

#include <string>
#include <vector>

namespace Engine
{
	class File
	{
	public:
		static void Initialize();
		static std::vector<char> ReadBinaryFile(const std::string& filename);
		static std::string ReadTextFile(const std::string& filename);
		static bool WriteTextFile(const std::string& filename, const std::string& text);
		static void AddWildcard(const std::string& wildcard, const std::string& value);
		static std::string GetPath(const std::string& filename);
		static bool Exists(const std::string& path);
		static bool CreateDirectory(const std::string& path);
		static uint64_t LastWrite(const std::string& filename);
		static bool Find(const std::string& root, const std::string& filename, std::string& filepath);
	};
}