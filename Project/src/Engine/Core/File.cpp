#include "Engine/Core/File.hpp"

#include "Engine/Core/Log.hpp"
#include "Engine/Core/Guard.hpp"
#include "Engine/Containers/HashMap.hpp"

#if defined(PLATFORM_PC)
#include <windows.h>
#include <tchar.h> 
#include <stdio.h>
#include <strsafe.h>
#pragma comment(lib, "User32.lib")
#undef CreateDirectory
#ifdef UNICODE
#define WinCreateDirectory  CreateDirectoryW
#else
#define WinCreateDirectory  CreateDirectoryA
#endif // !UNICODE

#elif defined(PLATFORM_LINUX)
#include <sys/stat.h>
#include <dirent.h>

#elif defined(PLATFORM_SWITCH)
#include <nn/fs.h>
#include <nn/nn_Assert.h>
#include <nn/nn_Abort.h>
#include <nn/nn_Log.h>
#include <nn/account/account_ApiForApplications.h>
#include "account_switch.h"
#endif

#include <cassert>
#include <fstream>
#include <sstream>

HashMap<String, String> s_wildcards;

static List<String> StringSplit(const String& source, const char* delimiter, bool keep_empty)
{
	List<String> results;

	size_t prev = 0;
	size_t next = 0;

	while ((next = source.find_first_of(delimiter, prev)) != String::npos)
	{
		if (keep_empty || (next - prev != 0))
		{
			results.Add(source.substr(prev, next - prev));
		}
		prev = next + 1;
	}

	if (prev < source.size())
	{
		results.Add(source.substr(prev));
	}

	return results;
}

void File::Initialize()
{
#if defined(PLATFORM_PC) || defined(PLATFORM_LINUX)
	AddWildcard("[game]", GAME_PATH);
	AddWildcard("[assets]", GAME_PATH"/Assets");
	AddWildcard("[settings]", GAME_PATH"/Settings");
	AddWildcard("[source]", GAME_PATH"/Source");

#elif defined(PLATFORM_SWITCH)
	nn::Result result;
	size_t cacheSize = 0;

	char* cacheBuffer = nullptr;

	// Mounts the file system.
	// Mounting requires a cache buffer.
	{
		Log::Info("Mount Rom");

		// Gets the buffer size needed for the file system metadata cache.
		// No error handling is needed. An abort occurs within the library when getting fails.
		(void)nn::fs::QueryMountRomCacheSize(&cacheSize);

		cacheBuffer = new char[cacheSize];
		assert(cacheBuffer);

		// Mounts the file system.
		// Do not release the cache buffer until you unmount.
		result = nn::fs::MountRom("rom", cacheBuffer, cacheSize);

		assert(result.IsSuccess());
	}

	// Mount save data
	{
		Log::Info("Mount save data");

		// Get the user identifier from the account
		nn::account::Uid user = nn::account::InvalidUid;
		nn::account::GetUserId(&user, xs::account::get_account_handle());

		// Create the selected user save data.
		// If data already exists, does nothing and returns nn::ResultSuccess.
		result = nn::fs::EnsureSaveData(user);
		if (nn::fs::ResultUsableSpaceNotEnough::Includes(result))
		{
			// Error handling when the application does not have enough memory is required for the nn::fs::EnsureSaveData() function.
			// The system automatically displays a message indicating that there was not enough capacity to create save data in the error viewer.
			// The application must offer options to cancel account selection and to return to the prior scene.
			NN_ABORT("Usable space not enough.\n");
		}

		// Mount the save data as "save."
		result = nn::fs::MountSaveData("save", user);
		// Always abort when a failure occurs.
		NN_ABORT_UNLESS_RESULT_SUCCESS(result);
	}

	AddWildcard("[game]", "rom:");
	AddWildcard("[save]", "save:");

#elif defined(PLATFORM_PS5)	
	AddWildcard("[games]", "/app0");
#endif

	// All platforms
	if (!Exists("[settings]/.ini"))
	{
		Log::Warning("Not game .ini file, creating default.");
		File::WriteTextFile("[settings]/.ini", "GameName");
	}

	auto gameStr = ReadTextFile("[settings]/.ini");
	if (gameStr.empty())
	{
		gameStr = "GameName";
		Log::Warning("Game .ini does not have game name, setting to default.");
		File::WriteTextFile("[settings]/.ini", gameStr);
	}

#if defined(PLATFORM_PC)
	char* pValue;
	size_t len;
	_dupenv_s(&pValue, &len, "APPDATA");

	if (pValue != nullptr)
	{
		String save_path = fmt::format("{}/{}/", String(pValue), gameStr);
		if (!Exists(save_path))
			CreateDirectory(save_path);

		AddWildcard("[save]", save_path);
	}

#elif defined(PLATFORM_PS5)	
	AddWildcard("[save]", save_path);
#endif
}

List<char> File::ReadBinaryFile(const String& filename)
{
	const auto path = GetPath(filename);
	std::ifstream file(path, std::ios::binary | std::ios::ate);
	if (!file.is_open())
	{
		Log::Error("File {} with full path {} was not found!", filename, path);
		return List<char>();
	}

	const std::streamsize size = file.tellg();
	file.seekg(0, std::ios::beg);
	
	List<char> buffer(size);
	if (file.read(buffer.Data(), size))
		return  buffer;

	ENGINE_ASSERT(false);
	return List<char>();
}

String File::ReadTextFile(const String& filename)
{
	const auto path = GetPath(filename);

	//std::ifstream file(path);
	//return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());

	std::ifstream file(path);
	if (!file.is_open())
	{
		Log::Error("File {} with full path {} was not found!", filename, path);
		return String();
	}

	file.seekg(0, std::ios::end);
	const size_t size = file.tellg();

	String buffer(size, '\0');
	file.seekg(0);
	file.read(&buffer[0], size);

	return buffer;
}

