#include "gauntlet/editor/core/toolbar.hpp"

#include "gauntlet/editor/views/profiler_view.hpp"
#include "gauntlet/editor/views/resources_view.hpp"
#include "gauntlet/editor/views/data_view.hpp"
#include "gauntlet/editor/views/scene_view.hpp"
#include "gauntlet/editor/views/inspector_view.hpp"
#include "gauntlet/editor/views/assets_view.hpp"
#include "gauntlet/editor/views/settings_view.hpp"
#include "gauntlet/editor/views/gameobject_view.hpp"
#include "gauntlet/editor/views/game_view.hpp"
#include "gauntlet/editor/core/command.hpp"
#include "gauntlet/editor/core/selection.hpp"
#include "gauntlet/editor/views/console_view.hpp"
#include "gauntlet/editor/views/script_view.hpp"
#include "gauntlet/editor/views/asset_editor_view.hpp"
#include "gauntlet/editor/views/package_view.hpp"
#include "gauntlet/editor/core/packager.hpp"
#include "gauntlet/editor/core/play_windows.hpp"
#include "gauntlet/editor/core/projects.hpp"
#include "gauntlet/editor/core/asset_migration.hpp"
#include <gauntlet/engine/core/resource.hpp>
#include "gauntlet/editor/views/launcher_view.hpp"
#include <gauntlet/engine/modules/script_debug.hpp>
#include <gauntlet/engine/modules/network.hpp>
#include <gauntlet/engine/modules/audio.hpp>
#include <gauntlet/engine/core/input_map.hpp>

#include <gauntlet/engine/core/time.hpp>
#include <gauntlet/engine/core/version.hpp>
#include <gauntlet/engine/core/data.hpp>
#include <gauntlet/engine/core/file.hpp>
#include <gauntlet/engine/core/math.hpp>
#include <gauntlet/engine/core/application.hpp>
#include <gauntlet/engine/modules/window.hpp>
#include <gauntlet/engine/modules/script.hpp>

#include <gauntlet/framework/gameobject.hpp>

#include <gauntlet/runtime/runtime.hpp>

#define IMGUI_DEFINE_MATH_OPERATORS
#include "gauntlet/engine/modules/imgui.hpp"
#include "gauntlet/editor/core/asset_picker.hpp"

#include <imgui.h>
#include <imgui_internal.h>
#include <implot.h>
#include <IconsFontAwesome5.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <cstdlib>
#include <cstring>

static bool playing = false;
static bool g_migratePrompt = false;
static SizeType g_legacyAssets = 0;
static bool paused = false;
static float ui_scale = 1.0f;

static bool show_types = false;
static bool show_game = true;
static bool show_scene = true;
static bool show_inspector = true;
static bool show_assets = true;
static bool show_console = true;
static bool show_data = false;
static bool show_profiler = false;
static bool show_resources = false;
static bool show_script = false;
static bool show_asset_editor = false;
static bool show_debug = false;
static bool show_package = false;
static bool show_new_project = false;
static String g_switchProject; // open this project once the frame ends
static bool g_quitPrompt = false; // the window was closed with unsaved changes

static float ok_timer = 0.0f;
static float maximized_hint = 0.0f;
static bool theme = false;
static bool next_frame = false;
static bool reset_layout = false;
static u64 saved_state = 0; // the last scene edit the scene file has (CommandHistory::GetSceneState)
static ImFont* g_largeIconFont = nullptr;
static ImFont* g_monoFont = nullptr;
static ImFont* g_boldFont = nullptr;

static const ImVec4 ACCENT = ImVec4(0.950f, 0.620f, 0.220f, 1.00f);
static const ImVec4 ERROR_COLOR = ImVec4(0.95f, 0.30f, 0.28f, 1.00f);
static const ImVec4 OK_COLOR = ImVec4(0.40f, 0.85f, 0.45f, 1.00f);

static void StyleLight();
static void StyleDark();
static void SwitchProject(const String& projectFile);

static void Tooltip(const char* tooltip)
{
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
		ImGui::SetTooltip("%s", tooltip);
}

static const String& CurrentScene()
{
	return Data::GetString("Current Scene", "", DataTarget::EDITOR);
}

static String SceneName(const String& path)
{
	const SizeType slash = path.find_last_of("/\\");
	const String file = slash == String::npos ? path : path.substr(slash + 1);
	const SizeType dot = file.find_last_of('.');
	return dot == String::npos ? file : file.substr(0, dot);
}

static bool IsSceneModified()
{
	return CommandHistory::GetSceneState() != saved_state;
}

static void SaveScene()
{
	Scene::Save(CurrentScene());
	saved_state = CommandHistory::GetSceneState();
}

static void ReloadAll(bool clearHistory)
{
	Runtime::Reload();
	Scene::Load(CurrentScene());
	SceneUndo::Rebase(clearHistory);
	if (clearHistory)
		saved_state = 0;
}

// Enter or leave play mode. Entering saves the scene; leaving reloads it,
// so anything that happened while playing is discarded.
static void TogglePlay()
{
	playing = !playing;

	// Each run starts and ends at normal speed: scripts change Time.scale (hit-stop, pauses,
	// loading screens) and a run stopped in the middle of one would leave it slowed or frozen.
	Time::SetScale(1.0f);

	if (playing)
	{
		SaveScene();
		InputMap::LoadProject(); // a fresh map and no players for each run
		GAUNTLET_LOGI("Play: {}", SceneName(CurrentScene()));
		GameView::OnPlay();
		PlayWindows::Start();
		show_game = true;
	}
	else
	{
		GAUNTLET_LOGI("Stop");
		paused = false;
		GameView::OnStop();
		Audio::StopAll();
		PlayWindows::Stop();
		Network::Leave(); // a game hosted or joined from this run ends with it
		InputMap::LoadProject();
		ReloadAll(false);
	}
}

void Toolbar::OpenScene(const String& path)
{
	if (path == CurrentScene())
		return;
	if (playing)
		TogglePlay();
	if (IsSceneModified())
		SaveScene();

	Data::SetString("Current Scene", path, DataTarget::EDITOR);
	Selection::ClearSelection();
	ReloadAll(true);
}

static void SelectTheme()
{
	// From the default sizes each time, so the DPI scale is applied once.
	ImGui::GetStyle() = ImGuiStyle();
	if (theme) StyleLight();
	else StyleDark();
	ImGuiImpl::ApplyDpiScale();
}

void Toolbar::ReloadScene()
{
	ReloadAll(false);
}

static void OpenScene(const String& path)
{
	Toolbar::OpenScene(path);
}

void Toolbar::Reset()
{
	playing = false;
	paused = false;
	next_frame = false;

	if (!Script::HasError())
		ok_timer = 4.0f;
}

bool Toolbar::IsPlaying()
{
	return playing;
}

