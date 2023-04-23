#pragma once

#include "Engine/Utils.hpp"

namespace Engine
{
	class Application
	{
	public:
		static int Run(int argc, char** argv);

	private:
		static bool Initialize();
		static void Shutdown();

		static void Update(f32 dt);
		static void Render();
	};
}