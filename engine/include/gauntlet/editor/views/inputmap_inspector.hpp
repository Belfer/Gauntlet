#pragma once

#include <gauntlet/engine/containers/string.hpp>

// The Inspector for an .inputmap asset: its actions, each action's deadzone and the keys, buttons
// and sticks that trigger it. "Add event" waits for a key or pad press. Every change is saved to
// the file at once, and reaches a running game straight away if it uses this map.
class InputMapInspector
{
public:
	static void Inspect(const String& path);

	// A new .inputmap in the folder, with the usual ui_* actions, and returns its path.
	static String CreateAsset(const String& folder);
};
