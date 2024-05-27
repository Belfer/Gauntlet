#include "Engine/Application.hpp"

#include "Engine/Core/Memory.hpp"
#include "Engine/Core/Log.hpp"
#include "Engine/Core/Time.hpp"
#include "Engine/Core/Data.hpp"
#include "Engine/Core/Profiler.hpp"
#include "Engine/Core/File.hpp"
#include "Engine/Core/Input.hpp"
#include "Engine/Core/Module.hpp"
#include "Engine/Core/Ecs.hpp"

#include "Engine/Modules/Window.hpp"
#include "Engine/Modules/Graphics.hpp"
#include "Engine/Modules/Physics.hpp"
#include "Engine/Modules/Script.hpp"
#include "Engine/Modules/GameObject.hpp"
#include "Engine/Modules/ImGui.hpp"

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

	if (!ImGuiImpl::Initialize(Window::GetDevicePtr()))
	{
		Log::Error("Failed to initialize ImGui!");
		return false;
	}

	Physics::Initialize();

	Module::Initialize();
	Script::Initialize();

	Initialize_();
	SystemManager::Initialize();

	Scene::Load("[assets]/main.scene");

	return true;
}

void Application::Reload()
{
	EntityManager::DestroyAll();
	SystemManager::Clear();

	Graphics::Reload();
	Module::Reload();

	GameObject::Shutdown();
	GameObject::Initialize();

	Resource::Clear();

	Script::DestroyVm();
	Script::CreateVm();
	Script::BindApi();
	Module::BindApi();

	Configure_();

	Script::Configure();

	Initialize_();

	Script::Initialize();

	Scene::Load("[assets]/main.scene");
}

void Application::Shutdown()
{
	SystemManager::Shutdown();

	Module::Shutdown();

	Script::Shutdown();
	ImGuiImpl::Shutdown();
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

	Scene::Update();
	Script::Update();
	SystemManager::Update();
}

void Application::Render()
{
	Graphics::NewFrame();
	SystemManager::Render();

	Render_();

	Script::Render();
	ImGuiImpl::NewFrame();
}

void Application::Display()
{
	ImGuiImpl::EndFrame();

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