#pragma once

#include <gauntlet/engine/containers/string.hpp>

class Runtime
{
public:
	static int Launch(int argc, char** argv);

	static bool IsRunning();
	static void Close();

	static void Reload();

	// The first command-line argument that names a .project file, or "".
	static String FindProjectArgument(int argc, char** argv)
	{
		for (int i = 1; i < argc; i++)
		{
			const String arg = argv[i];
			if (arg.size() > 8 && arg.compare(arg.size() - 8, 8, ".project") == 0)
				return arg;
		}
		return "";
	}

private:
	// Editor only: the start screen, with just a window and ImGui. Returns the project to open.
	static String RunLauncher();

	static bool Initialize();
	static void Shutdown();
};