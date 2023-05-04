#pragma once

#if defined(PLATFORM_PC) && (defined(DEBUG) || defined(PROFILE))
namespace xs::inspector
{
	void initialize();
	void shutdown();
	void render(float dt);
	bool paused();
}
#endif