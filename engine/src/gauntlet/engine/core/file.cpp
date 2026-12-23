#include "gauntlet/engine/core/file.hpp"
#include <cstring>

#include "gauntlet/engine/core/macros.hpp"
#include "gauntlet/engine/core/guard.hpp"
#include "gauntlet/engine/containers/hash_map.hpp"

#if defined(GAUNTLET_PLATFORM_PC)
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

#elif defined(GAUNTLET_PLATFORM_LINUX)
#include <sys/stat.h>
#include <sys/types.h>
#include <errno.h>
#include <dirent.h>
#include <unistd.h>
#include <pwd.h>
#endif

#if defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

#include <algorithm>
#include <cassert>
#include <cctype>
#include <filesystem>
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
			results.emplace_back(source.substr(prev, next - prev));
		}
		prev = next + 1;
	}

	if (prev < source.size())
	{
		results.emplace_back(source.substr(prev));
	}

	return results;
}

static bool s_packaged = false;

String File::GetExecutableDir()
{
	String path;
#if defined(GAUNTLET_PLATFORM_PC)
	char buffer[MAX_PATH];
	DWORD len = GetModuleFileNameA(NULL, buffer, MAX_PATH);
	path.assign(buffer, len);
#elif defined(__APPLE__)
	char buffer[4096];
	uint32_t size = sizeof(buffer);
	if (_NSGetExecutablePath(buffer, &size) == 0)
	{
		std::error_code ec;
		const auto real = std::filesystem::canonical(std::filesystem::u8path(buffer), ec);
		path = ec ? String(buffer) : real.u8string();
	}
#elif defined(GAUNTLET_PLATFORM_LINUX)
	char buffer[4096];
	ssize_t len = readlink("/proc/self/exe", buffer, sizeof(buffer) - 1);
	if (len > 0) path.assign(buffer, (size_t)len);
#endif
	for (auto& c : path)
		if (c == '\\') c = '/';
	const auto slash = path.find_last_of('/');
	return slash == String::npos ? String(".") : path.substr(0, slash);
}

bool File::IsPackaged()
{
	return s_packaged;
}

static String s_projectFile;

static String Generic(String path)
{
	for (auto& c : path)
		if (c == '\\') c = '/';
	return path;
}

// The one .project file directly in a folder, or "".
static String FindProjectFile(const String& dir)
{
	std::error_code ec;
	String found;
	for (const auto& entry : std::filesystem::directory_iterator(std::filesystem::u8path(dir), ec))
	{
		if (!entry.is_regular_file(ec) || entry.path().extension() != ".project")
			continue;
		if (!found.empty())
			return ""; // more than one: not a package
		found = Generic(entry.path().lexically_normal().u8string());
	}
	return found;
}

String File::GetEngineDir()
{
	static const String dir = []()
	{
		const String installed = GetExecutableDir() + "/engine";
		if (Exists(installed + "/wren"))
			return installed;
		return Generic(GAUNTLET_PATH);
	}();
	return dir;
}

String File::GetDefaultProject()
{
#ifdef GAUNTLET_DEFAULT_PROJECT
	const std::filesystem::path demo = std::filesystem::u8path(GAUNTLET_DEFAULT_PROJECT);
	const String sample = GetExecutableDir() + "/samples/" + demo.stem().u8string() + "/" + demo.filename().u8string();
	if (Exists(sample))
		return sample;
	return Exists(GAUNTLET_DEFAULT_PROJECT) ? Generic(GAUNTLET_DEFAULT_PROJECT) : String();
#else
	return String();
#endif
}