bool File::WriteTextFile(const String& filename, const String& text)
{
	auto fullpath = GetPath(filename);
	std::ofstream ofs;
	ofs.open(fullpath);

	if (ofs.is_open())
	{
		ofs << text;
		ofs.close();
		return true;
	}
	return false;
}

void File::AddWildcard(const String& wildcard, const String& value)
{
	if (!Exists(value))
	{
		if (!CreateDirectory(value))
		{
			Log::Error("Failed to create directory!");
			ENGINE_ASSERT(false, "Create directory failed!");
		}
	}
	s_wildcards[wildcard] = value;
}

static String StringReplace(
	const String& subject,
	const String& search,
	const String& replace)
{
	String result(subject);
	size_t pos = 0;

	while ((pos = subject.find(search, pos)) != String::npos)
	{
		result.replace(pos, search.length(), replace);
		pos += search.length();
	}

	return result;
}

String File::GetPath(const String& filename)
{
	String filepath = filename;

	for (const auto& p : s_wildcards)
	{
		if (filepath.find(p.key) != String::npos)
			filepath = StringReplace(filepath, p.key, p.value);
	}

	return filepath;
}

String File::GetExt(const String& filename)
{
	return filename.substr(filename.find_last_of(".") + 1);
}

String File::RemoveExt(const String& filename)
{
	return filename.substr(0, filename.find_last_of("."));
}

bool File::Exists(const String& path)
{
	const auto filepath = GetPath(path);
	struct stat info;
	return (stat(filepath.c_str(), &info) == 0);
}

bool File::CreateDirectory(const String& path)
{
#if defined(PLATFORM_PC)
#include <windows.h>
	BOOL ret = WinCreateDirectory(path.c_str(), NULL);
	switch (GetLastError())
	{
	case ERROR_ALREADY_EXISTS: Log::Error("Directory already exists, failed to create!"); break;
	case ERROR_PATH_NOT_FOUND: Log::Error("Directory path not found, failed to create!"); break;
	}
	return ret;
#elif defined(PLATFORM_LINUX)
	ENGINE_ASSERT(false, "Create directory not supported!");
#else
	ENGINE_ASSERT(false, "Create directory not supported!");
#endif
}

uint64_t File::LastWrite(const String& filename)
{
#if (defined(PLATFORM_PC) || defined(PLATFORM_LINUX)) \
&& (defined(BUILD_DEBUG) || defined(BUILD_PROFILE))
	const auto filepath = GetPath(filename);
	struct stat info;
	if (stat(filename.c_str(), &info) == 0)
	{
		return info.st_mtime;
	}
#endif

	return 0;
}

bool File::ListFiles(const String& root, List<FileHandle>& files)
{
#if defined(PLATFORM_PC)

	String rootPath = GetPath(root);

	if (rootPath.size() > (MAX_PATH - 3))
		return false;

	TCHAR szDir[MAX_PATH];
	StringCchCopy(szDir, MAX_PATH, rootPath.c_str());
	StringCchCat(szDir, MAX_PATH, TEXT("\\*"));

	WIN32_FIND_DATA ffd;
	HANDLE hFind = FindFirstFile(szDir, &ffd);
	if (hFind == INVALID_HANDLE_VALUE)
		return false;

	do
	{
		FileHandle fh;
		fh.filepath = root + "/" + ffd.cFileName;
		fh.filename = ffd.cFileName;

		if (ffd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
		{
			if (strcmp(ffd.cFileName, ".") == 0) continue;
			if (strcmp(ffd.cFileName, "..") == 0) continue;

			fh.isDirectory = true;
			files.Add(fh);
		}
		else
		{
			fh.isDirectory = false;
			files.Add(fh);
		}

	} while (FindNextFile(hFind, &ffd) != 0);

	FindClose(hFind);
	return true;

#elif defined(PLATFORM_LINUX)

	String rootPath = GetPath(root);

	DIR* dir = opendir(rootPath.c_str());
	if (dir == NULL)
		return false;

	struct dirent* ent;
	while ((ent = readdir(dir)) != NULL)
	{
		if (ent->d_type == DT_DIR)
		{
			if (strcmp(ent->d_name, ".") == 0) continue;
			if (strcmp(ent->d_name, "..") == 0) continue;

			files.emplace_back(FileHandle(ent->d_name, true));
		}
		else
		{
			files.emplace_back(FileHandle(ent->d_name, false));
		}
	}

	closedir(dir);
	return true;

#else

	ENGINE_ASSERT(false, "Find file not supported!");
	return false;

#endif
}

bool File::Find(const String& root, const String& filename, String& filepath)
{
	List<FileHandle> files;
	if (!ListFiles(root, files))
		return false;

	for (const auto& file : files)
	{
		if (file.isDirectory)
		{
			if (File::Find(file.filepath, filename, filepath))
			{
				return true;
			}
		}
		else
		{
			if (file.filename == filename)
			{
				filepath = file.filepath;
				return true;
			}
		}
	}

	return false;
}

void File::FindEach(const String& root, const String& ext, const FindEachCallback& callback)
{
	List<FileHandle> files;
	if (!ListFiles(root, files))
		return;

	for (const auto& file : files)
	{
		if (file.isDirectory)
		{
			FindEach(file.filepath, ext, callback);
			continue;
		}
		
		std::size_t split = file.filename.find_last_of(".");
		const auto& fileName = file.filename.substr(0, split);
		const auto& fileExt = file.filename.substr(split);
		if (fileExt == ext)
		{
			callback(file.filepath, fileName);
		}
	}
}