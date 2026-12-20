#include "bx/runtime/runtime.hpp"
#include "bx/editor/core/packager.hpp"

#include <chrono>
#include <thread>

#include <bx/engine/core/memory.hpp>
#include <bx/engine/core/log.hpp>
#include <bx/engine/core/time.hpp>
#include <bx/engine/core/data.hpp>
#include <bx/engine/core/profiler.hpp>
#include <bx/engine/core/file.hpp>
#include <bx/engine/core/input.hpp>
#include <bx/engine/core/module.hpp>
#include <bx/engine/core/ecs.hpp>
#include <bx/engine/core/resource.hpp>
#include <bx/engine/core/application.hpp>
#include <bx/engine/modules/window.hpp>
#include <bx/engine/modules/graphics.hpp>
#include <bx/engine/modules/physics.hpp>
#include <bx/engine/modules/audio.hpp>
#include <bx/engine/modules/script.hpp>
#include <bx/engine/modules/script_debug.hpp>
#include <bx/engine/modules/imgui.hpp>

#include <bx/framework/systems/renderer.hpp>
#include <bx/framework/systems/dynamics.hpp>
#include <bx/framework/systems/acoustics.hpp>
#include <bx/framework/gameobject.hpp>

#include "bx/editor/core/assets.hpp"
#include "bx/editor/core/toolbar.hpp"
#include "bx/editor/views/profiler_view.hpp"
#include "bx/editor/views/data_view.hpp"
#include "bx/editor/views/scene_view.hpp"
#include "bx/editor/views/inspector_view.hpp"
#include "bx/editor/views/assets_view.hpp"
#include "bx/editor/views/settings_view.hpp"

static bool s_running = true;

int main(int argc, char** argv)
{
	return Runtime::Launch(argc, argv);
}

bool Runtime::IsRunning()
{
	return s_running && Window::IsOpen();
}

void Runtime::Close()
{
	s_running = false;
}

void Runtime::Reload()
{
	Script::DestroyVm();
	GameObject::Shutdown();
	EntityManager::Shutdown();
	SystemManager::Shutdown();

	Script::CreateVm();
	Script::BindApi();
	Module::BindApi();

	Script::Configure();
	Script::Initialize();

	SystemManager::AddSystem<Dynamics>();
	SystemManager::AddSystem<Acoustics>();
	SystemManager::AddSystem<Renderer>();
	SystemManager::Initialize();

	GameObject::Initialize();

	Toolbar::Reset();

	Application::Reload();
}

int Runtime::Launch(int argc, char** argv)
{
	if (!Initialize())
		return EXIT_FAILURE;

	// GauntletEditor --package <folder> [--no-zip]: package the game and exit.
	for (int i = 1; i + 1 < argc; i++)
	{
		if (String(argv[i]) != "--package")
			continue;

		PackageOptions options;
		options.outputDir = argv[i + 1];
		for (int j = 1; j < argc; j++)
			if (String(argv[j]) == "--no-zip")
				options.zip = false;

		Packager::Start(options);
		while (Packager::GetState() == PackageState::RUNNING)
			std::this_thread::sleep_for(std::chrono::milliseconds(50));
		Packager::Update();

		const bool ok = Packager::GetState() == PackageState::DONE;
		Shutdown();
		return ok ? EXIT_SUCCESS : EXIT_FAILURE;
	}

	// GauntletEditor --resave <scene> [<scene> ...]: load and save scenes, then exit. Saving
	// refreshes the data the engine writes for tools, such as each object's world bounds.
	for (int i = 1; i < argc; i++)
	{
		if (String(argv[i]) != "--resave")
			continue;

		Reload();
		bool ok = true;
		for (int j = i + 1; j < argc && String(argv[j]).rfind("--", 0) != 0; j++)
		{
			try
			{
				Scene::RequestLoad(argv[j]); // clears the previous scene's objects first
				Scene::ApplyPendingLoad();
				Scene::Save(argv[j]);
				BX_LOGI("Resaved {}", argv[j]);
			}
			catch (std::exception& e)
			{
				BX_LOGE("Failed to resave {}: {}", argv[j], e.what());
				ok = false;
			}
		}
		Shutdown();
		return ok ? EXIT_SUCCESS : EXIT_FAILURE;
	}

	AssetManager::Initialize();
	Toolbar::Initialize();

	AssetsView::Initialize();
	SceneView::Initialize();

	String scenePath = Data::GetString("Current Scene", "", DataTarget::EDITOR);
	if (scenePath.empty())
	{
		scenePath = Data::GetString("Main Scene", "[assets]/main.scene", DataTarget::GAME);
		Data::SetString("Current Scene", scenePath, DataTarget::EDITOR);
	}

	Reload();
	Scene::Load(scenePath);

	while (IsRunning())
	{
		PROFILE_SECTION("Application");

		Profiler::Update();
		Script::CollectGarbage();
		Time::Update();
		Window::PollEvents();
		Input::Poll();

		// Resume the script a debugger step or continue asked for
		ScriptDebug::Tick();

		if (Toolbar::IsPlaying() && (Toolbar::ConsumeNextFrame() || !Toolbar::IsPaused()))
		{
			SystemManager::Update();
			Scene::GetCurrent().Update();
			Script::Update();
			Scene::ApplyPendingLoad();
		}

		Graphics::NewFrame();
		ImGuiImpl::NewFrame();

		if (Toolbar::IsPlaying() && !Toolbar::IsPaused())
		{
			SystemManager::Render();
			Script::Render();
		}
		
		Toolbar::Present();
		
		ImGuiImpl::EndFrame();
		Graphics::EndFrame();

		Window::Display();

		AssetManager::Refresh();
	}

	SceneView::Shutdown();
	//AssetsView::Shutdown();

	Toolbar::Shutdown();
	AssetManager::Shutdown();

	Shutdown();
	return EXIT_SUCCESS;
}

bool Runtime::Initialize()
{
#ifdef MEMORY_CUSTOM_CONTAINERS
	Memory::Initialize();
#endif

	Time::Initialize();
	File::Initialize();
	Data::Initialize();
	ResourceManager::Initialize();

	Script::CreateVm();
	Script::BindApi();
	Module::BindApi();

	Script::Configure();

	if (!Window::Create())
	{
		BX_LOGE("Failed to create window!");
		return false;
	}

	Input::Initialize(Window::GetDevicePtr());

	if (!Graphics::Initialize(Window::GetDevicePtr()))
	{
		BX_LOGE("Failed to initialize graphics!");
		return false;
	}

	if (!ImGuiImpl::Initialize(Window::GetDevicePtr()))
	{
		BX_LOGE("Failed to initialize ImGui!");
		return false;
	}

	Physics::Initialize();
	Audio::Initialize();

	Module::Initialize();
	Script::Initialize();

	SystemManager::AddSystem<Dynamics>();
	SystemManager::AddSystem<Acoustics>();
	SystemManager::AddSystem<Renderer>();
	SystemManager::Initialize();

	GameObject::Initialize();

	return Application::Initialize();
}

void Runtime::Shutdown()
{
	Application::Shutdown();

	SystemManager::Shutdown();

	Module::Shutdown();

	Script::Shutdown();
	ImGuiImpl::Shutdown();
	Graphics::Shutdown();
	Physics::Shutdown();
	Audio::Shutdown();
	Input::Shutdown(Window::GetDevicePtr());
	Window::Destroy();
	Data::Shutdown();
	ResourceManager::Shutdown();

#ifdef MEMORY_CUSTOM_CONTAINERS
	Memory::Shutdown();
#endif
}