bool Toolbar::IsPaused()
{
	return paused || ScriptDebug::IsPaused();
}

void Toolbar::StopPlaying()
{
	if (playing)
		TogglePlay();
}

ImFont* Toolbar::GetMonoFont()
{
	return g_monoFont ? g_monoFont : ImGui::GetFont();
}

ImFont* Toolbar::GetBoldFont()
{
	return g_boldFont ? g_boldFont : ImGui::GetFont();
}

bool Toolbar::ConsumeNextFrame()
{
	if (next_frame)
	{
		next_frame = false;
		return true;
	}
	return false;
}

// Closing the window (or File > Exit) with an unsaved scene or scripts asks first.
static bool HasUnsavedWork()
{
	return (!playing && IsSceneModified()) || ScriptView::HasUnsavedChanges() || AssetEditorView::HasUnsavedChanges();
}

static bool RequestQuit()
{
	if (!HasUnsavedWork())
		return true;
	g_quitPrompt = true;
	return false;
}

void Toolbar::Initialize()
{
	Window::SetCloseGuard(RequestQuit);

	// A project from before asset ids: offer to convert it.
	g_legacyAssets = AssetMigration::CountLegacy();
	g_migratePrompt = g_legacyAssets > 0;

	const auto panel = [](const char* name, bool shown, const char* what)
	{
		Data::Declare<bool>(String("Toolbar Show ") + name, shown, DataTarget::EDITOR, String("Whether the ") + what + " panel is open.");
	};
	Data::Declare<float>("Toolbar UI Scale", 1.0f, DataTarget::EDITOR, "The size of the editor's text and widgets (View > UI scale).");
	PlayWindows::Initialize();
	panel("Types", false, "Types");
	panel("Game", true, "Game");
	panel("Scene", true, "Scene");
	panel("Inspector", true, "Inspector");
	panel("Assets", true, "Assets");
	panel("Console", true, "Console");
	Data::Declare<bool>("Toolbar Show Settings", false, DataTarget::EDITOR, "Whether the Settings panel is open.", { "Toolbar Show Data" });
	panel("Profiler", false, "Profiler");
	panel("Script", false, "Script Editor");
	panel("Debugger", false, "Debugger");
	Data::Declare<bool>("Toolbar Theme", Projects::GetLightTheme(), DataTarget::EDITOR, "Light theme (on) or dark (off).");
	// File > Package game
	Data::Declare<bool>("Binary Imported Animations", false, DataTarget::GAME, "Write the .animation and .skeleton files imported from models in binary (about a quarter of the size) instead of JSON text. Files made or converted by hand keep their own form. Reimport (or Migrate) to apply it to files already imported.");
	Data::Declare<String>("Package Exclude", "*.fbx;*.png", DataTarget::GAME, "Asset files left out of packages, separated by ';' (source files the game doesn't load).");
	Data::Declare<String>("Package Output Folder", File::GetProjectDir() + "/package", DataTarget::EDITOR, "Where File > Package game writes the package.");
	Data::Declare<bool>("Package Zip", true, DataTarget::EDITOR, "Whether File > Package game also zips the package.");
	Data::Declare<bool>("Package Pack Assets", true, DataTarget::EDITOR, "Whether File > Package game compresses the assets into paks/base.gpak (off: loose files in assets/).");
	Data::Declare<bool>("Package Encrypt", true, DataTarget::GAME, "Encrypt the game's pack, with the project's pack key (Settings > Secrets). Secrets ship only in an encrypted pack.");
	Data::Declare<String>("Cook Texture Format", "auto", DataTarget::GAME, "The GPU format packaged textures are cooked to: auto (BC7), bc7, bc1 (RGB, half the size), bc4 (one channel), bc5 (two, for normal maps) or rgba8 (as imported). A texture's Inspector can override it.");
	Data::Declare<bool>("Cook Texture Mips", false, DataTarget::GAME, "Whether packaged textures get a full mip chain (smoother when far away; off draws them as the editor does). A texture's Inspector can override it.");
	Data::Declare<bool>("Cook Meshes", true, DataTarget::GAME, "Whether packaged meshes are cooked: identical vertices merged, triangles and vertices reordered for the GPU, stored compactly. A mesh's header can switch it off (\"cook\": {\"optimize\": \"off\"}).");
	Data::Declare<bool>("Cook Animations", true, DataTarget::GAME, "Whether packaged animation clips are cooked: keys the animator would rebuild anyway are dropped and the clip is stored compactly. A clip's header can switch it off (\"cook\": {\"optimize\": \"off\"}).");
	Data::Declare<int>("Cook Texture Max Size", 0, DataTarget::GAME, "Packaged textures larger than this are scaled down by halves (0: keep their size). A texture's Inspector can override it.");
	Data::Declare<String>("Secrets", "", DataTarget::GAME, "Names of the secrets the game needs, separated by ';' (such as EOS.ClientId; EOS.ClientSecret). Their values are set in Settings > Secrets, per user, and never saved in the project.");

	ui_scale = Data::GetFloat("Toolbar UI Scale", 1.0f, DataTarget::EDITOR);

	show_types = Data::GetBool("Toolbar Show Types", false, DataTarget::EDITOR);
	show_game = Data::GetBool("Toolbar Show Game", true, DataTarget::EDITOR);
	show_scene = Data::GetBool("Toolbar Show Scene", true, DataTarget::EDITOR);
	show_inspector = Data::GetBool("Toolbar Show Inspector", true, DataTarget::EDITOR);
	show_assets = Data::GetBool("Toolbar Show Assets", true, DataTarget::EDITOR);
	show_console = Data::GetBool("Toolbar Show Console", true, DataTarget::EDITOR);
	show_data = Data::GetBool("Toolbar Show Settings", false, DataTarget::EDITOR);
	show_profiler = Data::GetBool("Toolbar Show Profiler", false, DataTarget::EDITOR);
	show_resources = Data::GetBool("Toolbar Show Resources", false, DataTarget::EDITOR);
	show_script = Data::GetBool("Toolbar Show Script", false, DataTarget::EDITOR);
	show_asset_editor = Data::GetBool("Toolbar Show Asset Editor", false, DataTarget::EDITOR);
	show_debug = Data::GetBool("Toolbar Show Debugger", false, DataTarget::EDITOR);

	InitializeStyle(Data::GetBool("Toolbar Theme", Projects::GetLightTheme(), DataTarget::EDITOR));

	ImPlot::CreateContext();

	InspectorView::Initialize();
	ScriptView::Initialize();
	AssetEditorView::Initialize();
}
// An editor font: engine/fonts/ in a release, else where the build found it.
static String FontFile(const char* builtPath)
{
	const String installed = File::GetEngineDir() + "/fonts/" + std::filesystem::u8path(builtPath).filename().u8string();
	return File::Exists(installed) ? installed : String(builtPath);
}


