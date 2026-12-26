#include "gauntlet/runtime/runtime.hpp"
#include "gauntlet/editor/core/packager.hpp"
#include "gauntlet/editor/core/hardened_key.hpp"
#include "gauntlet/editor/core/shader_cook.hpp"
#include "gauntlet/editor/core/projects.hpp"
#include "gauntlet/editor/views/launcher_view.hpp"

#include <chrono>
#include <cstdio>
#include <thread>

#include <gauntlet/engine/core/memory.hpp>
#include <gauntlet/engine/core/log.hpp>
#include <gauntlet/engine/core/time.hpp>
#include <gauntlet/engine/core/data.hpp>
#include <gauntlet/engine/core/profiler.hpp>
#include <gauntlet/engine/core/file.hpp>
#include <gauntlet/engine/core/pack.hpp>
#include <gauntlet/engine/core/secrets.hpp>
#include <filesystem>
#include <fstream>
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
#include <gauntlet/engine/modules/script_debug.hpp>
#include <gauntlet/engine/modules/imgui.hpp>

#include <gauntlet/framework/systems/renderer.hpp>
#include <gauntlet/framework/systems/dynamics.hpp>
#include <gauntlet/framework/systems/acoustics.hpp>
#include <gauntlet/framework/gameobject.hpp>
#include <gauntlet/framework/resources/resource_types.hpp>
#include <gauntlet/framework/resources/shader.hpp>

#include "gauntlet/editor/core/assets.hpp"
#include "gauntlet/editor/core/selection.hpp"
#include "gauntlet/editor/core/toolbar.hpp"
#include "gauntlet/editor/views/profiler_view.hpp"
#include "gauntlet/editor/views/data_view.hpp"
#include "gauntlet/editor/core/asset_selftest.hpp"
#include "gauntlet/editor/views/script_view.hpp"
#include "gauntlet/editor/core/asset_migration.hpp"
#include "gauntlet/editor/core/asset_importer.hpp"
#include "gauntlet/editor/views/asset_inspector.hpp"
#include "gauntlet/editor/views/scene_view.hpp"
#include "gauntlet/editor/views/inspector_view.hpp"
#include "gauntlet/editor/views/assets_view.hpp"
#include "gauntlet/editor/views/settings_view.hpp"
#include "gauntlet/editor/views/resources_view.hpp"
#include "gauntlet/editor/views/asset_editor_view.hpp"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#include <stb_image_write.h>

static bool s_running = true;
static String s_project;

// The start screen: just a window and ImGui, no project loaded. Returns the project to
// open, or "" when the window was closed.
String Runtime::RunLauncher()
{
	Time::Initialize();
	File::Initialize();
	File::SetSaveFolder("");
	Log::OpenFile(File::GetPath("[save]/log.txt"));
	Projects::Load();

	// A fresh checkout or install lists the demo.
	const String demo = File::GetDefaultProject();
	if (Projects::GetRecent().empty() && !demo.empty())
	{
		Projects::AddRecent(demo);
		Projects::Save();
	}

	if (!Window::Create())
		return "";
	Input::Initialize(Window::GetDevicePtr());
	if (!Graphics::Initialize(Window::GetDevicePtr()) || !ImGuiImpl::Initialize(Window::GetDevicePtr()))
		return "";
	Toolbar::InitializeStyle(Projects::GetLightTheme());

	String project;
	while (project.empty() && Window::IsOpen())
	{
		Time::Update();
		Window::PollEvents();
		Input::Poll();

		Graphics::NewFrame();
		ImGuiImpl::NewFrame();
		project = LauncherView::Present();
		ImGuiImpl::EndFrame();
		Graphics::EndFrame();
		Window::Display();
	}

	ImGuiImpl::Shutdown();
	Graphics::Shutdown();
	Input::Shutdown(Window::GetDevicePtr());
	Window::Destroy();
	return project;
}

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

	Toolbar::Reset();

	Application::Reload();
}

// The key for the pack tools: --key <64 hex digits>, else GAUNTLET_SECRET_PACK_KEY, else the
// store of a project named on the command line.
static Pack::Key ToolKey(int argc, char** argv)
{
	for (int i = 1; i + 1 < argc; i++)
		if (String(argv[i]) == "--key")
			return Pack::Key::FromHex(argv[i + 1]);
	for (int i = 1; i < argc; i++)
	{
		const String arg = argv[i];
		if (arg.size() > 8 && arg.compare(arg.size() - 8, 8, ".project") == 0)
			Secrets::SetProject(arg);
	}
	String hex;
	return Secrets::Get(Secrets::PACK_KEY, hex) ? Pack::Key::FromHex(hex) : Pack::Key();
}

