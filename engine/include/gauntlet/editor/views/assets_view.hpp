#pragma once

#include <gauntlet/engine/containers/string.hpp>

class AssetsView
{
public:
	static void Initialize();
	static void Shutdown();

	static void Present(bool& show);

	// Brings the panel forward with the asset's folder open, scrolls to the asset and flashes
	// it, like Unity's ping. The selection stays as it is.
	static void Reveal(const String& path);
	// Whether a Reveal wants the panel opened (it may be closed); true once.
	static bool ConsumeShowRequest();
};