void Toolbar::InitializeStyle(bool lightTheme)
{
	theme = lightTheme;
	SelectTheme();

	ImGuiIO& io = ImGui::GetIO();

	const float uiScale = 1.0f;
	const float fontSize = 15.0f;
	const float iconSize = 13.0f;

	ImFontConfig config;
	config.OversampleH = 8;
	config.OversampleV = 8;
	io.Fonts->AddFontFromFileTTF(FontFile(FREE_FONTS_DROID_SANS).c_str(), fontSize * uiScale, &config);

	static const ImWchar icons_ranges[] = { ICON_MIN_FA, ICON_MAX_FA, 0 }; // will not be copied by AddFont* so keep in scope.
	config.MergeMode = true;
	config.OversampleH = 8;
	config.OversampleV = 8;
	io.Fonts->AddFontFromFileTTF(FontFile(FONT_AWESOME_6_FREE_SOLID_900).c_str(), iconSize * uiScale, &config, icons_ranges);

	// Large icons are rasterized at their display size instead of scaling the small font up.
	ImFontConfig largeConfig;
	largeConfig.OversampleH = 2;
	largeConfig.OversampleV = 2;
	g_largeIconFont = io.Fonts->AddFontFromFileTTF(FontFile(FONT_AWESOME_6_FREE_SOLID_900).c_str(), 44.0f * uiScale, &largeConfig, icons_ranges);

	// Code fonts for the script editor (each with the icons merged in)
	ImFontConfig codeConfig;
	codeConfig.OversampleH = 4;
	codeConfig.OversampleV = 4;
	g_monoFont = io.Fonts->AddFontFromFileTTF(FontFile(FREE_FONTS_DROID_SANS_MONO).c_str(), 14.0f * uiScale, &codeConfig);
	codeConfig.MergeMode = true;
	io.Fonts->AddFontFromFileTTF(FontFile(FONT_AWESOME_6_FREE_SOLID_900).c_str(), iconSize * uiScale, &codeConfig, icons_ranges);
	codeConfig.MergeMode = false;
	g_boldFont = io.Fonts->AddFontFromFileTTF(FontFile(FREE_FONTS_DROID_SANS_BOLD).c_str(), fontSize * uiScale, &codeConfig);
	codeConfig.MergeMode = true;
	io.Fonts->AddFontFromFileTTF(FontFile(FONT_AWESOME_6_FREE_SOLID_900).c_str(), iconSize * uiScale, &codeConfig, icons_ranges);
}

ImFont* Toolbar::GetLargeIconFont()
{
	return g_largeIconFont ? g_largeIconFont : ImGui::GetFont();
}

void Toolbar::Shutdown()
{
	PlayWindows::Stop(); // the windows Play launched close with the editor
	Window::SetCloseGuard(nullptr);
	ImPlot::DestroyContext();

	GameView::Shutdown();
	InspectorView::Shutdown();
	ScriptView::Shutdown();
	AssetEditorView::Shutdown();
	Packager::Shutdown();
	CommandHistory::Clear();

	Data::SetFloat("Toolbar UI Scale", ui_scale, DataTarget::EDITOR);

	Data::SetBool("Toolbar Show Types", show_types, DataTarget::EDITOR);
	Data::SetBool("Toolbar Show Game", show_game, DataTarget::EDITOR);
	Data::SetBool("Toolbar Show Scene", show_scene, DataTarget::EDITOR);
	Data::SetBool("Toolbar Show Inspector", show_inspector, DataTarget::EDITOR);
	Data::SetBool("Toolbar Show Assets", show_assets, DataTarget::EDITOR);
	Data::SetBool("Toolbar Show Console", show_console, DataTarget::EDITOR);
	Data::SetBool("Toolbar Show Settings", show_data, DataTarget::EDITOR);
	Data::SetBool("Toolbar Show Profiler", show_profiler, DataTarget::EDITOR);
	Data::SetBool("Toolbar Show Resources", show_resources, DataTarget::EDITOR);
	Data::SetBool("Toolbar Show Script", show_script, DataTarget::EDITOR);
	Data::SetBool("Toolbar Show Asset Editor", show_asset_editor, DataTarget::EDITOR);
	Data::SetBool("Toolbar Show Debugger", show_debug, DataTarget::EDITOR);

	Data::SetBool("Toolbar Theme", theme, DataTarget::EDITOR);
}

// ---- Panels ---------------------------------------------------------------------------------

struct Panel
{
	const char* label;
	const char* icon;
	const char* shortcut;
	bool* show;
};

static Panel g_panels[] = {
	{ "Scene", ICON_FA_CUBES, "Ctrl+1", &show_scene },
	{ "Game", ICON_FA_GAMEPAD, "Ctrl+2", &show_game },
	{ "Inspector", ICON_FA_EDIT, "Ctrl+3", &show_inspector },
	{ "Assets", ICON_FA_IMAGES, "Ctrl+4", &show_assets },
	{ "Console", ICON_FA_TERMINAL, "Ctrl+5", &show_console },
	{ "Script Editor", ICON_FA_CODE, "Ctrl+6", &show_script },
	{ "Debugger", ICON_FA_BUG, "Ctrl+7", &show_debug },
	{ "Settings", ICON_FA_SLIDERS_H, nullptr, &show_data },
	{ "Profiler", ICON_FA_CHART_PIE, nullptr, &show_profiler },
	{ "Resources", ICON_FA_CUBES, nullptr, &show_resources },
	{ "Asset Editor", ICON_FA_PHOTO_VIDEO, nullptr, &show_asset_editor },
	{ "Types", ICON_FA_SITEMAP, nullptr, &show_types },
};

// The default layout: hierarchy left, inspector right, assets and console below,
// and the scene, game and script editor sharing the middle.
static void BuildDefaultLayout(ImGuiID id, const ImVec2& size)
{
	ImGui::DockBuilderRemoveNode(id);
	ImGui::DockBuilderAddNode(id, ImGuiDockNodeFlags_DockSpace);
	ImGui::DockBuilderSetNodeSize(id, size);

	ImGuiID center = id;
	const ImGuiID right = ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, 0.24f, nullptr, &center);
	const ImGuiID left = ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, 0.17f / 0.76f, nullptr, &center);
	const ImGuiID bottom = ImGui::DockBuilderSplitNode(center, ImGuiDir_Down, 0.30f, nullptr, &center);

	// In each area the window docked last is the tab shown
	ImGui::DockBuilderDockWindow("###Hierarchy", left);
	ImGui::DockBuilderDockWindow("###SettingsPanel", right);
	ImGui::DockBuilderDockWindow("###Inspector", right);
	ImGui::DockBuilderDockWindow("###Console", bottom);
	ImGui::DockBuilderDockWindow("###Debugger", bottom);
	ImGui::DockBuilderDockWindow("###Profiler", bottom);
	ImGui::DockBuilderDockWindow("###Types", bottom);
	ImGui::DockBuilderDockWindow("###Assets", bottom);
	ImGui::DockBuilderDockWindow("###ScriptEditor", center);
	ImGui::DockBuilderDockWindow("###AssetEditor", center);
	ImGui::DockBuilderDockWindow("###Game", center);
	ImGui::DockBuilderDockWindow("###Scene", center);
	ImGui::DockBuilderFinish(id);
}

