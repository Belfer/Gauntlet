#pragma once

#include <gauntlet/engine/containers/string.hpp>

// A searchable list of the project's assets of one type, in a popup: type to filter by name or
// folder, arrows and Enter (or a click) to pick. For fields where dragging from the Assets
// panel isn't the only way in, and for lists too long for a menu (scenes).
class AssetPicker
{
public:
	// Opens the picker with this id, listing assets with the extension ext ("scene", "mesh"...).
	static void Open(const char* id, const char* ext);

	// Draws the picker if it is open. Returns the picked path for one frame ("" when None was
	// picked and allowNone is set), otherwise nullptr. current is highlighted.
	static const char* Draw(const char* id, const String& current, bool allowNone = false);

	// An asset reference: a framed box with the asset type's icon and the file's name (no
	// folders), cut short with "..." when it doesn't fit; the full path is in the tooltip.
	// Clicking opens the picker under it, and assets of the type can be dropped on it (it
	// lights up while one is dragged). Returns the picked or dropped path for one frame.
	// width <= 0 fills the line, less that many square buttons (trailingButtons) after it.
	// suffix is drawn after the name in the accent colour (an unsaved-changes " *").
	struct FieldOptions
	{
		int trailingButtons = 0;
		const char* empty = "None";
		bool allowNone = false;
		float width = 0.0f;
		const char* suffix = nullptr;
		const char* tooltip = nullptr; // replaces the default "Click to pick..." line
		const char* label = nullptr;   // shown instead of the file's name (a built-in resource's)
		bool* clicked = nullptr;       // when set, a click sets it instead of opening the picker
	};
	static const char* Field(const char* id, const String& path, const char* type, const FieldOptions& options);

	// Opens the picker of the field with this id, as a click on it would. Call it where the
	// field is drawn (same window and id stack), not from inside a popup.
	static void OpenField(const char* id, const char* type);

	// The width a field needs to show this path's name in full (for fields sized to fit).
	static float FieldWidth(const String& path, const char* suffix = nullptr);

	static const char* Icon(const char* type);
};