void File::Initialize()
{
	// A packaged game keeps its data next to the executable:
	//   Game.exe, Game.project (its settings), assets/
	// Otherwise the data comes from the project opened with SetProject.
	const String exeDir = GetExecutableDir();
#ifndef GAUNTLET_EDITOR_BUILD
	if (Exists(exeDir + "/assets"))
	{
		const String projectFile = FindProjectFile(exeDir);
		s_packaged = !projectFile.empty();
		if (s_packaged)
		{
			s_projectFile = projectFile;
			AddWildcard("[project]", exeDir);
			AddWildcard("[assets]", exeDir + "/assets");
		}
	}
#endif

#ifdef GAUNTLET_EDITOR_BUILD
	// The editor's own files: defaults and icons that ship with the engine.
	AddWildcard("[editor]", GetEngineDir() + "/resources");
#endif
}

bool File::SetProject(const String& projectFile)
{
	std::error_code ec;
	const std::filesystem::path file = std::filesystem::absolute(std::filesystem::u8path(projectFile), ec);
	if (ec || !std::filesystem::is_regular_file(file, ec))
	{
		GAUNTLET_LOGE("Project file not found: {}", projectFile);
		return false;
	}

	s_projectFile = Generic(file.lexically_normal().u8string());
	const String dir = Generic(file.parent_path().lexically_normal().u8string());
	AddWildcard("[project]", dir);
	AddWildcard("[assets]", dir + "/assets");
	return true;
}

const String& File::GetProjectFile()
{
	return s_projectFile;
}

String File::GetProjectDir()
{
	const auto slash = s_projectFile.find_last_of('/');
	return slash == String::npos ? String() : s_projectFile.substr(0, slash);
}

String File::GetProjectName()
{
	const auto slash = s_projectFile.find_last_of('/');
	const String name = slash == String::npos ? s_projectFile : s_projectFile.substr(slash + 1);
	return RemoveExt(name);
}

String File::GetUserDataDir(const String& appName)
{
	String path;
#if defined(GAUNTLET_PLATFORM_PC)
	char* pValue = nullptr;
	size_t len = 0;
	_dupenv_s(&pValue, &len, "APPDATA");
	if (pValue != nullptr)
	{
		path = String(pValue) + "/" + appName;
		free(pValue);
	}
#elif defined(GAUNTLET_PLATFORM_LINUX)
	const char* dataHome = std::getenv("XDG_DATA_HOME");
	const char* homeDir = std::getenv("HOME");
	if (dataHome && *dataHome)
		path = String(dataHome) + "/" + appName;
	else if (homeDir)
		path = String(homeDir) + "/.local/share/" + appName;
#endif
	if (path.empty())
		path = GetExecutableDir() + "/save";
	return Generic(path);
}

String File::FileNameFromTitle(const String& title)
{
	String name;
	for (char c : title)
		if (c != ' ' && c != '\t' && !strchr("<>:\"/\\|?*", c))
			name += c;
	return name.empty() ? String("Game") : name;
}

void File::SetSaveFolder(const String& gameName)
{
	String savePath;

#if defined(GAUNTLET_EDITOR_BUILD)
	// Editor state and play-mode saves stay with the project (its user folder, out of git).
	// With no project open (the start screen), the editor's own per-user folder.
	savePath = s_projectFile.empty() ? GetUserDataDir("Gauntlet Editor") : GetProjectDir() + "/user";
#else
	savePath = GetUserDataDir(FileNameFromTitle(gameName));
#endif

	std::error_code ec;
	std::filesystem::create_directories(std::filesystem::u8path(savePath), ec);
	if (ec)
		GAUNTLET_LOGE("Could not create the save folder {}: {}", savePath, ec.message());

	AddWildcard("[save]", savePath);
}

