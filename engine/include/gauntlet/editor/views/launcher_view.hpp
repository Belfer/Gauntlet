#pragma once

#include <gauntlet/engine/containers/string.hpp>

struct ImDrawList;
struct ImVec2;

// The start screen, shown when the editor starts without a project: recent projects,
// New project and Open project. Also the New project form the File menu uses.
class LauncherView
{
public:
	// Draws the start screen over the whole window. Returns the project to open, or "".
	static String Present();

	// The New project form (name and location). Returns the created project file, or "".
	// cancelled is set when the user backs out.
	static String NewProjectForm(bool& cancelled);
	static void ResetNewProjectForm();

	// The Gauntlet logo (the app icon), size pixels square, top left at pos.
	static void DrawLogo(ImDrawList* drawList, const ImVec2& pos, float size);
};