static void ResetLayout()
{
	reset_layout = true;
	show_scene = show_game = show_inspector = show_assets = show_console = true;
	ui_scale = 1.0f;
}

// The UI scale moves in whole pixels of text size (the base font at the monitor's DPI), so
// text never lands between pixel sizes.
static float BaseTextSize()
{
	return 15.0f * ImGuiImpl::GetDpiScale();
}

static float SnapUiScale(float scale)
{
	const float base = BaseTextSize();
	return std::max(1.0f, std::round(base * scale)) / base;
}

// ---- Menus ----------------------------------------------------------------------------------

static void QuitPopup()
{
	if (g_quitPrompt)
	{
		ImGui::OpenPopup("Unsaved changes##quit");
		g_quitPrompt = false;
	}
	ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
	if (!ImGui::BeginPopupModal("Unsaved changes##quit", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
		return;

	const bool scene = !playing && IsSceneModified();
	const int scripts = ScriptView::UnsavedCount();
	const int assets = AssetEditorView::UnsavedCount();
	ImGui::Text("Save your changes before closing?");
	ImGui::Spacing();
	if (scene)
		ImGui::BulletText("Scene %s", SceneName(CurrentScene()).c_str());
	if (scripts > 0)
		ImGui::BulletText(scripts == 1 ? "1 script" : "%d scripts", scripts);
	if (assets > 0)
		ImGui::BulletText(assets == 1 ? "1 asset in the Asset Editor" : "%d assets in the Asset Editor", assets);
	ImGui::Spacing();

	const float w = ImGui::GetFrameHeight() * 4.5f;
	if (ImGui::Button("Save", ImVec2(w, 0)) || ImGui::IsKeyPressed(ImGuiKey_Enter))
	{
		// The scene first: saving a script reloads the scene from disk.
		if (scene)
			SaveScene();
		const bool savedAssets = AssetEditorView::SaveAll();
		if (ScriptView::SaveAll() && savedAssets)
			Runtime::Close();
		ImGui::CloseCurrentPopup();
	}
	ImGui::SameLine();
	if (ImGui::Button("Don't save", ImVec2(w, 0)))
	{
		Runtime::Close();
		ImGui::CloseCurrentPopup();
	}
	ImGui::SameLine();
	if (ImGui::Button("Cancel", ImVec2(w, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
		ImGui::CloseCurrentPopup();
	ImGui::EndPopup();
}

static void MigratePopup()
{
	if (g_migratePrompt)
	{
		ImGui::OpenPopup("Convert to asset ids");
		g_migratePrompt = false;
	}
	ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
	if (!ImGui::BeginPopupModal("Convert to asset ids", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
		return;

	ImGui::Text("%d assets in this project have no id yet.", (int)g_legacyAssets);
	ImGui::TextWrapped("Converting gives every asset an id in a header (and source files like .fbx a .meta file next to them), and makes references use ids, so moving or renaming an asset no longer breaks what uses it. It rewrites the project's asset files; keep them in version control.");
	const bool modified = IsSceneModified();
	if (modified)
		ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.3f, 1.0f), "Save the scene first: it is reloaded afterwards.");
	ImGui::Spacing();
	const float w = ImGui::GetFrameHeight() * 5.0f;
	ImGui::BeginDisabled(modified || playing);
	if (ImGui::Button("Convert", ImVec2(w, 0)))
	{
		AssetMigrationReport report;
		AssetMigration::Run(report);
		ResourceCache::Rebind();
		ReloadAll(false);
		g_legacyAssets = AssetMigration::CountLegacy();
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndDisabled();
	ImGui::SameLine();
	if (ImGui::Button("Not now", ImVec2(w, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
		ImGui::CloseCurrentPopup();
	ImGui::EndPopup();
}

static void NewProjectPopup()
{
	if (show_new_project)
	{
		ImGui::OpenPopup("New project");
		show_new_project = false;
	}
	const ImGuiViewport* viewport = ImGui::GetMainViewport();
	ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
	ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 34, 0), ImGuiCond_Appearing);
	if (ImGui::BeginPopupModal("New project", nullptr, ImGuiWindowFlags_NoSavedSettings))
	{
		bool cancelled = false;
		const String created = LauncherView::NewProjectForm(cancelled);
		if (!created.empty())
			SwitchProject(created);
		if (cancelled || !created.empty())
			ImGui::CloseCurrentPopup();
		ImGui::EndPopup();
	}
}

static void SwitchProject(const String& projectFile)
{
	if (projectFile.empty() || projectFile == File::GetProjectFile())
		return;
	g_switchProject = projectFile;
}

static void MenuFile()
{
	if (ImGui::MenuItem(ICON_FA_PLUS "  New project..."))
	{
		LauncherView::ResetNewProjectForm();
		show_new_project = true;
	}
	if (ImGui::MenuItem(ICON_FA_FOLDER_OPEN "  Open project..."))
		SwitchProject(Projects::BrowseForProject());
	const auto& recent = Projects::GetRecent();
	if (ImGui::BeginMenu(ICON_FA_CLOCK "  Open recent", recent.size() > 1))
	{
		for (const auto& path : recent)
		{
			if (path == File::GetProjectFile())
				continue;
			if (ImGui::MenuItem(Projects::GetName(path).c_str()))
				SwitchProject(path);
			if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
				ImGui::SetTooltip("%s", path.c_str());
		}
		ImGui::EndMenu();
	}
	ImGui::Separator();
	if (ImGui::BeginMenu(ICON_FA_FOLDER_OPEN "  Open scene"))
	{
		File::FindEach("[assets]", ".scene", [](const String& path, const String& name)
			{
				if (ImGui::MenuItem(name.c_str(), nullptr, path == CurrentScene()))
					OpenScene(path);
			});
		ImGui::EndMenu();
	}
	if (ImGui::MenuItem(ICON_FA_SAVE "  Save scene", "Ctrl+S", false, !playing))
		SaveScene();
	if (ImGui::MenuItem(ICON_FA_SYNC_ALT "  Reload scripts", "Ctrl+R", false, !playing))
		ReloadAll(false);
	ImGui::Separator();
	if (ImGui::MenuItem(ICON_FA_BOX "  Package game..."))
		show_package = true;
	ImGui::Separator();
	if (ImGui::MenuItem("      Convert to asset ids...", nullptr, false, g_legacyAssets > 0))
		g_migratePrompt = true;
	if (ImGui::MenuItem("      Exit") && RequestQuit())
		Runtime::Close();
}

static void MenuEdit()
{
	const String undo = "Undo " + CommandHistory::GetUndoLabel();
	const String redo = "Redo " + CommandHistory::GetRedoLabel();
	if (ImGui::MenuItem(CommandHistory::CanUndo() ? undo.c_str() : "Undo", "Ctrl+Z", false, !playing && CommandHistory::CanUndo()))
		CommandHistory::Undo();
	if (ImGui::MenuItem(CommandHistory::CanRedo() ? redo.c_str() : "Redo", "Ctrl+Y", false, !playing && CommandHistory::CanRedo()))
		CommandHistory::Redo();
}

static void MenuView()
{
	for (auto& panel : g_panels)
	{
		const String label = String(panel.icon) + "  " + panel.label;
		if (ImGui::MenuItem(label.c_str(), panel.shortcut, *panel.show))
			*panel.show = !*panel.show;
	}
	ImGui::Separator();
	if (ImGui::MenuItem(ICON_FA_EXPAND "  Maximize game", "F11", GameView::IsMaximized(), playing))
		GameView::SetMaximized(!GameView::IsMaximized());
	if (ImGui::MenuItem("      Reset layout"))
		ResetLayout();
	ImGui::Separator();
	ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9);
	const float base = BaseTextSize();
	int textSize = (int)std::lround(base * ui_scale);
	if (ImGui::SliderInt("UI scale", &textSize, (int)std::ceil(base * 0.75f), (int)std::floor(base * 2.0f), "%d px text"))
		ui_scale = textSize / base;
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
		ImGui::SetTooltip("The editor's text size in pixels; widgets grow with it. View > Reset layout sets it back.");
	if (ImGui::MenuItem("      Light theme", nullptr, theme))
	{
		theme = !theme;
		SelectTheme();
		Projects::SetLightTheme(theme); // the start screen follows
		Projects::Save();
	}
}

// ---- Play bar -------------------------------------------------------------------------------

// A flat icon button; active ones are tinted with the accent.
static bool BarButton(const char* label, const char* tip, bool active, bool enabled = true)
{
	const float h = ImGui::GetFrameHeight();
	ImGui::BeginDisabled(!enabled);
	ImGui::PushStyleColor(ImGuiCol_Button, active ? ImVec4(ACCENT.x, ACCENT.y, ACCENT.z, 0.22f) : ImVec4(0, 0, 0, 0));
	if (active)
		ImGui::PushStyleColor(ImGuiCol_Text, ACCENT);
	const bool pressed = ImGui::Button(label, ImVec2(h * 1.6f, h));
	if (active)
		ImGui::PopStyleColor();
	ImGui::PopStyleColor();
	ImGui::EndDisabled();
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort | ImGuiHoveredFlags_AllowWhenDisabled))
		ImGui::SetTooltip("%s", tip);
	ImGui::SameLine(0, 2);
	return pressed;
}

static void PlayBar(float menusEnd)
{
	const ImGuiStyle& style = ImGui::GetStyle();
	const float h = ImGui::GetFrameHeight();
	const float buttonW = h * 1.6f;

	// The open scene, as an asset field like the inspector's: click to pick another, or drop one.
	const char* modified = IsSceneModified() ? " *" : nullptr;
	const float sceneW = std::clamp(AssetPicker::FieldWidth(CurrentScene(), modified), h * 6.0f, h * 14.0f);
	const float windowsW = h * 1.9f;
	const float groupW = buttonW * 3 + 2 * 3 + windowsW + 2 + 12 + sceneW;
	const float x = Math::Max(menusEnd + 24.0f, std::round((ImGui::GetWindowWidth() - groupW) * 0.5f));
	ImGui::SetCursorPosX(x);

	ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 5.0f);
	if (BarButton(playing ? ICON_FA_STOP "##play" : ICON_FA_PLAY "##play", playing ? "Stop (F5)" : "Play (F5)", playing))
		TogglePlay();
	if (BarButton(ICON_FA_PAUSE "##pause", paused ? "Resume (F6)" : "Pause (F6)", playing && paused, playing))
		paused = !paused;
	if (BarButton(ICON_FA_STEP_FORWARD "##step", "Next frame (F7)", false, playing && paused))
		next_frame = true;

	// How many copies Play runs (PlayWindows): a click opens the settings.
	{
		const int count = PlayWindows::GetCount();
		char label[32];
		snprintf(label, sizeof(label), ICON_FA_DESKTOP " %d##windows", count);
		ImGui::BeginDisabled(playing);
		ImGui::PushStyleColor(ImGuiCol_Button, count > 1 ? ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive) : ImVec4(0, 0, 0, 0));
		if (ImGui::Button(label, ImVec2(windowsW, h)))
			ImGui::OpenPopup("##playwindows");
		ImGui::PopStyleColor();
		ImGui::EndDisabled();
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort | ImGuiHoveredFlags_AllowWhenDisabled))
			ImGui::SetTooltip(count > 1 ? "Play runs %d copies of the game: the editor's and %d in their own windows. Click to change" : "Play runs one copy of the game. Click to run more, for a network game", count, count - 1);
		if (ImGui::BeginPopup("##playwindows"))
		{
			PlayWindows::DrawSettings();
			ImGui::EndPopup();
		}
		ImGui::SameLine(0, 2);
	}

	ImGui::SameLine(0, 12);
	AssetPicker::FieldOptions options;
	options.width = sceneW;
	options.suffix = modified;
	options.empty = "Untitled";
	options.tooltip = modified ? "Unsaved changes. Click to open another scene, double-click to show it in Assets, or drop one here" : "Click to open another scene, double-click to show it in Assets, or drop one here";
	const String picked = [&] { const char* p = AssetPicker::Field("##scene", CurrentScene(), "scene", options); return String(p ? p : ""); }();
	ImGui::PopStyleVar();
	if (!picked.empty() && picked != CurrentScene())
		OpenScene(picked);
}

