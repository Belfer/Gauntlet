#include "gauntlet/runtime/runtime.hpp"

#include <SDL.h>

#include <gauntlet/engine/core/benchmark.hpp>
#include <gauntlet/engine/core/memory.hpp>
#include <gauntlet/engine/core/log.hpp>
#include <gauntlet/engine/core/time.hpp>
#include <gauntlet/engine/core/data.hpp>
#include <gauntlet/engine/core/profiler.hpp>
#include <gauntlet/engine/core/file.hpp>
#include <gauntlet/engine/core/input.hpp>
#include <gauntlet/engine/core/input_map.hpp>
#include <gauntlet/engine/core/module.hpp>
#include <gauntlet/engine/core/ecs.hpp>
#include <gauntlet/engine/core/resource.hpp>
#include <gauntlet/engine/core/asset_registry.hpp>
#include <gauntlet/engine/core/application.hpp>
#include <gauntlet/engine/modules/window.hpp>
#include <gauntlet/engine/modules/graphics.hpp>
#include <gauntlet/engine/modules/physics.hpp>
#include <gauntlet/engine/modules/navigation.hpp>
#include <gauntlet/engine/modules/audio.hpp>
#include <gauntlet/engine/modules/script.hpp>
#include <gauntlet/engine/modules/network.hpp>
#include <gauntlet/engine/modules/imgui.hpp>

#include <gauntlet/framework/systems/renderer.hpp>
#include <gauntlet/framework/systems/dynamics.hpp>
#include <gauntlet/framework/systems/acoustics.hpp>
#include <gauntlet/framework/gameobject.hpp>
#include <gauntlet/framework/resources/resource_types.hpp>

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
	Network::Leave();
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
	Network::Configure(argc, argv);

	if (!Initialize())
		return EXIT_FAILURE;

	Screen::SetCursorMode(CursorMode::NORMAL); // until the game asks for another (Screen.cursor)

	const String& mainScene = Data::GetString("Main Scene", "[assets]/main.scene", DataTarget::GAME);
	Scene::Load(mainScene);

	while (IsRunning())
	{
		// Closes the last frame's profile before any of this frame's scopes open.
		Profiler::NewFrame();
		Benchmark::OnFrame();

		// A full Wren collection marks and sweeps every live object (about 16,000 in a level: about
		// 1 ms here, 3 to 5 ms on a Chromebook) and costs about the same however much garbage there
		// is. Collecting every 16th frame keeps memory bounded (about half a megabyte of garbage
		// between collections) at a quarter of the cost of every 4th, with spikes no bigger.
		if (++s_frames % 16 == 0)
			Script::CollectGarbage();
		Time::Update();
		Window::PollEvents();
		Input::Poll();
		Network::Poll();

		SystemManager::Update();
		Scene::GetCurrent().Update();
		Script::Update();
		Network::Flush();
		Scene::ApplyPendingLoad();
		if (Screen::ConsumeQuitRequest())
			s_running = false;
		
		Graphics::NewFrame();
		ImGuiImpl::NewFrame();

		SystemManager::Render();
		Script::Render();
		Network::DrawOverlay();

		ImGuiImpl::EndFrame();
		Graphics::EndFrame();

		Window::Display();

		// Unload what nothing refers to any more.
		ResourceCache::Collect();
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
	// A packaged game whose packs didn't open (another game's player, or a damaged download) has
	// nothing to play: say so instead of showing an empty window.
	if (File::IsPackaged() && !File::HasMounts() && !File::Exists(File::GetExecutableDir() + "/assets"))
	{
		const char* message = "The game's data can't be opened: it's damaged, or it belongs to another build of the game. Download the game again.";
		GAUNTLET_LOGE("{}", message);
		SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Can't start", message, nullptr);
		return false;
	}
	Data::Initialize();
	Data::Declare<String>("Main Scene", "[assets]/main.scene", DataTarget::GAME, "The scene the game starts in.");
	Log::OpenFile(File::GetPath("[save]/log.txt"));
	RegisterResourceTypes();
	AssetRegistry::Initialize();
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
	InputMap::LoadProject();
	Network::Initialize();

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
	// The navigation mesh is saved in the scene, and rebuilt on load only if the level changed.
	Scene::RegisterPayload("navmesh", { Navigation::SaveCache, Navigation::LoadCache });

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
	Network::Shutdown();

	SystemManager::Shutdown();

	Module::Shutdown();

	Script::Shutdown();
	// The scene's objects and their components (meshes, materials, colliders) go now, like on a
	// script reload, so they release their resources while everything is alive, instead of in
	// static destructors after main.
	GameObject::Shutdown();
	EntityManager::Shutdown();
	ImGuiImpl::Shutdown();
	// Meshes, textures and sounds free their GPU and audio objects, so this goes while the GL
	// context and the audio device still exist (Mesa crashes on GL calls without a context).
	ResourceManager::Shutdown();
	AssetRegistry::Shutdown();
	Graphics::Shutdown();
	Navigation::Shutdown();
	Physics::Shutdown();
	Audio::Shutdown();
	Input::Shutdown(Window::GetDevicePtr());
	Window::Destroy();
	Data::Shutdown();

#ifdef MEMORY_CUSTOM_CONTAINERS
	Memory::Shutdown();
#endif
}