#pragma once

#include <gauntlet/engine/core/asset_id.hpp>

// The Resources panel (RESOURCE_SYSTEM.md, section 8): what is loaded and who holds it, every asset
// the registry knows, problems (missing references, failed loads, duplicates) and the history of
// loads and unloads. Selecting an asset shows its header, holders, references and referenced-by.
class ResourcesView
{
public:
	static void Present(bool& show);

	// Opens the panel with [id] selected (from the asset inspector).
	static void Select(const AssetId& id);
	// Whether a Select wants the panel opened; true once.
	static bool ConsumeShowRequest();
};
