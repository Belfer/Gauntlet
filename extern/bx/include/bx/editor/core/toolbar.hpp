#pragma once

struct ImFont;

class Toolbar
{
public:
	static void Initialize();
	static void Shutdown();

	static void Present();

	static void Reset();
	static bool IsPlaying();
	static bool IsPaused();
	static bool ConsumeNextFrame();

	// Icon-only font rasterized at a large size, for crisp asset thumbnails.
	static ImFont* GetLargeIconFont();
};