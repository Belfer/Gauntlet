#pragma once

namespace Editor
{
	class Toolbar
	{
	public:
		static void Initialize();
		static void Inspect();

		static bool IsPlaying();
		static bool IsPaused();
	};
}