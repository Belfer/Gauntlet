#include "Engine/Runtime.hpp"
#include "Engine/Application.hpp"

#include <cstdlib>

using namespace Engine;

int Runtime::Launch(int argc, char** argv)
{
	if (!Application::Initialize())
		return EXIT_FAILURE;

	while (Application::IsRunning())
	{
		Application::PollEvents();
		Application::Update();
		Application::Render();
		Application::Display();
	}

	Application::Shutdown();
	return EXIT_SUCCESS;
}