#include "gauntlet/engine/core/file.hpp"
#include "gauntlet/engine/core/pack.hpp"
#include "gauntlet/engine/core/secrets.hpp"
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
#include <atomic>
#include <cassert>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <shared_mutex>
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

// The executable's full path, with forward slashes.
static String ExecutablePath()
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
	return path;
}

String File::GetExecutableDir()
{
	const String path = ExecutablePath();
	const auto slash = path.find_last_of('/');
	return slash == String::npos ? String(".") : path.substr(0, slash);
}

bool File::IsPackaged()
{
	return s_packaged;
}

static String s_projectFile;
static String s_shippedProject;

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
	//   Game.exe, paks/base.gpak (assets and project settings, maybe paks/patch_NNN.gpak)
	//   or Game.exe, Game.project (its settings), assets/ (a loose package)
	// Otherwise the data comes from the project opened with SetProject.
	const String exeDir = GetExecutableDir();
#ifndef GAUNTLET_EDITOR_BUILD
	// The assets are packed in paks/*.gpak, or loose in assets/ (File > Package Game with
	// "Pack assets" off), or both, the packs searched first.
	const bool loose = Exists(exeDir + "/assets");
	const bool packed = Exists(exeDir + "/paks");
	if (loose || packed)
	{
		const String projectFile = FindProjectFile(exeDir);
		s_packaged = !projectFile.empty() || Exists(exeDir + "/paks/base.gpak");
		if (s_packaged)
		{
			// A packed game has no .project file: its settings come from the packs. The name
			// stands for the project in messages and is never opened.
			if (!projectFile.empty())
				s_projectFile = projectFile;
			else
			{
				const String exe = ExecutablePath();
				s_projectFile = exeDir + "/" + RemoveExt(exe.substr(exe.find_last_of('/') + 1)) + ".project";
			}
			AddWildcard("[project]", exeDir);
			if (loose)
				AddWildcard("[assets]", exeDir + "/assets");
			else
				s_wildcards["[assets]"] = exeDir + "/assets";	// no folder: everything comes from the packs
			if (packed)
				MountPacks(exeDir + "/paks", "[assets]");
			else
				Secrets::SetShipped("{}");	// a packaged game never reads the environment or a store
			if (!loose)
				SetLooseFiles("[assets]", false);
			if (projectFile.empty() && s_shippedProject.empty())
				GAUNTLET_LOGE("The packs in {} have no project settings: package the game again.", exeDir + "/paks");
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
	Secrets::SetProject(s_projectFile);
	return true;
}

const String& File::GetShippedProject()
{
	return s_shippedProject;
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


// Mounts ----------------------------------------------------------------------

namespace
{
	// A read-only stream over bytes it owns, with seeking (headers are read with seekg/tellg).
	class MemoryBuffer final : public std::streambuf
	{
	public:
		explicit MemoryBuffer(List<char> data) : m_data(std::move(data))
		{
			char* begin = m_data.data();
			setg(begin, begin, begin + m_data.size());
		}

	protected:
		pos_type seekoff(off_type off, std::ios_base::seekdir dir, std::ios_base::openmode which) override
		{
			if (!(which & std::ios_base::in))
				return pos_type(off_type(-1));
			off_type base = 0;
			if (dir == std::ios_base::cur) base = gptr() - eback();
			else if (dir == std::ios_base::end) base = egptr() - eback();
			const off_type target = base + off;
			if (target < 0 || target > egptr() - eback())
				return pos_type(off_type(-1));
			setg(eback(), eback() + target, egptr());
			return pos_type(target);
		}

		pos_type seekpos(pos_type pos, std::ios_base::openmode which) override
		{
			return seekoff(off_type(pos), std::ios_base::beg, which);
		}

		std::streamsize showmanyc() override
		{
			const std::streamsize left = egptr() - gptr();
			return left > 0 ? left : -1;
		}

	private:
		List<char> m_data;
	};

	// The buffer is a base so it's built before the istream that reads from it.
	struct MemoryBufferHolder
	{
		explicit MemoryBufferHolder(List<char> data) : buffer(std::move(data)) {}
		MemoryBuffer buffer;
	};

	class MemoryStream final : private MemoryBufferHolder, public std::istream
	{
	public:
		explicit MemoryStream(List<char> data)
			: MemoryBufferHolder(std::move(data)), std::istream(&buffer) {}
	};

	struct MountEntry
	{
		String root;
		std::shared_ptr<FileMount> mount;
		int priority = 0;
		u64 order = 0;
	};

	std::shared_mutex s_mountMutex;
	List<MountEntry> s_mounts;
	List<String> s_looseOff;	// roots whose folder on disk isn't searched
	u64 s_mountOrder = 0;
	std::atomic<bool> s_mountsActive{ false };	// any mount or loose-off root: the fast path skips all this

	String Lower(String text)
	{
		for (auto& c : text)
			c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
		return text;
	}

	bool StartsWithNoCase(const String& text, const String& prefix)
	{
		if (text.size() < prefix.size())
			return false;
		for (size_t i = 0; i < prefix.size(); i++)
			if (std::tolower(static_cast<unsigned char>(text[i])) != std::tolower(static_cast<unsigned char>(prefix[i])))
				return false;
		return true;
	}

	String NormalRelative(String path)
	{
		for (auto& c : path)
			if (c == '\\') c = '/';
		String out;
		out.reserve(path.size());
		for (size_t i = 0; i < path.size(); i++)
		{
			if (path[i] == '/' && (out.empty() || out.back() == '/'))
				continue;
			if (path[i] == '.' && (i + 1 == path.size() || path[i + 1] == '/' || path[i + 1] == '\\') && (out.empty() || out.back() == '/'))
				continue; // "./"
			out += path[i];
		}
		while (!out.empty() && out.back() == '/')
			out.pop_back();
		return out;
	}

	// If path is under root (as "[assets]/..." or as the folder it stands for), the rest of it.
	bool UnderRoot(const String& path, const String& root, String& relative)
	{
		String p = path;
		for (auto& c : p)
			if (c == '\\') c = '/';
		size_t skip = String::npos;
		if (p.compare(0, root.size(), root) == 0)
		{
			skip = root.size();
		}
		else
		{
			String folder = File::GetPath(root);
			for (auto& c : folder)
				if (c == '\\') c = '/';
			if (folder != root && StartsWithNoCase(p, folder))
				skip = folder.size();
		}
		if (skip == String::npos || (skip < p.size() && p[skip] != '/'))
			return false;
		relative = NormalRelative(p.substr(skip));
		return true;
	}

	struct Lookup
	{
		List<std::pair<std::shared_ptr<FileMount>, String>> mounts;	// in search order
		bool loose = true;
		bool any = false;	// the path is under a root that has mounts or loose files off
	};

	Lookup FindMounts(const String& path)
	{
		Lookup lookup;
		if (!s_mountsActive.load(std::memory_order_acquire))
			return lookup;
		std::shared_lock<std::shared_mutex> lock(s_mountMutex);
		String relative;
		for (const auto& entry : s_mounts)
		{
			if (UnderRoot(path, entry.root, relative))
			{
				lookup.mounts.emplace_back(entry.mount, relative);
				lookup.any = true;
			}
		}
		for (const auto& root : s_looseOff)
		{
			if (UnderRoot(path, root, relative))
			{
				lookup.loose = false;
				lookup.any = true;
			}
		}
		return lookup;
	}

	void StripCarriageReturns(List<char>& data)
	{
		size_t out = 0;
		for (size_t i = 0; i < data.size(); i++)
		{
			if (data[i] == '\r' && i + 1 < data.size() && data[i + 1] == '\n')
				continue;
			data[out++] = data[i];
		}
		data.resize(out);
	}

	bool ReadFromMounts(const Lookup& lookup, List<char>& data)
	{
		for (const auto& [mount, relative] : lookup.mounts)
			if (!relative.empty() && mount->Read(relative, data))
				return true;
		return false;
	}
}

void MemoryMount::Add(const String& relative, ::List<char> data)
{
	const String path = NormalRelative(relative);
	m_files[Lower(path)] = Entry{ path, std::move(data) };
}

bool MemoryMount::Exists(const String& relative) const
{
	const String key = Lower(NormalRelative(relative));
	if (key.empty() || m_files.count(key))
		return true;
	const String folder = key + "/";
	for (const auto& [path, entry] : m_files)
		if (path.compare(0, folder.size(), folder) == 0)
			return true;
	return false;
}

bool MemoryMount::Read(const String& relative, ::List<char>& data) const
{
	const auto it = m_files.find(Lower(NormalRelative(relative)));
	if (it == m_files.end())
		return false;
	data = it->second.data;
	return true;
}

void MemoryMount::List(const String& folder, ::List<FileHandle>& out) const
{
	const String key = Lower(NormalRelative(folder));
	const String prefix = key.empty() ? key : key + "/";
	HashMap<String, bool> seen;
	for (const auto& [path, entry] : m_files)
	{
		if (path.compare(0, prefix.size(), prefix) != 0)
			continue;
		const size_t slash = path.find('/', prefix.size());
		const size_t end = slash == String::npos ? path.size() : slash;
		const String lowerName = path.substr(prefix.size(), end - prefix.size());
		if (lowerName.empty() || seen.count(lowerName))
			continue;
		seen[lowerName] = true;
		FileHandle handle;
		handle.filename = entry.path.substr(prefix.size(), end - prefix.size());
		handle.isDirectory = slash != String::npos;
		out.emplace_back(handle);
	}
}

InputFile::InputFile(InputFile&&) noexcept = default;
InputFile& InputFile::operator=(InputFile&&) noexcept = default;
InputFile::~InputFile() = default;

std::istream& InputFile::Stream()
{
	if (m_stream)
		return *m_stream;
	// Not open: a stream with no buffer is bad and fails every read, as a failed ifstream does.
	thread_local std::istream s_failed(nullptr);
	return s_failed;
}

void File::Mount(const String& root, std::shared_ptr<FileMount> mount, int priority)
{
	if (!mount)
		return;
	std::unique_lock<std::shared_mutex> lock(s_mountMutex);
	s_mounts.push_back(MountEntry{ root, std::move(mount), priority, ++s_mountOrder });
	std::stable_sort(s_mounts.begin(), s_mounts.end(), [](const MountEntry& a, const MountEntry& b)
	{
		return a.priority != b.priority ? a.priority > b.priority : a.order > b.order;
	});
	s_mountsActive.store(true, std::memory_order_release);
}

void File::Unmount(const FileMount* mount)
{
	std::unique_lock<std::shared_mutex> lock(s_mountMutex);
	s_mounts.erase(std::remove_if(s_mounts.begin(), s_mounts.end(),
		[mount](const MountEntry& e) { return e.mount.get() == mount; }), s_mounts.end());
	s_mountsActive.store(!s_mounts.empty() || !s_looseOff.empty(), std::memory_order_release);
}

void File::SetLooseFiles(const String& root, bool enabled)
{
	std::unique_lock<std::shared_mutex> lock(s_mountMutex);
	s_looseOff.erase(std::remove(s_looseOff.begin(), s_looseOff.end(), root), s_looseOff.end());
	if (!enabled)
		s_looseOff.push_back(root);
	s_mountsActive.store(!s_mounts.empty() || !s_looseOff.empty(), std::memory_order_release);
}

bool File::HasMounts()
{
	std::shared_lock<std::shared_mutex> lock(s_mountMutex);
	return !s_mounts.empty();
}

int File::MountPacks(const String& folder, const String& root)
{
	// base.gpak first, then the rest by name, each above the one before (patch_1 over base).
	List<String> packs;
	std::error_code ec;
	for (const auto& entry : std::filesystem::directory_iterator(std::filesystem::u8path(folder), ec))
		if (entry.is_regular_file(ec) && entry.path().extension() == ".gpak")
			packs.push_back(Generic(entry.path().u8string()));
	std::sort(packs.begin(), packs.end(), [](const String& a, const String& b)
	{
		const bool aBase = a.size() >= 10 && a.compare(a.size() - 10, 10, "/base.gpak") == 0;
		const bool bBase = b.size() >= 10 && b.compare(b.size() - 10, 10, "/base.gpak") == 0;
		return aBase != bBase ? aBase : a < b;
	});

	// Encrypted packs open with the key the packager wrote into this player.
	const Pack::Key key = Pack::PlayerKey();
	int mounted = 0;
	String secrets;
	for (const auto& path : packs)
	{
		auto pack = std::make_shared<PackMount>();
		String error;
		if (!pack->Open(path, key, &error))
		{
			GAUNTLET_LOGE("Pack not mounted: {}", error);
			continue;
		}
		GAUNTLET_LOGI("Mounted {} ({} files{}) on {}", path, pack->GetEntries().size(), pack->IsEncrypted() ? ", encrypted" : "", root);
		// The secrets of the highest pack that has them.
		List<char> data;
		if (pack->ReadHidden(Pack::SECRETS_ENTRY, data))
			secrets.assign(data.begin(), data.end());
		// Likewise the project settings.
		if (pack->ReadHidden(Pack::PROJECT_ENTRY, data))
			s_shippedProject.assign(data.begin(), data.end());
		Mount(root, std::move(pack), mounted++);
	}
	// A packaged game reads secrets only from its packs, never the environment or a store.
	Secrets::SetShipped(secrets.empty() ? String("{}") : secrets);
	std::fill(secrets.begin(), secrets.end(), '\0');
	return mounted;
}

InputFile File::Open(const String& filename, bool binary)
{
	InputFile file;
	const Lookup lookup = FindMounts(filename);
	List<char> data;
	if (ReadFromMounts(lookup, data))
	{
		if (!binary)
			StripCarriageReturns(data);
		file.m_stream = std::make_unique<MemoryStream>(std::move(data));
		file.m_fromMount = true;
		return file;
	}
	if (!lookup.loose)
		return file;

	auto stream = std::make_unique<std::ifstream>(GetPath(filename), binary ? (std::ios::in | std::ios::binary) : std::ios::in);
	if (stream->is_open())
		file.m_stream = std::move(stream);
	return file;
}

List<char> File::ReadBinaryFile(const String& filename)
{
	const Lookup lookup = FindMounts(filename);
	{
		List<char> data;
		if (ReadFromMounts(lookup, data))
			return data;
	}
	const auto path = GetPath(filename);
	if (!lookup.loose)
	{
		GAUNTLET_LOGE("File {} is in no mount", filename);
		return List<char>();
	}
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
	const Lookup lookup = FindMounts(filename);
	{
		List<char> data;
		if (ReadFromMounts(lookup, data))
		{
			StripCarriageReturns(data);
			return String(data.begin(), data.end());
		}
	}
	const auto path = GetPath(filename);
	if (!lookup.loose)
	{
		GAUNTLET_LOGE("File {} is in no mount", filename);
		return String();
	}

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
	const Lookup lookup = FindMounts(path);
	for (const auto& [mount, relative] : lookup.mounts)
		if (!relative.empty() && mount->Exists(relative))
			return true;
	if (!lookup.loose)
	{
		// The root itself still exists as a folder name.
		for (const auto& [mount, rel] : lookup.mounts)
			if (rel.empty())
				return true;
		return false;
	}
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
	const Lookup lookup = FindMounts(root);
	bool found = false;
	if (lookup.any)
	{
		HashMap<String, bool> seen;
		for (const auto& [mount, relative] : lookup.mounts)
		{
			if (!relative.empty() && !mount->Exists(relative))
				continue;
			List<FileHandle> listed;
			mount->List(relative, listed);
			found = true;
			for (auto& handle : listed)
			{
				const String key = Lower(handle.filename);
				if (seen.count(key))
					continue;
				seen[key] = true;
				handle.filepath = root + "/" + handle.filename;
				files.emplace_back(handle);
			}
		}
		if (lookup.loose)
		{
			List<FileHandle> disk;
			if (ListFilesUnsorted(root, disk))
			{
				found = true;
				for (auto& handle : disk)
					if (!seen.count(Lower(handle.filename)))
						files.emplace_back(handle);
			}
		}
		if (!found)
			return false;
	}
	else if (!ListFilesUnsorted(root, files))
	{
		return false;
	}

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