// Right side of the bar: reload and error status, then the engine version.
static void StatusArea()
{
	const ImGuiStyle& style = ImGui::GetStyle();
	char version[32];
	snprintf(version, sizeof(version), "Gauntlet v%s", GAUNTLET_VERSION_STR);

	const bool error = Script::HasError();
	const bool ok = !error && ok_timer > 0.0f;
	const char* status = error ? ICON_FA_TIMES_CIRCLE "  Script error" : ICON_FA_CHECK_CIRCLE "  Scripts reloaded";
	const float statusW = (error || ok) ? ImGui::CalcTextSize(status).x + style.FramePadding.x * 2 + style.ItemSpacing.x : 0.0f;
	const float versionW = ImGui::CalcTextSize(version).x;

	ImGui::SameLine();
	ImGui::SetCursorPosX(ImGui::GetWindowWidth() - statusW - versionW - style.WindowPadding.x - 8.0f);
	if (error || ok)
	{
		ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
		ImGui::PushStyleColor(ImGuiCol_Text, error ? ERROR_COLOR : OK_COLOR);
		if (ImGui::Button(status))
		{
			if (error)
			{
				show_console = true;
				ImGui::SetWindowFocus("###Console");
				Script::ClearError();
				paused = false;
			}
			else
				ok_timer = 0.0f;
		}
		ImGui::PopStyleColor(2);
		Tooltip(error ? "Open the console and resume" : "Dismiss");
		ImGui::SameLine();
	}
	ImGui::TextDisabled("%s", version);
}

