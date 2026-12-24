#pragma once

#include "gauntlet/engine/core/byte_types.hpp"
#include "gauntlet/engine/core/file_mount.hpp"
#include "gauntlet/engine/containers/list.hpp"
#include "gauntlet/engine/containers/string.hpp"

#include <functional>
#include <memory>

// TODO: Clean up the whole file handle way of working with files
// Would also be nice to implement a watch system to detect changes and re-load them.
// The above may tie in with the resource system.
// Idea: FileHandle may act as a wrapper around a file and a resource which depends on a file can check if it needs reloading.
// Since resources and objects are the go-to way of accesing data in this engine it would never require user code to get the latest data.
// Although changes would still need some sort of chain of events to update any creation made with them 
// (e.g. shaders, textures, etc on the graphics).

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

	// Folder of the running executable, with '/' separators and no trailing slash.
	static String GetExecutableDir();

	// The engine's own files: resources/ (the editor's), wren/ (the engine's script modules)
	// and fonts/. In a release they're in engine/ next to the executable; otherwise in the
	// source tree the build came from.
	static String GetEngineDir();

	// The project to open when none is given: the sample next to the executable in a release
	// (samples/<Name>/<Name>.project), or the build's demo (GAUNTLET_DEFAULT_PROJECT). "" if none.
	static String GetDefaultProject();

	// True when running from a packaged build: paks/base.gpak next to the executable (the project
	// settings inside it), or assets/ and the .project file (a loose package).
	static bool IsPackaged();
	// A packed game's project settings, read from its packs (the highest pack that has them);
	// "" otherwise.
	static const String& GetShippedProject();

	// Opens a project: [project] is the folder holding the .project file (which also holds the
	// project settings), [assets] its assets/ folder.
	static bool SetProject(const String& projectFile);
	static const String& GetProjectFile(); // empty when no project is open
	static String GetProjectDir();
	static String GetProjectName(); // the .project file's name, without the extension

	// The per-user data folder for an application: %APPDATA%/<appName> on Windows.
	static String GetUserDataDir(const String& appName);

	// Points [save] at the per-user folder for this game and creates it.
	// Editor builds keep it inside the project (<project>/user) instead.
	static void SetSaveFolder(const String& gameName);

	// A game's title as a file name: no spaces, and none of the characters a file name can't
	// have ("Gilded Sin" -> "GildedSin"). Names the save folder and a package's files.
	static String FileNameFromTitle(const String& title);

	static bool Exists(const String& path);
	static u64 LastWrite(const String& filename);
	static String GetPath(const String& filename);

	static String GetExt(const String& filename);
	static String RemoveExt(const String& filename);

	static bool Move(const String& oldPath, const String& newPath);
	static bool Delete(const String& path);

	static bool CreateDirectory(const String& path);

	static bool ListFiles(const String& root, List<FileHandle>& files);
	static bool Find(const String& root, const String& filename, String& filepath);
	static void FindEach(const String& root, const String& ext, const FindEachCallback& callback);

	// Reading goes through the mounts on the path's root, then the folder on disk.
	// Every loader reads this way, so the same code loads from loose files and from packs.
	// Text mode drops the '\r' of "\r\n", as std::ifstream's text mode does on Windows.
	static InputFile Open(const String& filename, bool binary = true);
	static List<char> ReadBinaryFile(const String& filename);
	static String ReadTextFile(const String& filename);
	static bool WriteTextFile(const String& filename, const String& text);

	// Mounts: see FileMount. root is a wildcard such as "[assets]". A higher priority is
	// searched first (a patch over the base pack); equal priorities in mount order, newest first.
	static void Mount(const String& root, std::shared_ptr<FileMount> mount, int priority = 0);
	static void Unmount(const FileMount* mount);
	// Whether the folder on disk is searched after a root's mounts (on by default).
	static void SetLooseFiles(const String& root, bool enabled);
	static bool HasMounts();
	// Mounts every .gpak in a folder on root: base.gpak lowest, the others above it by name.
	// Returns how many mounted. A packaged game does this for paks/ at start.
	static int MountPacks(const String& folder, const String& root);

private:
	friend class Runtime;
	static void Initialize();
};