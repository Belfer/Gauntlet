#include "Editor/EditorApplication.hpp"
#include "Engine/Application.hpp"
#include "Engine/Window.hpp"
#include "Editor/Inspector.hpp"

#include <cstdlib>

using namespace Engine;
using namespace Editor;

int EditorApplication::Run(int argc, char** argv)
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