#pragma once

#include <gauntlet/engine/containers/list.hpp>
#include <gauntlet/engine/containers/string.hpp>

// Gauntlet projects: a folder with a <Name>.project file (name, engine version and project
// settings) and assets/.
// The editor opens one project at a time; opening another starts a new editor process.
// The recent list and the start screen's theme live in the editor's per-user folder
// (%APPDATA%/Gauntlet Editor/projects.json), shared by every project.
class Projects
{
public:
	static void Load();
	static void Save();

	// Most recent first.
	static const List<String>& GetRecent();
	static void AddRecent(const String& projectFile);
	static void RemoveRecent(const String& projectFile);

	static bool GetLightTheme();
	static void SetLightTheme(bool light);

	// The project's name: its .project file name without the extension.
	static String GetName(const String& projectFile);

	// Creates <folder>/<name>/<name>.project with its settings and an empty assets/.
	// Returns the new project file, or an empty string with the reason in error.
	static String Create(const String& folder, const String& name, String& error);

	// Opens the project in a new editor process. The caller then closes this one.
	static bool Launch(const String& projectFile);

	// Native dialogs; empty when cancelled.
	static String BrowseForProject();
	static String BrowseForFolder(const String& start);

	// Where new projects go by default (Documents/Gauntlet Projects).
	static String GetDefaultFolder();
};
