#pragma once

#include <gauntlet/engine/containers/string.hpp>

// The Asset Editor: tabs that show assets you'd want to watch while changing them (a .gameobject
// in 3D, a skeleton with its sockets, an animation with its timeline and events). The Inspector
// stays the place for values: while an asset is open here, the Inspector edits the tab's working
// copy, and nothing is written until Ctrl+S (the tab shows * meanwhile, with its own undo).
class AssetEditorView
{
public:
	static void Initialize();
	static void Shutdown();
	static void Present(bool& show);

	// Whether the Asset Editor can show this file (.gameobject, .skeleton, .animation, .particles).
	static bool CanOpen(const String& path);
	// Opens a tab for the file, or brings its tab forward.
	static void Open(const String& path);
	static bool IsOpen(const String& path);
	// Whether an Open wants the panel shown (it may be closed); true once.
	static bool ConsumeShowRequest();

	// In the Inspector: the controls for an asset open in a tab, editing its working copy.
	// False if it isn't open here (the Inspector then edits the file itself).
	static bool Inspect(const String& path);

	// Ctrl+S, Ctrl+Z and Ctrl+Y while the Asset Editor, or the Inspector showing one of its
	// tabs, has focus. True when it took the shortcut.
	static bool HandleShortcuts();

	static bool HasUnsavedChanges();
	static int UnsavedCount();
	static bool SaveAll();
};
