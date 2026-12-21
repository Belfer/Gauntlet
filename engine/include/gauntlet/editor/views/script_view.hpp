#pragma once

#include "gauntlet/engine/core/byte_types.hpp"
#include "gauntlet/engine/containers/string.hpp"

// The script editor and the Wren debugger panels, drawn with ImWren (engine/extern/ImWren).
class ScriptView
{
public:
	static void Initialize();
	static void Shutdown();

	// Once a frame, before the panels: shortcuts, files changed on disk, and showing where the
	// debugger stopped.
	static void Update(bool& showEditor, bool& showDebugger);

	static void Present(bool& show);         // the editor: one tab per open file
	static void PresentDebugger(bool& show); // call stack, breakpoints and variables

	// Opens a file in the editor (or focuses it), optionally at a 1-based line.
	static void Open(const String& path, i32 line = -1);
	static bool HasUnsavedChanges();
	static int UnsavedCount();
	// Saves every script with changes; false if one couldn't be written.
	static bool SaveAll();
};