static bool OpenToolPack(const String& path, int argc, char** argv, PackMount& pack)
{
	String error;
	if (pack.Open(path, ToolKey(argc, argv), &error))
		return true;
	std::fprintf(stderr, "%s\n", error.c_str());
	if (error.find("key") != String::npos)
		std::fprintf(stderr, "Give the key with --key <hex>, GAUNTLET_SECRET_PACK_KEY, or the project's .project file (its stored key).\n");
	return false;
}

// GauntletEditor --pak-list <file.gpak> [--verify] [key]: what a pack holds (and whether every blob
// still matches its hash), without opening a project or a window.
static int ListPack(int argc, char** argv)
{
	String path;
	bool verify = false;
	for (int i = 1; i < argc; i++)
	{
		if (String(argv[i]) == "--pak-list" && i + 1 < argc)
			path = argv[i + 1];
		if (String(argv[i]) == "--verify")
			verify = true;
	}
	PackMount pack;
	if (!OpenToolPack(path, argc, argv, pack))
		return EXIT_FAILURE;
	u64 raw = 0, stored = 0;
	SizeType bad = 0;
	for (const auto& e : pack.GetEntries())
	{
		const bool ok = !verify || pack.Verify(e);
		bad += ok ? 0 : 1;
		const bool hidden = (e.flags & Pack::ENTRY_HIDDEN) != 0;
		std::printf("%-5s %12llu %12llu  %s%s%s\n", e.codec == Pack::Codec::ZSTD ? "zstd" : "raw",
			(unsigned long long)e.rawSize, (unsigned long long)e.storedSize, e.path.c_str(), hidden ? "  (hidden)" : "", ok ? "" : "  BAD");
		raw += e.rawSize;
		stored += e.storedSize;
	}
	std::printf("%zu files, %.1f MB in %.1f MB (%.0f%%)%s%s\n", pack.GetEntries().size(), raw / 1048576.0, stored / 1048576.0,
		raw ? 100.0 * stored / raw : 0.0, pack.IsEncrypted() ? ", encrypted" : "",
		verify ? (bad ? (", " + std::to_string(bad) + " damaged").c_str() : ", all verified") : "");
	return bad ? EXIT_FAILURE : EXIT_SUCCESS;
}

// GauntletEditor --pak-extract <file.gpak> <folder> [key]: writes a pack's files into a folder, for
// debugging a shipped build. Hidden entries (the secrets) aren't written.
static int ExtractPack(int argc, char** argv)
{
	String path, folder;
	for (int i = 1; i + 2 < argc; i++)
	{
		if (String(argv[i]) == "--pak-extract")
		{
			path = argv[i + 1];
			folder = argv[i + 2];
		}
	}
	if (path.empty() || folder.empty())
	{
		std::fprintf(stderr, "Usage: GauntletEditor --pak-extract <file.gpak> <folder> [--key <hex> | <project.project>]\n");
		return EXIT_FAILURE;
	}
	PackMount pack;
	if (!OpenToolPack(path, argc, argv, pack))
		return EXIT_FAILURE;
	namespace fs = std::filesystem;
	SizeType written = 0, failed = 0, hidden = 0;
	for (const auto& e : pack.GetEntries())
	{
		if (e.flags & Pack::ENTRY_HIDDEN)
		{
			hidden++;
			continue;
		}
		const fs::path relative = fs::u8path(e.path).lexically_normal();
		if (relative.is_absolute() || (!relative.empty() && *relative.begin() == ".."))
		{
			std::fprintf(stderr, "skipped %s: outside the folder\n", e.path.c_str());
			failed++;
			continue;
		}
		List<char> data;
		const fs::path target = fs::u8path(folder) / relative;
		std::error_code ec;
		fs::create_directories(target.parent_path(), ec);
		std::ofstream out(target, std::ios::binary | std::ios::trunc);
		if (!pack.ReadEntry(e, data) || !out || (!data.empty() && !out.write(data.data(), static_cast<std::streamsize>(data.size()))))
		{
			std::fprintf(stderr, "failed %s\n", e.path.c_str());
			failed++;
			continue;
		}
		written++;
	}
	std::printf("%zu files written to %s%s%s\n", written, folder.c_str(),
		hidden ? (", " + std::to_string(hidden) + " hidden entries (secrets) left out").c_str() : "",
		failed ? (", " + std::to_string(failed) + " failed").c_str() : "");
	return failed ? EXIT_FAILURE : EXIT_SUCCESS;
}

