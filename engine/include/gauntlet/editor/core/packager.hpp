#pragma once

#include <gauntlet/engine/containers/string.hpp>

// Packages the game from the editor without a compiler: copies the game executable
// that was built next to the editor, its assets and project settings into a folder,
// and can zip it. Runs on a background thread.
struct PackageOptions
{
	String outputDir;   // the package goes in <outputDir>/<Title>
	bool zip = true;    // also write <outputDir>/<Title>.zip
	bool pack = true;   // assets go in paks/base.gpak; off: copied as loose files into assets/
};

enum struct PackageState
{
	IDLE,
	RUNNING,
	DONE,
	FAILED
};

class Packager
{
public:
	static bool Start(const PackageOptions& options);

	// Call once a frame: finishes a completed run and logs the result.
	static void Update();
	static void Shutdown();

	static PackageState GetState();
	static float GetProgress();
	static String GetStatus();

	static String GetPackageDir();   // the folder of the last run
	static String GetZipPath();      // empty when no zip was made

	// The game executable the editor would package, and whether it exists.
	static String GetGameExecutable();
	// The game's file name in the package: its title without spaces, e.g. GildedSin.exe.
	static String GetPackagedExecutableName();
	static bool IsDebugBuild();
	// Gives the project a "Project Id" setting if it has none (it names the per-user secrets
	// store) and points Secrets at it. False if it couldn't.
	static bool EnsureProjectId();
};
