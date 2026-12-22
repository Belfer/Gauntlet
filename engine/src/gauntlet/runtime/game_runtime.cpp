#include "gauntlet/runtime/runtime.hpp"

#include <gauntlet/engine/core/benchmark.hpp>
#include <gauntlet/engine/core/memory.hpp>
#include <gauntlet/engine/core/log.hpp>
#include <gauntlet/engine/core/time.hpp>
#include <gauntlet/engine/core/data.hpp>
#include <gauntlet/engine/core/profiler.hpp>
#include <gauntlet/engine/core/file.hpp>
#include <gauntlet/engine/core/input.hpp>
#include <gauntlet/engine/core/module.hpp>
#include <gauntlet/engine/core/ecs.hpp>
#include <gauntlet/engine/core/resource.hpp>
#include <gauntlet/engine/core/application.hpp>
#include <gauntlet/engine/modules/window.hpp>
#include <gauntlet/engine/modules/graphics.hpp>
#include <gauntlet/engine/modules/physics.hpp>
#include <gauntlet/engine/modules/audio.hpp>
#include <gauntlet/engine/modules/script.hpp>
#include <gauntlet/engine/modules/imgui.hpp>

#include <gauntlet/framework/systems/renderer.hpp>
#include <gauntlet/framework/systems/dynamics.hpp>
#include <gauntlet/framework/systems/acoustics.hpp>
#include <gauntlet/framework/gameobject.hpp>

static bool s_running = true;
static u64 s_frames = 0;
static String s_project;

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

	Application::Reload();
}

int Runtime::Launch(int argc, char** argv)
{
	Log::InstallCrashHandler();
	// A packaged game reads the data next to it. Otherwise: Gauntlet <path/Name.project>,
	// or the demo when started without one.
	s_project = FindProjectArgument(argc, argv);
	if (s_project.empty())
		s_project = File::GetDefaultProject();
	Benchmark::Configure(argc, argv);

	if (!Initialize())
		return EXIT_FAILURE;

	Window::SetCursorMode(CursorMode::HIDDEN); // top-down: the game draws its own aim reticle

	const String& mainScene = Data::GetString("Main Scene", "[assets]/main.scene", DataTarget::GAME);
	Scene::Load(mainScene);

	while (IsRunning())
	{
		// Closes the last frame's profile before any of this frame's scopes open.
		Profiler::NewFrame();
		Benchmark::OnFrame();

		// A full Wren collection marks every live object (about 0.75 ms here) and then sweeps the
		// garbage (about 0.2 ms per frame's worth). Every frame paid the marking each time; every
		// 4th frame keeps the spike small (no judder on slow machines) at under half the cost.
		if (++s_frames % 4 == 0)
			Script::CollectGarbage();
		Time::Update();
		Window::PollEvents();
		Input::Poll();

		SystemManager::Update();
		Scene::GetCurrent().Update();
		Script::Update();
		Scene::ApplyPendingLoad();
		if (Screen::ConsumeQuitRequest())
			s_running = false;
		
		Graphics::NewFrame();
		ImGuiImpl::NewFrame();

		SystemManager::Render();
		Script::Render();

		ImGuiImpl::EndFrame();
		Graphics::EndFrame();

		Window::Display();
	}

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
	if (!File::IsPackaged() && !File::SetProject(s_project))
		return false;
	Data::Initialize();
	Data::Declare<String>("Main Scene", "[assets]/main.scene", DataTarget::GAME, "The scene the game starts in.");
	Log::OpenFile(File::GetPath("[save]/log.txt"));
	ResourceManager::Initialize();

	Script::CreateVm();
	Script::BindApi();
	Module::BindApi();

	Script::Configure();

	if (!Window::Create())
	{
		GAUNTLET_LOGE("Failed to create window!");
		return false;
	}

	Input::Initialize(Window::GetDevicePtr());

	if (!Graphics::Initialize(Window::GetDevicePtr()))
	{
		GAUNTLET_LOGE("Failed to initialize graphics!");
		return false;
	}

	if (!ImGuiImpl::Initialize(Window::GetDevicePtr()))
	{
		GAUNTLET_LOGE("Failed to initialize ImGui!");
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
	// Meshes, textures and sounds free their GPU and audio objects, so this goes while the GL
	// context and the audio device still exist (Mesa crashes on GL calls without a context).
	ResourceManager::Shutdown();
	Graphics::Shutdown();
	Physics::Shutdown();
	Audio::Shutdown();
	Input::Shutdown(Window::GetDevicePtr());
	Window::Destroy();
	Data::Shutdown();

#ifdef MEMORY_CUSTOM_CONTAINERS
	Memory::Shutdown();
#endif
}