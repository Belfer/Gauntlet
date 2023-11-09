#include "Engine/Application.hpp"

#include "Engine/Memory.hpp"
#include "Engine/Log.hpp"
#include "Engine/Time.hpp"
#include "Engine/Data.hpp"
#include "Engine/Profiler.hpp"
#include "Engine/File.hpp"
#include "Engine/Script.hpp"
#include "Engine/Window.hpp"
#include "Engine/Input.hpp"
#include "Engine/Graphics.hpp"
#include "Engine/Physics.hpp"
#include "Engine/Module.hpp"
#include "Engine/Ecs.hpp"

using namespace Engine;

static bool s_running = true;

Application::SetupCallback Application::SetupImpl;
Application::ConfigureCallback Application::ConfigureImpl;
Application::InitializeCallback Application::InitializeImpl;
Application::UpdateCallback Application::UpdateImpl;
Application::RenderCallback Application::RenderImpl;

bool Application::Initialize()
{
	Memory::Initialize();

	Time::Initialize();
	File::Initialize();
	Data::Initialize();

	SetupImpl();

	Script::CreateVm();
	Script::BindApi();
	Module::BindApi();

	ConfigureImpl();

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

	Physics::Initialize();

	Module::Initialize();
	Script::Initialize();

	InitializeImpl();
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

	ConfigureImpl();

	Script::Configure();

	InitializeImpl();

	Script::Initialize();
}

void Application::Shutdown()
{
	SystemManager::Shutdown();

	Module::Shutdown();

	Script::Shutdown();
	Graphics::Shutdown();
	Physics::Shutdown();
	Input::Shutdown(Window::GetDevicePtr());
	Window::Destroy();
	Data::Shutdown();

	Memory::Shutdown();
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
	UpdateImpl();

	Script::Update();
	SystemManager::Update();
}

void Application::Render()
{
	Graphics::Render();
	SystemManager::Render();

	RenderImpl();

	Script::Render();
	Graphics::NewFrame();
}

void Application::Display()
{
	Graphics::EndFrame();
	Window::Display();
}