// ---- Shortcuts ------------------------------------------------------------------------------

static bool ScriptEditorFocused()
{
	ImGuiWindow* nav = GImGui->NavWindow;
	return nav && nav->RootWindow && std::strstr(nav->RootWindow->Name, "ScriptEditor") != nullptr;
}

static void Shortcuts()
{
	const ImGuiIO& io = ImGui::GetIO();

	// While the debugger holds the game, F5 continues it (ScriptView handles that)
	if (ImGui::IsKeyPressed(ImGuiKey_F5, false) && !ScriptDebug::IsPaused())
		TogglePlay();
	if (ImGui::IsKeyPressed(ImGuiKey_F6, false) && playing)
		paused = !paused;
	if (ImGui::IsKeyPressed(ImGuiKey_F7, false) && playing && paused)
		next_frame = true;
	// F11 steps into a call while the debugger holds the game
	if (ImGui::IsKeyPressed(ImGuiKey_F11, false) && playing && !ScriptDebug::IsPaused())
		GameView::SetMaximized(!GameView::IsMaximized());

	if (!io.KeyCtrl || io.WantTextInput || ScriptEditorFocused())
		return;
	// Ctrl+S/Z/Y over the Asset Editor (or the Inspector showing one of its tabs) are its own.
	if (!playing && AssetEditorView::HandleShortcuts())
		return;

	if (!playing)
	{
		if (ImGui::IsKeyPressed(ImGuiKey_Z, false))
		{
			if (io.KeyShift) CommandHistory::Redo();
			else CommandHistory::Undo();
		}
		if (ImGui::IsKeyPressed(ImGuiKey_Y, false))
			CommandHistory::Redo();
		if (ImGui::IsKeyPressed(ImGuiKey_S, false))
			SaveScene();
		if (ImGui::IsKeyPressed(ImGuiKey_R, false))
			ReloadAll(false);
	}

	const ImGuiKey keys[] = { ImGuiKey_1, ImGuiKey_2, ImGuiKey_3, ImGuiKey_4, ImGuiKey_5, ImGuiKey_6, ImGuiKey_7 };
	for (int i = 0; i < 7; i++)
		if (ImGui::IsKeyPressed(keys[i], false))
			*g_panels[i].show = !*g_panels[i].show;
}

// ---- Frame ----------------------------------------------------------------------------------

void Toolbar::Present()
{
	PROFILE_FUNCTION_IN(ProfileCategory::EDITOR);

	ok_timer -= Time::GetUnscaledDeltaTime();
	maximized_hint -= Time::GetUnscaledDeltaTime();
	static bool s_snapped = false; // a saved scale from before whole-pixel steps
	if (!s_snapped)
	{
		ui_scale = SnapUiScale(ui_scale);
		s_snapped = true;
	}
	ImGui::GetStyle().FontScaleMain = ui_scale;

	// A script error holds the game until it is dismissed
	if (playing && Script::HasError())
		paused = true;

	Shortcuts();
	ScriptView::Update(show_script, show_debug);

	// Maximized, the game is all there is; F11 brings the editor back
	static bool was_maximized = false;
	if (GameView::IsMaximized() && !was_maximized)
		maximized_hint = 3.0f;
	was_maximized = GameView::IsMaximized();

	if (playing && GameView::IsMaximized())
	{
		GameView::PresentMaximized(playing, IsPaused());
		if (maximized_hint > 0.0f)
		{
			ImGui::SetNextWindowPos(ImVec2(ImGui::GetMainViewport()->Pos.x + 16, ImGui::GetMainViewport()->Pos.y + 16));
			ImGui::SetNextWindowBgAlpha(0.6f);
			ImGui::Begin("##MaximizedHint", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing);
			ImGui::TextUnformatted("F11 to show the editor");
			ImGui::End();
		}
		return;
	}

	float menuBarHeight = 0.0f;
	if (ImGui::BeginMainMenuBar())
	{
		menuBarHeight = ImGui::GetWindowSize().y;
		if (ImGui::BeginMenu("File")) { MenuFile(); ImGui::EndMenu(); }
		if (ImGui::BeginMenu("Edit")) { MenuEdit(); ImGui::EndMenu(); }
		if (ImGui::BeginMenu("View")) { MenuView(); ImGui::EndMenu(); }
		const float menusEnd = ImGui::GetCursorPosX();
		PlayBar(menusEnd);
		StatusArea();
		ImGui::EndMainMenuBar();
	}

	// The dock space fills the window below the bar
	const ImGuiViewport* viewport = ImGui::GetMainViewport();
	ImGui::SetNextWindowPos(ImVec2(viewport->Pos.x, viewport->Pos.y + menuBarHeight));
	ImGui::SetNextWindowSize(ImVec2(viewport->Size.x, viewport->Size.y - menuBarHeight));
	ImGui::SetNextWindowViewport(viewport->ID);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
	ImGui::Begin("##DockSpace", nullptr,
		ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
		ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus |
		ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_NoSavedSettings);
	ImGui::PopStyleVar(3);

	const ImGuiID dockspaceId = ImGui::GetID("##EditorDock");
	if (reset_layout || ImGui::DockBuilderGetNode(dockspaceId) == nullptr)
	{
		reset_layout = false;
		BuildDefaultLayout(dockspaceId, ImVec2(viewport->Size.x, viewport->Size.y - menuBarHeight));
	}
	ImGui::DockSpace(dockspaceId, ImVec2(0.0f, 0.0f), ImGuiDockNodeFlags_None);

	if (show_data) DataView::Present(show_data);
	if (show_profiler) ProfilerView::Present(show_profiler);
	if (ResourcesView::ConsumeShowRequest()) show_resources = true;
	if (show_resources) ResourcesView::Present(show_resources);
	if (show_inspector) InspectorView::Present(show_inspector);
	if (AssetsView::ConsumeShowRequest()) show_assets = true;
	if (show_assets) AssetsView::Present(show_assets);
	if (show_types) GameObjectView::Present(show_types);
	if (show_console) ConsoleView::Present(show_console);
	if (show_scene) SceneView::Present(show_scene);
	if (show_game) GameView::Present(show_game, playing, IsPaused());
	if (show_script) ScriptView::Present(show_script);
	if (AssetEditorView::ConsumeShowRequest()) show_asset_editor = true;
	if (show_asset_editor) AssetEditorView::Present(show_asset_editor);
	if (show_package) PackageView::Present(show_package);
	if (show_debug) ScriptView::PresentDebugger(show_debug);

	NewProjectPopup();
	MigratePopup();
	QuitPopup();

	ImGui::End();

	// Another project opens in a new editor; this one saves its scene and closes.
	if (!g_switchProject.empty())
	{
		const String project = g_switchProject;
		g_switchProject.clear();
		if (playing)
			Toolbar::StopPlaying();
		if (IsSceneModified())
			SaveScene();
		if (Projects::Launch(project))
			Runtime::Close();
	}

	SceneUndo::Update(playing);
}

