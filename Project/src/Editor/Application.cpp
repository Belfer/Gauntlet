#include "Editor/Application.hpp"
#include "Engine/Application.hpp"
#include "Engine/Window.hpp"
#include "Editor/Inspector.hpp"

#include <cstdlib>

int Editor::Application::Run(int argc, char** argv)
{
	if (!Engine::Application::Initialize())
		return EXIT_FAILURE;

	Editor::Inspector::Initialize();

	while (Engine::Application::IsRunning())
	{
		Engine::Application::PollEvents();

		if (!Editor::Inspector::IsPaused())
			Engine::Application::Update();

		Engine::Application::Render();
		Editor::Inspector::Render();

		Engine::Application::Display();
	}

	Editor::Inspector::Shutdown();
	Engine::Application::Shutdown();

	return EXIT_SUCCESS;
}

void Editor::Application::Reload()
{
	Engine::Application::Reload();
}