List<char> File::ReadBinaryFile(const String& filename)
{
	const auto path = GetPath(filename);
	std::ifstream file(path, std::ios::binary | std::ios::ate);
	if (!file.is_open())
	{
		GAUNTLET_LOGE("File {} with full path {} was not found!", filename, path);
		return List<char>();
	}

	const std::streamsize size = file.tellg();
	file.seekg(0, std::ios::beg);
	
	List<char> buffer(size);
	if (file.read(buffer.data(), size))
		return  buffer;

	GAUNTLET_ASSERT(false, "");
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
		GAUNTLET_LOGE("File {} with full path {} was not found!", filename, path);
		return String();
	}

	file.seekg(0, std::ios::end);
	const size_t size = file.tellg();

	String buffer(size, '\0');
	file.seekg(0);
	file.read(&buffer[0], size);

	// Text mode turns CRLF into LF, so fewer characters arrive than the file size.
	buffer.resize((size_t)file.gcount());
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
			GAUNTLET_LOGE("Failed to create directory!");
			GAUNTLET_ASSERT(false, "Create directory failed!");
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
		if (filepath.find(p.first) != String::npos)
			filepath = StringReplace(filepath, p.first, p.second);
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

bool File::Move(const String& oldPath, const String& newPath)
{
	String oldFullPath = File::GetPath(oldPath);
	String newFullPath = File::GetPath(newPath);

#if defined(GAUNTLET_PLATFORM_PC)
	LPCSTR oldFileName = oldFullPath.c_str();
	LPCSTR newFileName = newFullPath.c_str();

	// Attempt to move the file with additional options
	if (MoveFileEx(oldFileName, newFileName, MOVEFILE_COPY_ALLOWED | MOVEFILE_REPLACE_EXISTING))
	{
		GAUNTLET_LOGD("File moved old: ({}) -> new: ({})", oldPath, newPath);
		return true;
	}
	
	GAUNTLET_LOGW("Failed to move file: {}", GetLastError());
	return false;

#elif defined(GAUNTLET_PLATFORM_LINUX)
	GAUNTLET_ASSERT(false, "Delete file not supported!");
	return false;

#else
	GAUNTLET_ASSERT(false, "Delete file not supported!");
	return false;

#endif
}

bool File::Delete(const String& filename)
{
#if defined(GAUNTLET_PLATFORM_PC)
	const String fullpath = GetPath(filename);
	
	DWORD attributes = GetFileAttributes(fullpath.c_str());
	if (attributes == INVALID_FILE_ATTRIBUTES)
	{
		GAUNTLET_LOGD("Invalid path or unable to get attributes. Error code: {}", GetLastError());
		return false;
	}

	if (attributes & FILE_ATTRIBUTE_DIRECTORY)
	{
		if (RemoveDirectory(fullpath.c_str()))
		{
			GAUNTLET_LOGD("Folder deleted: {}", filename);
		}
	}
	else
	{
		if (DeleteFile(fullpath.c_str()))
		{
			GAUNTLET_LOGD("File deleted: {}", filename);
			return true;
		}
	}

	GAUNTLET_LOGW("Failed to delete file: {}", filename);
	return false;

#elif defined(GAUNTLET_PLATFORM_LINUX)
	GAUNTLET_ASSERT(false, "Delete file not supported!");
	return false;

#else
	GAUNTLET_ASSERT(false, "Delete file not supported!");
	return false;

#endif
}

bool File::Exists(const String& path)
{
	const auto filepath = GetPath(path);
	struct stat info;
	return (stat(filepath.c_str(), &info) == 0);
}

bool File::CreateDirectory(const String& path)
{
#if defined(GAUNTLET_PLATFORM_PC)
	BOOL ret = WinCreateDirectory(path.c_str(), NULL);
	switch (GetLastError())
	{
	case ERROR_ALREADY_EXISTS: GAUNTLET_LOGE("Directory already exists, failed to create!"); break;
	case ERROR_PATH_NOT_FOUND: GAUNTLET_LOGE("Directory path not found, failed to create!"); break;
	}
	return ret;

#elif defined(GAUNTLET_PLATFORM_LINUX)
	int ret = mkdir(path.c_str(), 0755);
    if (ret == 0)
        return true;

	switch (errno)
	{
	case EEXIST: GAUNTLET_LOGE("Directory already exists, failed to create!"); break;
	case ENOENT: GAUNTLET_LOGE("Directory path not found, failed to create!"); break;
	default: GAUNTLET_LOGE("Failed to create directory: %s", strerror(errno)); break;
	}
	return false;
#else
	GAUNTLET_ASSERT(false, "Create directory not supported!");
	return false;
#endif
}

