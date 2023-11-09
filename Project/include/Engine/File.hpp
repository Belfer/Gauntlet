#pragma once

#include "Engine/Containers/List.hpp"

#include <string>
#include <vector>
#include <functional>

namespace Engine
{
	struct FileHandle
	{
		std::string filepath;
		std::string filename;
		bool isDirectory = false;
	};

	using FindEachCallback = std::function<void(const std::string& path, const std::string& name)>;

	class File
	{
	public:
		static void AddWildcard(const std::string& wildcard, const std::string& value);

		static bool Exists(const std::string& path);
		static uint64_t LastWrite(const std::string& filename);
		static std::string GetPath(const std::string& filename);

		static bool CreateDirectory(const std::string& path);

		static bool ListFiles(const std::string& root, List<FileHandle>& files);
		static bool Find(const std::string& root, const std::string& filename, std::string& filepath);
		static void FindEach(const std::string& root, const std::string& ext, const FindEachCallback& callback);

		static std::vector<char> ReadBinaryFile(const std::string& filename);
		static std::string ReadTextFile(const std::string& filename);
		static bool WriteTextFile(const std::string& filename, const std::string& text);

	private:
		friend class Application;
		static void Initialize();
	};
}