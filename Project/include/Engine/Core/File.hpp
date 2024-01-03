#pragma once

#include "Engine/Containers/List.hpp"
#include "Engine/Containers/String.hpp"

#include <functional>

struct FileHandle
{
	String filepath;
	String filename;
	bool isDirectory = false;
};

using FindEachCallback = std::function<void(const String& path, const String& name)>;

class File
{
public:
	static void AddWildcard(const String& wildcard, const String& value);

	static bool Exists(const String& path);
	static uint64_t LastWrite(const String& filename);
	static String GetPath(const String& filename);

	static String GetExt(const String& filename);
	static String RemoveExt(const String& filename);

	static bool CreateDirectory(const String& path);

	static bool ListFiles(const String& root, List<FileHandle>& files);
	static bool Find(const String& root, const String& filename, String& filepath);
	static void FindEach(const String& root, const String& ext, const FindEachCallback& callback);

	static List<char> ReadBinaryFile(const String& filename);
	static String ReadTextFile(const String& filename);
	static bool WriteTextFile(const String& filename, const String& text);

private:
	friend class Application;
	static void Initialize();
};