static void StyleLight()
{
	ImVec4* colors = ImGui::GetStyle().Colors;
	colors[ImGuiCol_Text] = ImVec4(0.00f, 0.00f, 0.00f, 1.00f);
	colors[ImGuiCol_TextDisabled] = ImVec4(0.60f, 0.60f, 0.60f, 1.00f);
	colors[ImGuiCol_WindowBg] = ImVec4(0.94f, 0.94f, 0.94f, 1.00f);
	colors[ImGuiCol_ChildBg] = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
	colors[ImGuiCol_PopupBg] = ImVec4(1.00f, 1.00f, 1.00f, 0.98f);
	colors[ImGuiCol_Border] = ImVec4(0.00f, 0.00f, 0.00f, 0.30f);
	colors[ImGuiCol_BorderShadow] = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
	colors[ImGuiCol_FrameBg] = ImVec4(1.00f, 1.00f, 1.00f, 1.00f);
	colors[ImGuiCol_FrameBgHovered] = ImVec4(0.26f, 0.59f, 0.98f, 0.40f);
	colors[ImGuiCol_FrameBgActive] = ImVec4(0.26f, 0.59f, 0.98f, 0.67f);
	colors[ImGuiCol_TitleBg] = ImVec4(0.96f, 0.96f, 0.96f, 1.00f);
	colors[ImGuiCol_TitleBgActive] = ImVec4(0.82f, 0.82f, 0.82f, 1.00f);
	colors[ImGuiCol_TitleBgCollapsed] = ImVec4(1.00f, 1.00f, 1.00f, 0.51f);
	colors[ImGuiCol_MenuBarBg] = ImVec4(0.86f, 0.86f, 0.86f, 1.00f);
	colors[ImGuiCol_ScrollbarBg] = ImVec4(0.98f, 0.98f, 0.98f, 0.53f);
	colors[ImGuiCol_ScrollbarGrab] = ImVec4(0.69f, 0.69f, 0.69f, 0.80f);
	colors[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.49f, 0.49f, 0.49f, 0.80f);
	colors[ImGuiCol_ScrollbarGrabActive] = ImVec4(0.49f, 0.49f, 0.49f, 1.00f);
	colors[ImGuiCol_CheckMark] = ImVec4(0.26f, 0.59f, 0.98f, 1.00f);
	colors[ImGuiCol_SliderGrab] = ImVec4(0.26f, 0.59f, 0.98f, 0.78f);
	colors[ImGuiCol_SliderGrabActive] = ImVec4(0.46f, 0.54f, 0.80f, 0.60f);
	colors[ImGuiCol_Button] = ImVec4(0.69f, 0.69f, 0.69f, 0.80f);
	colors[ImGuiCol_ButtonHovered] = ImVec4(0.26f, 0.59f, 0.98f, 1.00f);
	colors[ImGuiCol_ButtonActive] = ImVec4(0.06f, 0.53f, 0.98f, 1.00f);
	colors[ImGuiCol_Header] = ImVec4(0.26f, 0.59f, 0.98f, 0.31f);
	colors[ImGuiCol_HeaderHovered] = ImVec4(0.26f, 0.59f, 0.98f, 0.80f);
	colors[ImGuiCol_HeaderActive] = ImVec4(0.26f, 0.59f, 0.98f, 1.00f);
	colors[ImGuiCol_Separator] = ImVec4(0.39f, 0.39f, 0.39f, 0.62f);
	colors[ImGuiCol_SeparatorHovered] = ImVec4(0.14f, 0.44f, 0.80f, 0.78f);
	colors[ImGuiCol_SeparatorActive] = ImVec4(0.14f, 0.44f, 0.80f, 1.00f);
	colors[ImGuiCol_ResizeGrip] = ImVec4(0.80f, 0.80f, 0.80f, 0.56f);
	colors[ImGuiCol_ResizeGripHovered] = ImVec4(0.26f, 0.59f, 0.98f, 0.67f);
	colors[ImGuiCol_ResizeGripActive] = ImVec4(0.26f, 0.59f, 0.98f, 0.95f);
	colors[ImGuiCol_Tab] = ImVec4(0.76f, 0.80f, 0.84f, 0.93f);
	colors[ImGuiCol_TabHovered] = ImVec4(0.26f, 0.59f, 0.98f, 0.80f);
	colors[ImGuiCol_TabSelected] = ImVec4(0.60f, 0.73f, 0.88f, 1.00f);
	colors[ImGuiCol_TabDimmed] = ImVec4(0.92f, 0.93f, 0.94f, 0.99f);
	colors[ImGuiCol_TabDimmedSelected] = ImVec4(0.74f, 0.82f, 0.91f, 1.00f);
	colors[ImGuiCol_DockingPreview] = ImVec4(0.26f, 0.59f, 0.98f, 0.22f);
	colors[ImGuiCol_DockingEmptyBg] = ImVec4(0.20f, 0.20f, 0.20f, 1.00f);
	colors[ImGuiCol_PlotLines] = ImVec4(0.39f, 0.39f, 0.39f, 1.00f);
	colors[ImGuiCol_PlotLinesHovered] = ImVec4(1.00f, 0.43f, 0.35f, 1.00f);
	colors[ImGuiCol_PlotHistogram] = ImVec4(0.90f, 0.70f, 0.00f, 1.00f);
	colors[ImGuiCol_PlotHistogramHovered] = ImVec4(1.00f, 0.45f, 0.00f, 1.00f);
	colors[ImGuiCol_TextSelectedBg] = ImVec4(0.26f, 0.59f, 0.98f, 0.35f);
	colors[ImGuiCol_DragDropTarget] = ImVec4(0.26f, 0.59f, 0.98f, 0.95f);
	colors[ImGuiCol_NavHighlight] = ImVec4(0.26f, 0.59f, 0.98f, 0.80f);
	colors[ImGuiCol_NavWindowingHighlight] = ImVec4(0.70f, 0.70f, 0.70f, 0.70f);
	colors[ImGuiCol_NavWindowingDimBg] = ImVec4(0.20f, 0.20f, 0.20f, 0.20f);
	colors[ImGuiCol_ModalWindowDimBg] = ImVec4(0.20f, 0.20f, 0.20f, 0.35f);

	ImGuiStyle& style = ImGui::GetStyle();
	style.WindowBorderSize = 0;
	style.ChildBorderSize = 0;
	style.PopupBorderSize = 0;
	style.FrameBorderSize = 0;
	style.TabBorderSize = 0;
}

