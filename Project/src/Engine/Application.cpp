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

		while (IsRunning())
		{
			PollEvents();
			Update();
			Render();
			Display();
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

	bool Application::IsRunning()
	{
		return Window::IsOpen();
	}

	void Application::PollEvents()
	{
		//Script::CollectGarbage();
		Time::Update();
		Window::PollEvents();
	}

	void Application::Update()
	{
		Script::Update();
	}

	void Application::Render()
	{
		Script::Render();
		Graphics::Render();
		Graphics::NewFrame();
	}

	void Application::Display()
	{
		Graphics::EndFrame();
		Window::Display();
	}
}