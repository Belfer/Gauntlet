#pragma once

namespace Editor
{
	class Application
	{
	public:
		static int Run(int argc, char** argv);

	private:
		static void Initialize();
		static void Shutdown();

		static void Inspect();
		static bool IsPaused();
	};
}