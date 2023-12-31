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

	Setup_();

	Script::CreateVm();
	Script::BindApi();
	Module::BindApi();

	Configure_();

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

	Initialize_();
	SystemManager::Initialize();

	return true;
}

void Application::Reload()
{
	EntityManager::DestroyAll();
	SystemManager::Clear();

	Graphics::Reload();
	Module::Reload();

	Resource::Clear();

	Script::DestroyVm();
	Script::CreateVm();
	Script::BindApi();
	Module::BindApi();

	Configure_();

	Script::Configure();

	Initialize_();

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
	PROFILE_FUNCTION();

	Script::CollectGarbage();
	Time::Update();
	Window::PollEvents();
	Input::Poll();
}

void Application::Update()
{
	Update_();

	Script::Update();
	SystemManager::Update();
}

void Application::Render()
{
	Graphics::Render();
	SystemManager::Render();

	Render_();

	Script::Render();
	Graphics::NewFrame();
}

void Application::Display()
{
	Graphics::EndFrame();
	Window::Display();
}

void Application::Setup_()
{
	//PROFILE_FUNCTION();
	SetupImpl();
}

void Application::Configure_()
{
	//PROFILE_FUNCTION();
	ConfigureImpl();
}

void Application::Initialize_()
{
	//PROFILE_FUNCTION();
	InitializeImpl();
}

void Application::Update_()
{
	PROFILE_FUNCTION();
	UpdateImpl();
}

void Application::Render_()
{
	PROFILE_FUNCTION();
	RenderImpl();
}