#pragma once

namespace Editor
{
	class Inspector
	{
	public:
		static void Initialize();
		static void Shutdown();
		static void Render();
		static bool IsPaused();
	};
}