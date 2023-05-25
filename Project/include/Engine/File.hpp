#pragma once

#include <string>
#include <vector>

namespace Engine
{
	//class FileHandle
	//{
	//public:
	//	std::vector<char> ReadBinary();
	//	std::string ReadText();
	//
	//	void WriteText(const std::string& text);
	//
	//private:
	//	std::string m_filename;
	//	uint64_t m_lastWrite;
	//};
	//
	//class FileTree
	//{
	//public:
	//	struct Node
	//	{
	//		bool directory;
	//		FileHandle root;
	//		std::vector<FileHandle> children;
	//	};
	//
	//private:
	//	Node m_root;
	//};

	class File
	{
	public:
		static void AddWildcard(const std::string& wildcard, const std::string& value);

		static bool Exists(const std::string& path);
		static uint64_t LastWrite(const std::string& filename);
		static std::string GetPath(const std::string& filename);

		static bool CreateDirectory(const std::string& path);
		static bool Find(const std::string& root, const std::string& filename, std::string& filepath);

		static std::vector<char> ReadBinaryFile(const std::string& filename);
		static std::string ReadTextFile(const std::string& filename);
		static bool WriteTextFile(const std::string& filename, const std::string& text);
		
	private:
		friend class Application;
		static void Initialize();
	};
}