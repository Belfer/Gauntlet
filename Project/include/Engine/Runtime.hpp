#pragma once

namespace Engine
{
	// Split engine loop from application (for game vs editor impls)
	class Runtime
	{
	public:
		static int Launch(int argc, char** argv);
	};
}