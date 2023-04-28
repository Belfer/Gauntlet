#include "Engine/Application.hpp"

#include "Engine/Log.hpp"
#include "Engine/Time.hpp"
#include "Engine/Profiler.hpp"
#include "Engine/File.hpp"
#include "Engine/Script.hpp"
#include "Engine/Window.hpp"
#include "Engine/Graphics.hpp"

namespace Engine
{
	int Application::Run(int argc, char** argv)
	{
		if (!Initialize())
			return EXIT_FAILURE;

		while (Window::IsOpen())
		{
			Update();
			Render();
		}

		Shutdown();
		return EXIT_SUCCESS;
	}

	bool Application::Initialize()
	{
		Time::Initialize();
		File::Initialize();

		Script::Configure();

		if (!Window::Create())
		{
			Log::Error("Failed to create window!");
			return false;
		}

		if (!Graphics::Initialize())
		{
			Log::Error("Failed to initialize graphics!");
			return false;
		}

		Script::Initialize();

		return true;
	}

	void Application::Shutdown()
	{
		Script::Shutdown();
		Graphics::Shutdown();
		Window::Destroy();
	}

	void Application::Update()
	{
		Time::Update();
		Window::PollEvents();
		Script::Update();
	}

	void Application::Render()
	{
		Graphics::NewFrame();
		Script::Render();
		//Profiler::DrawUI();
		Graphics::Render();
		Window::Display();
	}
}