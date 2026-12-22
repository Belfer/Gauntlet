#pragma once

#include "gauntlet/engine/core/type.hpp"

// TODO: remove this class
class Screen
{
public:
	static int GetWidth();
	static int GetHeight();

	static void SetWidth(int width);
	static void SetHeight(int height);

	// The editor's Game panel: while set, the game sees the panel's size, not the window's.
	static void SetOverride(int width, int height);
	static void ClearOverride();

	// A script asked to quit: the game closes, the editor stops playing.
	static void RequestQuit();
	static bool ConsumeQuitRequest();
};

ENUM(CursorMode, NORMAL, HIDDEN, DISABLED, CAPTURED);

class Window
{
public:
	static void GetSize(int* width, int* height);

	static void SetCursorMode(CursorMode mode);
		
private:
	friend class Runtime;

	static bool Create();
	static void Destroy();

	static void* GetDevicePtr();

	static bool IsOpen();
	static void PollEvents();
	static void Display();
};