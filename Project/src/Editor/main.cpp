#include "Engine/Application.hpp"
#include "Engine/Window.hpp"
#include "Editor/Inspector.hpp"

#include <cstdlib>

namespace Engine
{
	class EditorApplication
	{
	public:
		static int Run(int argc, char** argv)
		{
			if (!Application::Initialize())
				return EXIT_FAILURE;

			Editor::Inspector::Initialize();

			while (Application::IsRunning())
			{
				Application::PollEvents();

				if (!Editor::Inspector::IsPaused())
					Application::Update();

				Application::Render();
				Editor::Inspector::Render();

				Application::Display();
			}

			Editor::Inspector::Shutdown();

			Application::Shutdown();
			return EXIT_SUCCESS;
		}
	};
}

int main(int argc, char** argv)
{
	return Engine::EditorApplication::Run(argc, argv);
}