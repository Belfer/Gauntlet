#pragma once

#include <gauntlet/engine/containers/string.hpp>
#include <gauntlet/engine/core/pack.hpp>

// Packages the game from the editor without a compiler: copies the game executable
// that was built next to the editor, its assets and project settings into a folder,
// and can zip it. Runs on a background thread.
struct PackageOptions
{
	String outputDir;   // the package goes in <outputDir>/<Title>
	bool zip = true;    // also write <outputDir>/<Title>.zip
	bool pack = true;   // assets go in paks/base.gpak; off: copied as loose files into assets/
	bool hardened = false; // ship the hardened player (also on with the project's "Package Player": "hardened")
	// A packed package to patch: its packs are kept, and a new paks/patch_NNN.gpak holds only the
	// files they don't already have as they are now. Ship that file as the patch.
	String patchFrom;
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
	static String GetReportPath();   // <outputDir>/<Title>.report.json, empty when none was written

	// The game executable the editor would package, and whether it exists.
	static String GetGameExecutable();
	// The game's file name in the package: its title without spaces, e.g. GildedSin.exe.
	static String GetPackagedExecutableName();
	static bool IsDebugBuild();
	// Gives the project a "Project Id" setting if it has none (it names the per-user secrets
	// store) and points Secrets at it. False if it couldn't.
	static bool EnsureProjectId();
	// The project's pack key: from Secrets, or made and saved for this user if it has none yet.
	// False with the reason in error.
	static bool ProjectKey(Pack::Key& key, String& error);
	// The hardened player next to the editor (GauntletHardened.exe), built when CMake was given
	// GAUNTLET_HARDENED_KEY.
	static String GetHardenedExecutable();
	// The project settings a package ships: the .project file's JSON without the settings only
	// the editor uses ("Cook ...", "Package ...", "Project Id"). "" if it isn't valid JSON.
	static String ShippedSettings(const String& projectJson);
};