// Dark editor theme: near-black panels with a single warm accent.
static void StyleDark()
{
	const ImVec4 bg0    = ImVec4(0.075f, 0.078f, 0.090f, 1.00f); // deepest: menus, title bars
	const ImVec4 bg1    = ImVec4(0.105f, 0.110f, 0.125f, 1.00f); // panels
	const ImVec4 bg2    = ImVec4(0.150f, 0.157f, 0.176f, 1.00f); // inputs, buttons
	const ImVec4 bg3    = ImVec4(0.200f, 0.208f, 0.231f, 1.00f); // hovered
	const ImVec4 text   = ImVec4(0.880f, 0.890f, 0.910f, 1.00f);
	const ImVec4 muted  = ImVec4(0.500f, 0.520f, 0.560f, 1.00f);
	const ImVec4 accent = ImVec4(0.950f, 0.620f, 0.220f, 1.00f); // torch amber
	auto withAlpha = [](ImVec4 c, float a) { c.w = a; return c; };

	ImVec4* colors = ImGui::GetStyle().Colors;
	colors[ImGuiCol_Text] = text;
	colors[ImGuiCol_TextDisabled] = muted;
	colors[ImGuiCol_WindowBg] = bg1;
	colors[ImGuiCol_ChildBg] = withAlpha(bg1, 0.0f);
	colors[ImGuiCol_PopupBg] = withAlpha(bg0, 0.98f);
	colors[ImGuiCol_Border] = ImVec4(0.00f, 0.00f, 0.00f, 0.45f);
	colors[ImGuiCol_BorderShadow] = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
	colors[ImGuiCol_FrameBg] = bg2;
	colors[ImGuiCol_FrameBgHovered] = bg3;
	colors[ImGuiCol_FrameBgActive] = withAlpha(accent, 0.35f);
	colors[ImGuiCol_TitleBg] = bg0;
	colors[ImGuiCol_TitleBgActive] = bg0;
	colors[ImGuiCol_TitleBgCollapsed] = bg0;
	colors[ImGuiCol_MenuBarBg] = bg0;
	colors[ImGuiCol_ScrollbarBg] = withAlpha(bg0, 0.0f);
	colors[ImGuiCol_ScrollbarGrab] = bg3;
	colors[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.30f, 0.31f, 0.34f, 1.00f);
	colors[ImGuiCol_ScrollbarGrabActive] = accent;
	colors[ImGuiCol_CheckMark] = accent;
	colors[ImGuiCol_SliderGrab] = withAlpha(accent, 0.80f);
	colors[ImGuiCol_SliderGrabActive] = accent;
	colors[ImGuiCol_Button] = bg2;
	colors[ImGuiCol_ButtonHovered] = bg3;
	colors[ImGuiCol_ButtonActive] = withAlpha(accent, 0.55f);
	colors[ImGuiCol_Header] = bg2;
	colors[ImGuiCol_HeaderHovered] = bg3;
	colors[ImGuiCol_HeaderActive] = withAlpha(accent, 0.35f);
	colors[ImGuiCol_Separator] = ImVec4(1.00f, 1.00f, 1.00f, 0.07f);
	colors[ImGuiCol_SeparatorHovered] = withAlpha(accent, 0.60f);
	colors[ImGuiCol_SeparatorActive] = accent;
	colors[ImGuiCol_ResizeGrip] = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
	colors[ImGuiCol_ResizeGripHovered] = withAlpha(accent, 0.60f);
	colors[ImGuiCol_ResizeGripActive] = accent;
	colors[ImGuiCol_Tab] = bg0;
	colors[ImGuiCol_TabHovered] = bg3;
	colors[ImGuiCol_TabSelected] = bg1;
	colors[ImGuiCol_TabDimmed] = bg0;
	colors[ImGuiCol_TabDimmedSelected] = bg1;
	colors[ImGuiCol_DockingPreview] = withAlpha(accent, 0.40f);
	colors[ImGuiCol_DockingEmptyBg] = bg0;
	colors[ImGuiCol_PlotLines] = accent;
	colors[ImGuiCol_PlotLinesHovered] = text;
	colors[ImGuiCol_PlotHistogram] = accent;
	colors[ImGuiCol_PlotHistogramHovered] = text;
	colors[ImGuiCol_TableHeaderBg] = bg0;
	colors[ImGuiCol_TableBorderStrong] = ImVec4(0.00f, 0.00f, 0.00f, 0.50f);
	colors[ImGuiCol_TableBorderLight] = ImVec4(1.00f, 1.00f, 1.00f, 0.05f);
	colors[ImGuiCol_TableRowBg] = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
	colors[ImGuiCol_TableRowBgAlt] = ImVec4(1.00f, 1.00f, 1.00f, 0.03f);
	colors[ImGuiCol_TextSelectedBg] = withAlpha(accent, 0.30f);
	colors[ImGuiCol_DragDropTarget] = accent;
	colors[ImGuiCol_NavHighlight] = accent;
	colors[ImGuiCol_NavWindowingHighlight] = withAlpha(text, 0.70f);
	colors[ImGuiCol_NavWindowingDimBg] = ImVec4(0.00f, 0.00f, 0.00f, 0.50f);
	colors[ImGuiCol_ModalWindowDimBg] = ImVec4(0.00f, 0.00f, 0.00f, 0.55f);

	ImGuiStyle& style = ImGui::GetStyle();
	style.WindowPadding = ImVec2(10.0f, 10.0f);
	style.FramePadding = ImVec2(8.0f, 4.0f);
	style.CellPadding = ImVec2(6.0f, 4.0f);
	style.ItemSpacing = ImVec2(8.0f, 6.0f);
	style.ItemInnerSpacing = ImVec2(6.0f, 4.0f);
	style.IndentSpacing = 16.0f;
	style.ScrollbarSize = 10.0f;
	style.GrabMinSize = 10.0f;
	style.WindowBorderSize = 1.0f;
	style.ChildBorderSize = 0.0f;
	style.PopupBorderSize = 1.0f;
	style.FrameBorderSize = 0.0f;
	style.TabBorderSize = 0.0f;
	style.WindowRounding = 0.0f; // docked panels look best square
	style.ChildRounding = 4.0f;
	style.FrameRounding = 4.0f;
	style.PopupRounding = 6.0f;
	style.ScrollbarRounding = 6.0f;
	style.GrabRounding = 4.0f;
	style.TabRounding = 4.0f;
	style.WindowMenuButtonPosition = ImGuiDir_None;
}