int Runtime::Launch(int argc, char** argv)
{
	Log::InstallCrashHandler();
	for (int i = 1; i < argc; i++)
	{
		if (String(argv[i]) == "--pak-list")
			return ListPack(argc, argv);
		if (String(argv[i]) == "--pak-extract")
			return ExtractPack(argc, argv);
	}
	// GauntletEditor <path/Name.project> opens a project; with none, the start screen picks one
	// and the editor starts again on it.
	s_project = FindProjectArgument(argc, argv);
	if (s_project.empty())
	{
		const String project = RunLauncher();
		if (project.empty())
			return EXIT_SUCCESS;
		return Projects::Launch(project) ? EXIT_SUCCESS : EXIT_FAILURE;
	}

	// GauntletEditor <project> --harden <file.cpp>: write the project's key code for a hardened
	// player (CMake -DGAUNTLET_HARDENED_KEY=<file.cpp> builds GauntletHardened with it) and exit.
	// Makes the pack key, kept for this user, if the project has none.
	for (int i = 1; i + 1 < argc; i++)
	{
		if (String(argv[i]) != "--harden")
			continue;
		Time::Initialize();
		File::Initialize();
		if (!File::SetProject(s_project))
			return EXIT_FAILURE;
		Data::Initialize();
		String error;
		if (!HardenedKey::Write(argv[i + 1], error))
		{
			std::fprintf(stderr, "Could not write the key code: %s\n", error.c_str());
			return EXIT_FAILURE;
		}
		std::printf("Wrote %s. It holds the pack key: keep it out of version control.\n", argv[i + 1]);
		return EXIT_SUCCESS;
	}

	// GauntletEditor <project> --cook-shader <shader> [--target gles] [--out <file>]: cook a
	// Slang shader (an [assets]/... path or a file name) and write the cooked shader (to stdout
	// without --out), keeping it in the project's shader cook cache too, where a game run from the
	// project finds it. Like --package, it needs no window or GPU.
	for (int i = 1; i + 1 < argc; i++)
	{
		if (String(argv[i]) != "--cook-shader")
			continue;
		String target = "gles", out;
		for (int j = 1; j + 1 < argc; j++)
		{
			if (String(argv[j]) == "--target")
				target = argv[j + 1];
			if (String(argv[j]) == "--out")
				out = argv[j + 1];
		}
		Time::Initialize();
		File::Initialize();
		if (!File::SetProject(s_project))
			return EXIT_FAILURE;
		Data::Initialize();
		RegisterResourceTypes();
		AssetRegistry::Initialize();
		String path = argv[i + 1];
		if (const AssetRecord* rec = path.find_first_of("/\\") == String::npos ? AssetRegistry::FindByName(path) : nullptr)
			path = rec->path;
		const String text = File::ReadTextFile(path);
		String cooked, error;
		bool ok = !text.empty() && Shader::IsSlang(text);
		if (!ok)
			error = path + " is no Slang shader";
		else
			ok = ShaderCook::Cook(Shader::PrepareSlang(text, path), target, Shader::GetCookCacheDir(), cooked, error);
		AssetRegistry::Shutdown();
		if (!ok)
		{
			std::fprintf(stderr, "Could not cook %s: %s\n", path.c_str(), error.c_str());
			return EXIT_FAILURE;
		}
		if (out.empty())
			std::fwrite(cooked.data(), 1, cooked.size(), stdout);
		else
		{
			std::ofstream file(out, std::ios::binary | std::ios::trunc);
			file.write(cooked.data(), static_cast<std::streamsize>(cooked.size()));
		}
		return EXIT_SUCCESS;
	}

	// GauntletEditor <project> --package <folder> [--no-zip] [--loose] [--hardened] [--patch <package>]:
	// package the game and exit. --loose copies the assets as files instead of packing them;
	// --hardened ships the hardened player; --patch keeps an earlier package's packs and adds a
	// paks/patch_NNN.gpak with only what changed. A report goes to <folder>/<Title>.report.json. Needs no window or GPU (only the project, its settings and the asset
	// registry), so it runs on a build server.
	for (int i = 1; i + 1 < argc; i++)
	{
		if (String(argv[i]) != "--package")
			continue;

		PackageOptions options;
		options.outputDir = argv[i + 1];
		for (int j = 1; j < argc; j++)
		{
			if (String(argv[j]) == "--no-zip")
				options.zip = false;
			if (String(argv[j]) == "--loose")
				options.pack = false;
			if (String(argv[j]) == "--hardened")
				options.hardened = true;
			if (String(argv[j]) == "--patch" && j + 1 < argc)
				options.patchFrom = argv[j + 1];
		}

		Time::Initialize();
		File::Initialize();
		if (!File::SetProject(s_project))
			return EXIT_FAILURE;
		Data::Initialize();
		RegisterResourceTypes();
		AssetRegistry::Initialize();

		Packager::Start(options);
		while (Packager::GetState() == PackageState::RUNNING)
			std::this_thread::sleep_for(std::chrono::milliseconds(50));
		Packager::Update();
		Packager::Shutdown();
		const bool ok = Packager::GetState() == PackageState::DONE;
		if (!ok)
			std::fprintf(stderr, "Packaging failed: %s\n", Packager::GetStatus().c_str());
		AssetRegistry::Shutdown();
		return ok ? EXIT_SUCCESS : EXIT_FAILURE;
	}

	if (!Initialize())
		return EXIT_FAILURE;

	// GauntletEditor <project> --migrate-assets: convert the project to asset ids and exit.
	for (int i = 1; i < argc; i++)
	{
		if (String(argv[i]) != "--migrate-assets")
			continue;
		AssetMigrationReport report;
		const bool ok = AssetMigration::Run(report);
		Shutdown();
		return ok ? EXIT_SUCCESS : EXIT_FAILURE;
	}

	// GauntletEditor <project> --asset-selftest: check the resource system and exit.
	for (int i = 1; i < argc; i++)
	{
		if (String(argv[i]) != "--asset-selftest")
			continue;
		const bool ok = RunAssetSelfTest();
		Shutdown();
		return ok ? EXIT_SUCCESS : EXIT_FAILURE;
	}

	// GauntletEditor <project> --script-editor-selftest: check the script editor's commands and exit.
	for (int i = 1; i < argc; i++)
	{
		if (String(argv[i]) != "--script-editor-selftest")
			continue;
		const bool ok = ScriptView::RunSelfTest();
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
				GAUNTLET_LOGI("Resaved {}", argv[j]);
			}
			catch (std::exception& e)
			{
				GAUNTLET_LOGE("Failed to resave {}: {}", argv[j], e.what());
				ok = false;
			}
		}
		Shutdown();
		return ok ? EXIT_SUCCESS : EXIT_FAILURE;
	}

	// GauntletEditor <project> --import <file> [<file> ...]: import images (.png) and models (.fbx,
	// .glb, .obj) as the asset browser's Import does, then exit. Paths are like [assets]/Textures/a.png.
	for (int i = 1; i < argc; i++)
	{
		if (String(argv[i]) != "--import")
			continue;

		Reload();
		bool ok = true;
		for (int j = i + 1; j < argc && String(argv[j]).rfind("--", 0) != 0; j++)
		{
			const String path = argv[j];
			const String ext = File::GetExt(path);
			bool imported = false;
			if (ext == "png")
				imported = AssetImporter::ImportTexture(path);
			else if (ext == "fbx" || ext == "glb" || ext == "obj")
				imported = AssetImporter::ImportModel(path);
			else
				GAUNTLET_LOGE("Can't import {}: only .png, .fbx, .glb and .obj", path);
			if (imported)
				GAUNTLET_LOGI("Imported {}", path);
			else
				GAUNTLET_LOGE("Failed to import {}", path);
			ok = ok && imported;
		}
		Shutdown();
		return ok ? EXIT_SUCCESS : EXIT_FAILURE;
	}

	Projects::Load();
	Projects::AddRecent(File::GetProjectFile());
	Projects::Save();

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
	if (!File::Exists(scenePath))
		Scene::Save(scenePath); // a new project: start its main scene

	// GauntletEditor <project> --capture <file.png> [--select <asset>] [--inspect <asset>]
	// [--scene <scene>] [--object <name>] [--open <asset>]: draw some frames, save the window to a PNG and exit, for
	// checking editor UI without someone at the screen. --select opens the Resources panel on that
	// asset; --inspect selects it in the asset browser, so the Inspector shows it. --scene opens
	// another scene for this run only, and --object selects the first object of that name.
	String capturePath;
	String inspectPath;
	String objectName;
	String openPath;	// --open <asset>: opens it in the Asset Editor
	for (int i = 1; i + 1 < argc; i++)
	{
		if (String(argv[i]) == "--capture")
			capturePath = argv[i + 1];
		else if (String(argv[i]) == "--select")
			ResourcesView::Select(AssetRegistry::Resolve(argv[i + 1]));
		else if (String(argv[i]) == "--inspect")
			inspectPath = argv[i + 1];
		else if (String(argv[i]) == "--object")
			objectName = argv[i + 1];
		else if (String(argv[i]) == "--open")
			openPath = argv[i + 1];
		else if (String(argv[i]) == "--scene")
		{
			Scene::RequestLoad(argv[i + 1]);
			Scene::ApplyPendingLoad();
		}
	}
	for (GameObjectBase* gameObj : Scene::GetCurrent().GetGameObjects())
	{
		if (objectName.empty() || gameObj->GetName() != objectName)
			continue;
		Selection::SetSelected(Object<Entity>(gameObj->GetEntity()));
		break;
	}
	int captureFrames = 120;

	while (IsRunning())
	{
		// Closes the last frame's profile before any of this frame's scopes open.
		Profiler::NewFrame();

		Script::CollectGarbage();
		Time::Update();
		Window::PollEvents();
		Input::Poll();
		Network::Poll();

		// Resume the script a debugger step or continue asked for
		ScriptDebug::Tick();

		if (Toolbar::IsPlaying() && (Toolbar::ConsumeNextFrame() || !Toolbar::IsPaused()))
		{
			SystemManager::Update();
			Scene::GetCurrent().Update();
			Script::Update();
			Scene::ApplyPendingLoad();
			if (Screen::ConsumeQuitRequest())
				Toolbar::StopPlaying();
		}
		// Every frame, paused too, so connections stay alive.
		Network::Flush();

		Graphics::NewFrame();
		ImGuiImpl::NewFrame();

		if (Toolbar::IsPlaying() && !Toolbar::IsPaused())
		{
			SystemManager::Render();
			Script::Render();
		}
		
		Toolbar::Present();
		Network::DrawOverlay();
		
		ImGuiImpl::EndFrame();
		Graphics::EndFrame();

		if (!openPath.empty() && AssetManager::GetAssetTree().IsValid(std::hash<String>()(openPath)))
		{
			AssetEditorView::Open(openPath);
			openPath.clear();
		}
		if (!inspectPath.empty())
		{
			// The asset tree fills in on a thread; its node ids are the hash of the path.
			const TreeNodeId node = std::hash<String>()(inspectPath);
			if (AssetManager::GetAssetTree().IsValid(node))
			{
				Selection::SetSelected(Object<TreeNodeId>(node));
				inspectPath.clear();
			}
		}
		if (!capturePath.empty() && --captureFrames == 0)
		{
			int width = 0, height = 0;
			List<u8> rgba;
			Graphics::ReadBackBuffer(width, height, rgba);
			for (SizeType p = 3; p < rgba.size(); p += 4)
				rgba[p] = 255;
			if (stbi_write_png(capturePath.c_str(), width, height, 4, rgba.data(), width * 4))
				GAUNTLET_LOGI("Captured the editor to {}", capturePath);
			else
				GAUNTLET_LOGE("Couldn't write {}", capturePath);
			s_running = false;
		}

		Window::Display();

		AssetManager::Refresh();
		AssetRegistry::Update();
		// Unload what nothing refers to any more.
		ResourceCache::Collect();
	}

	SceneView::Shutdown();
	//AssetsView::Shutdown();

	Toolbar::Shutdown();
	// Let go of the inspected asset's resources while the resource system and graphics still
	// exist, not in a static destructor after them (a crash on exit).
	AssetInspector::Clear();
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
	if (!File::SetProject(s_project))
		return false;
	Data::Initialize();
	Data::Declare<String>("Main Scene", "[assets]/main.scene", DataTarget::GAME, "The scene the game starts in.");
	Data::Declare<String>("Current Scene", "", DataTarget::EDITOR, "The scene open in the editor.");
	Log::OpenFile(File::GetPath("[save]/log.txt"));
	RegisterResourceTypes();
	// Slang shaders are cooked when they load, through the project's shader cook cache.
	Shader::SetCooker([](const String& prepared, const String& target, String& cooked, String& error)
	{
		return ShaderCook::Cook(prepared, target, Shader::GetCookCacheDir(), cooked, error);
	});
	// The editor may fix asset files on disk (duplicate ids after a copy).
	AssetRegistry::SetWritable(true);
	AssetRegistry::Initialize();
	// Moving an asset keeps its id, so references by id hold; these hold paths instead.
	AssetRegistry::AddMoveListener([](const String& from, const String& to)
	{
		Scene::OnAssetMoved(from, to);
		ResourceCache::RenameContainer(from, to);
		for (DataTarget target : { DataTarget::GAME, DataTarget::EDITOR })
		{
			bool changed = false;
			for (auto& [name, value] : Data::GetDatabase(target).GetStorage<String>())
			{
				if (value == from)
				{
					value = to;
					changed = true;
					GAUNTLET_LOGI("Setting \"{}\" now points at {}", name, to);
				}
			}
			if (changed && !Data::IsReadOnly(target))
				Data::Save(target);
		}
	});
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