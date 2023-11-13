#pragma once

class Toolbar
{
public:
	static void Initialize();
	static void Inspect();

	static bool IsPlaying();
	static bool IsPaused();
};