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

	// Waits for the display's refresh before showing each frame (on by default).
	static void SetVSync(bool on);

	// Fills the screen (borderless, at the desktop's resolution) or goes back to a window.
	// The editor ignores this: there the editor owns the window.
	static void SetFullscreen(bool on);
	static bool IsFullscreen();

	// Keeps the mouse inside this part of the window (window coordinates), while it has focus.
	static void SetMouseRect(int x, int y, int width, int height);
	static void ClearMouseRect();

	// Called when the user closes the window; returning false keeps it open (the editor asks
	// to save first). nullptr closes straight away.
	static void SetCloseGuard(bool (*guard)());
		
private:
	friend class Runtime;

	static bool Create();
	static void Destroy();

	static void* GetDevicePtr();  // the SDL_Window
	static void* GetContextPtr(); // its SDL_GLContext

	static bool IsOpen();
	static void PollEvents();
	static void Display();
};