u64 File::LastWrite(const String& filename)
{
#if (defined(GAUNTLET_PLATFORM_PC) || defined(GAUNTLET_PLATFORM_LINUX)) \
&& (defined(GAUNTLET_BUILD_DEBUG) || defined(GAUNTLET_BUILD_PROFILE))
	const auto filepath = GetPath(filename);
	struct stat info;
	if (stat(filename.c_str(), &info) == 0)
	{
		return info.st_mtime;
	}
#endif

	return 0;
}

static bool ListFilesUnsorted(const String& root, List<FileHandle>& files)
{
#if defined(GAUNTLET_PLATFORM_PC)

	String rootPath = File::GetPath(root);

	if (rootPath.size() > (MAX_PATH - 3))
		return false;

	TCHAR szDir[MAX_PATH];
	StringCchCopy(szDir, MAX_PATH, rootPath.c_str());
	StringCchCat(szDir, MAX_PATH, TEXT("\\*"));

	WIN32_FIND_DATA ffd;
	HANDLE hFind = FindFirstFile(szDir, &ffd);
	//HANDLE hFind = FindFirstFileEx(szDir, FindExInfoBasic, &ffd, FindExSearchNameMatch, nullptr, 0);
	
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
			files.emplace_back(fh);
		}
		else
		{
			fh.isDirectory = false;
			files.emplace_back(fh);
		}

	} while (FindNextFile(hFind, &ffd) != 0);

	FindClose(hFind);
	return true;

#elif defined(GAUNTLET_PLATFORM_LINUX)

	String rootPath = File::GetPath(root);

	DIR* dir = opendir(rootPath.c_str());
	if (dir == NULL)
		return false;

	struct dirent* ent;
	while ((ent = readdir(dir)) != NULL)
	{
		FileHandle fh;
		fh.filepath = root + "/" + ent->d_name;
		fh.filename = ent->d_name;

		bool isDir = ent->d_type == DT_DIR;
		if (ent->d_type == DT_UNKNOWN) // some file systems don't fill d_type
		{
			struct stat st;
			isDir = stat((rootPath + "/" + ent->d_name).c_str(), &st) == 0 && S_ISDIR(st.st_mode);
		}

		if (isDir)
		{
			if (strcmp(ent->d_name, ".") == 0) continue;
			if (strcmp(ent->d_name, "..") == 0) continue;

			fh.isDirectory = true;
			files.emplace_back(fh);
		}
		else
		{
			fh.isDirectory = false;
			files.emplace_back(fh);
		}
	}

	closedir(dir);
	return true;

#else

	GAUNTLET_ASSERT(false, "Find file not supported!");
	return false;

#endif
}

// Sorted by name, ignoring case, the way Windows lists NTFS folders. Linux's readdir has no order,
// and scripts are compiled in this order, so it must be the same everywhere: an import cycle can
// depend on which module loads first.
bool File::ListFiles(const String& root, List<FileHandle>& files)
{
	const size_t first = files.size();
	if (!ListFilesUnsorted(root, files))
		return false;

	std::sort(files.begin() + first, files.end(), [](const FileHandle& a, const FileHandle& b)
	{
		const size_t n = (std::min)(a.filename.size(), b.filename.size());
		for (size_t i = 0; i < n; ++i)
		{
			const int ca = std::toupper((unsigned char)a.filename[i]);
			const int cb = std::toupper((unsigned char)b.filename[i]);
			if (ca != cb)
				return ca < cb;
		}
		if (a.filename.size() != b.filename.size())
			return a.filename.size() < b.filename.size();
		return a.filename < b.filename;
	});
	return true;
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