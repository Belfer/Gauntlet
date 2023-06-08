#include "Engine/Application.hpp"

#include "Engine/Log.hpp"
#include "Engine/Time.hpp"
#include "Engine/Data.hpp"
#include "Engine/Profiler.hpp"
#include "Engine/File.hpp"
#include "Engine/Script.hpp"
#include "Engine/Window.hpp"
#include "Engine/Input.hpp"
#include "Engine/Graphics.hpp"
#include "Engine/Module.hpp"
#include "Engine/Ecs.hpp"
#include "Engine/Systems/Renderer.hpp"

using namespace Engine;

static bool s_running = true;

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
	Data::Initialize();

	Script::CreateVm();
	Script::BindApi();
	Module::BindApi();
	Script::Configure();

	if (!Window::Create())
	{
		Log::Error("Failed to create window!");
		return false;
	}

	Input::Initialize(Window::GetDevicePtr());

	if (!Graphics::Initialize(Window::GetDevicePtr()))
	{
		Log::Error("Failed to initialize graphics!");
		return false;
	}

	Module::Initialize();
	Script::Initialize();

	SystemManager::AddSystem<Renderer>();
	SystemManager::Initialize();

	return true;
}

void Application::Reload()
{
	Graphics::Reload();
	Module::Reload();

	Script::DestroyVm();
	Script::CreateVm();
	Script::BindApi();
	Module::BindApi();
	Script::Configure();
	Script::Initialize();
}

void Application::Shutdown()
{
	SystemManager::Shutdown();

	Module::Shutdown();

	Script::Shutdown();
	Graphics::Shutdown();
	Input::Shutdown(Window::GetDevicePtr());
	Window::Destroy();
	Data::Shutdown();
}

bool Application::IsRunning()
{
	return s_running && Window::IsOpen();
}

void Application::Close()
{
	s_running = false;
}

void Application::PollEvents()
{
	Script::CollectGarbage();
	Time::Update();
	Window::PollEvents();
	Input::Poll();
}

void Application::Update()
{
	Script::Update();
	SystemManager::Update();
}

void Application::Render()
{
	Graphics::Render();
	SystemManager::Render();
	Script::Render();
	Graphics::NewFrame();
}

void Application::Display()
{
	Graphics::EndFrame();
	Window::Display();
}