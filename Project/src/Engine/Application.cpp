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

		Time time;
		time.Start();

		while (Window::IsOpen())
		{
			float dt = time.Elapsed();
			time.Start();

			Update(dt);
			Render();
		}

		Shutdown();
		return EXIT_SUCCESS;
	}

	bool Application::Initialize()
	{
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

	void Application::Update(float dt)
	{
		Window::PollEvents();
		Graphics::NewFrame();
		Script::Update(dt);
	}

	void Application::Render()
	{
		Script::Render();
		//Profiler::DrawUI();
		Graphics::Render();
		Window::Display();
	}
}