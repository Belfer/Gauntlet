#pragma once

#include <gauntlet/engine/core/type.hpp>

struct ImFont;

class Toolbar
{
public:
	static void Initialize();
	static void Shutdown();

	// Theme and fonts. Initialize calls it; the start screen too.
	static void InitializeStyle(bool lightTheme);

	static void Present();

	static void Reset();
	static bool IsPlaying();
	static bool IsPaused();
	static bool ConsumeNextFrame();
	static void StopPlaying();

	// Opens another scene (saving this one first when it has changes).
	static void OpenScene(const String& path);
	// Reloads the scripts and the scene, keeping the undo history.
	static void ReloadScene();

	// Icon-only font rasterized at a large size, for crisp asset thumbnails.
	static ImFont* GetLargeIconFont();
	static ImFont* GetMonoFont();
	static ImFont* GetBoldFont();
};