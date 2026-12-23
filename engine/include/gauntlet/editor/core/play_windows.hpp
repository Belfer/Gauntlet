#pragma once

#include <gauntlet/engine/containers/string.hpp>

// Play with more than one copy of the game, for trying a network game from the editor: the
// editor's Game view is the first, and the rest run as the game would, each in its own window.
// Each starts as the game does; with "Play Online" on, the editor's game hosts and the windows
// join it. They close when play stops. Kept in the editor settings: "Play Windows", "Play Online", "Play Window Arguments".
class PlayWindows
{
public:
	static void Initialize();

	// Play started: hosts in the editor and launches the other windows (when there are any).
	static void Start();
	// Play stopped: closes the windows it launched that are still open.
	static void Stop();

	// How many copies Play runs, the editor's included (1 to 4).
	static int GetCount();
	// The settings, for a popup beside the Play button.
	static void DrawSettings();
};
