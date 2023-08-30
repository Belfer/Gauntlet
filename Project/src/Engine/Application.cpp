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
#include "Framework/Systems/Renderer.hpp"

#include <vector>

using namespace Engine;

static bool s_running = true;

static std::vector<Game> s_games; // TODO: Make this a single object (multiple now for debbugging)
void Application::SetGame(Game game)
{
	s_games.emplace_back(game);
}

bool Application::Initialize()
{
	Time::Initialize();
	File::Initialize();
	Data::Initialize();

	for (const auto& game : s_games)
		game.setup();

	Script::CreateVm();
	Script::BindApi();
	Module::BindApi();

	for (const auto& game : s_games)
		game.config();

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

	for (const auto& game : s_games)
		game.init();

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

	for (const auto& game : s_games)
		game.config();

	Script::Configure();

	for (const auto& game : s_games)
		game.init();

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
	for (const auto& game : s_games)
		game.update();

	Script::Update();
	SystemManager::Update();
}

void Application::Render()
{
	Graphics::Render();
	SystemManager::Render();

	for (const auto& game : s_games)
		game.render();

	Script::Render();
	Graphics::NewFrame();
}

void Application::Display()
{
	Graphics::EndFrame();
	Window::Display();
}