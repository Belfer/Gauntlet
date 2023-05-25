#pragma once

#include <string>
#include <vector>

namespace Engine
{
	class FileHandle
	{
	public:
		FileHandle(const std::string& filename, bool isDirectory)
			: m_filename(filename), m_isDirectory(isDirectory)
		{}

		inline const std::string& GetFilename() const { return m_filename; }
		inline bool IsDirectory() const { return m_isDirectory; }

	private:
		std::string m_filename;
		bool m_isDirectory = false;
	};

	class File
	{
	public:
		static void AddWildcard(const std::string& wildcard, const std::string& value);

		static bool Exists(const std::string& path);
		static uint64_t LastWrite(const std::string& filename);
		static std::string GetPath(const std::string& filename);

		static bool CreateDirectory(const std::string& path);
		static bool Find(const std::string& root, const std::string& filename, std::string& filepath);
		static bool ListFiles(const std::string& root, std::vector<FileHandle>& files);

		static std::vector<char> ReadBinaryFile(const std::string& filename);
		static std::string ReadTextFile(const std::string& filename);
		static bool WriteTextFile(const std::string& filename, const std::string& text);
		
	private:
		friend class Application;
		static void Initialize();
	};
}