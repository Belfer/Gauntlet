#include <gauntlet/engine/core/application.hpp>

// Hooks for native game code around the engine's own start, stop and script reload.
// Projects are assets and Wren scripts, so these do nothing by default.

bool Application::Initialize()
{
	return true;
}

void Application::Shutdown()
{
}

void Application::Reload()
{
}
