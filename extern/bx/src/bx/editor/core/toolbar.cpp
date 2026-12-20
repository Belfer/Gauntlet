#include "bx/editor/core/toolbar.hpp"

#include "bx/editor/views/profiler_view.hpp"
#include "bx/editor/views/data_view.hpp"
#include "bx/editor/views/scene_view.hpp"
#include "bx/editor/views/inspector_view.hpp"
#include "bx/editor/views/assets_view.hpp"
#include "bx/editor/views/settings_view.hpp"
#include "bx/editor/views/gameobject_view.hpp"
#include "bx/editor/views/console_view.hpp"
#include "bx/editor/views/script_view.hpp"
#include "bx/editor/views/package_view.hpp"
#include "bx/editor/core/packager.hpp"
#include <bx/engine/modules/script_debug.hpp>
#include <bx/engine/modules/audio.hpp>

#include <bx/engine/core/time.hpp>
#include <bx/engine/core/version.hpp>
#include <bx/engine/core/data.hpp>
#include <bx/engine/core/application.hpp>
#include <bx/engine/modules/window.hpp>
#include <bx/engine/modules/script.hpp>

#include <bx/framework/gameobject.hpp>

#include <bx/runtime/runtime.hpp>

#define IMGUI_DEFINE_MATH_OPERATORS
#include <imgui.h>
#include <imgui_internal.h>
#include <implot.h>
#include <IconsFontAwesome5.h>

#include <cstdlib>

static bool playing = false;
static bool paused = false;
static float ui_scale = 1.0f;

static bool show_gameobjects = true;
static bool show_scene = true;
static bool show_inspector = true;
static bool show_assets = true;
static bool show_console = true;
static bool show_data = false;
static bool show_profiler = false;
static bool show_script = false;
static bool show_debug = false;
static bool show_package = false;
//static bool show_settings = false;

static float ok_timer = 0.0f;
static bool theme = false;
static bool next_frame = false;
static ImFont* g_largeIconFont = nullptr;
static ImFont* g_monoFont = nullptr;
static ImFont* g_boldFont = nullptr;

static void StyleLight();
static void StyleDark();

static void Tooltip(const char* tooltip)
{
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
		ImGui::SetTooltip("%s", tooltip);
}

// Enter or leave play mode. Entering saves the scene; leaving reloads it,
// so anything that happened while playing is discarded.
static void TogglePlay()
{
	playing = !playing;
	const String& scene = Data::GetString("Current Scene", "", DataTarget::EDITOR);

	if (playing)
	{
		Scene::Save(scene);
		Window::SetCursorMode(CursorMode::HIDDEN);
	}
	else
	{
		paused = false;
		Audio::StopAll();
		Runtime::Reload();
		Scene::Load(scene);
		Window::SetCursorMode(CursorMode::NORMAL);
	}
}

static void SelectTheme()
{
	if (theme) StyleLight();
	else StyleDark();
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

void Toolbar::Initialize()
{
	ui_scale = Data::GetFloat("Toolbar UI Scale", 1.0f, DataTarget::EDITOR);

	show_gameobjects = Data::GetBool("Toolbar Show GameObjects", true, DataTarget::EDITOR);
	show_scene = Data::GetBool("Toolbar Show Scene", true, DataTarget::EDITOR);
	show_inspector = Data::GetBool("Toolbar Show Inspector", true, DataTarget::EDITOR);
	show_assets = Data::GetBool("Toolbar Show Assets", true, DataTarget::EDITOR);
	show_console = Data::GetBool("Toolbar Show Console", true, DataTarget::EDITOR);
	show_data = Data::GetBool("Toolbar Show Data", false, DataTarget::EDITOR);
	show_profiler = Data::GetBool("Toolbar Show Profiler", false, DataTarget::EDITOR);
	show_script = Data::GetBool("Toolbar Show Script", false, DataTarget::EDITOR);
	show_debug = Data::GetBool("Toolbar Show Debugger", false, DataTarget::EDITOR);

	theme = Data::GetBool("Toolbar Theme", false, DataTarget::EDITOR);

	SelectTheme();

	ImPlot::CreateContext();

	ImGuiIO& io = ImGui::GetIO();

	const float uiScale = 1.0f;
	const float fontSize = 15.0f;
	const float iconSize = 13.0f;

	ImFontConfig config;
	config.OversampleH = 8;
	config.OversampleV = 8;
	io.Fonts->AddFontFromFileTTF(FREE_FONTS_DROID_SANS, fontSize * uiScale, &config);

	static const ImWchar icons_ranges[] = { ICON_MIN_FA, ICON_MAX_FA, 0 }; // will not be copied by AddFont* so keep in scope.
	config.MergeMode = true;
	config.OversampleH = 8;
	config.OversampleV = 8;
	io.Fonts->AddFontFromFileTTF(FONT_AWESOME_6_FREE_SOLID_900, iconSize * uiScale, &config, icons_ranges);

	// Large icons are rasterized at their display size instead of scaling the small font up.
	ImFontConfig largeConfig;
	largeConfig.OversampleH = 2;
	largeConfig.OversampleV = 2;
	g_largeIconFont = io.Fonts->AddFontFromFileTTF(FONT_AWESOME_6_FREE_SOLID_900, 44.0f * uiScale, &largeConfig, icons_ranges);

	// Code fonts for the script editor (each with the icons merged in)
	ImFontConfig codeConfig;
	codeConfig.OversampleH = 4;
	codeConfig.OversampleV = 4;
	g_monoFont = io.Fonts->AddFontFromFileTTF(FREE_FONTS_DROID_SANS_MONO, 14.0f * uiScale, &codeConfig);
	codeConfig.MergeMode = true;
	io.Fonts->AddFontFromFileTTF(FONT_AWESOME_6_FREE_SOLID_900, iconSize * uiScale, &codeConfig, icons_ranges);
	codeConfig.MergeMode = false;
	g_boldFont = io.Fonts->AddFontFromFileTTF(FREE_FONTS_DROID_SANS_BOLD, fontSize * uiScale, &codeConfig);
	codeConfig.MergeMode = true;
	io.Fonts->AddFontFromFileTTF(FONT_AWESOME_6_FREE_SOLID_900, iconSize * uiScale, &codeConfig, icons_ranges);

	InspectorView::Initialize();
	ScriptView::Initialize();
}

ImFont* Toolbar::GetLargeIconFont()
{
	return g_largeIconFont ? g_largeIconFont : ImGui::GetFont();
}

void Toolbar::Shutdown()
{
	ImPlot::DestroyContext();

	InspectorView::Shutdown();
	ScriptView::Shutdown();
	Packager::Shutdown();

	Data::SetFloat("Toolbar UI Scale", ui_scale, DataTarget::EDITOR);

	Data::SetBool("Toolbar Show GameObjects", show_gameobjects, DataTarget::EDITOR);
	Data::SetBool("Toolbar Show Scene", show_scene, DataTarget::EDITOR);
	Data::SetBool("Toolbar Show Inspector", show_inspector, DataTarget::EDITOR);
	Data::SetBool("Toolbar Show Assets", show_assets, DataTarget::EDITOR);
	Data::SetBool("Toolbar Show Console", show_console, DataTarget::EDITOR);
	Data::SetBool("Toolbar Show Data", show_data, DataTarget::EDITOR);
	Data::SetBool("Toolbar Show Profiler", show_profiler, DataTarget::EDITOR);
	Data::SetBool("Toolbar Show Script", show_script, DataTarget::EDITOR);
	Data::SetBool("Toolbar Show Debugger", show_debug, DataTarget::EDITOR);

	Data::SetBool("Toolbar Theme", theme, DataTarget::EDITOR);
}

void Toolbar::Present()
{
	PROFILE_FUNCTION();

	//ImGui::BeginDisabled(AssetsView::IsImporting());

	//ImGui::ShowDemoWindow();

	ok_timer -= Time::GetDeltaTime();
	ImVec2 topPanelSize;

	// While the debugger holds the game, F5 continues it (ScriptView handles that)
	if (ImGui::IsKeyPressed(ImGuiKey_F5, false) && !ScriptDebug::IsPaused())
		TogglePlay();

	const u32 pauseCount = ScriptDebug::PauseCount();
	ScriptView::Update(show_script, show_debug);
	static u32 seenPause = 0;
	if (pauseCount != seenPause)
	{
		seenPause = pauseCount;
		if (ScriptDebug::IsPaused())
			Window::SetCursorMode(CursorMode::NORMAL);
	}

	//if (Script::HasError() || show_data || show_profiler || show_scene || show_entity || show_assets
	//	|| (ImGui::IsMousePosValid() && ImGui::GetMousePos().y < 100.0f))
	if ((!IsPlaying() || IsPaused()) || (IsPlaying() && ImGui::IsMousePosValid() && ImGui::GetMousePos().y < 100.0f))
	{	
		if (ImGui::BeginMainMenuBar())
		{
			topPanelSize = ImGui::GetWindowSize();

			if (ImGui::BeginMenu("File"))
			{
				if (ImGui::MenuItem("New", "CTRL+N")) {}
				if (ImGui::MenuItem("Open", "CTRL+O"))
				{
					const String& scene = Data::GetString("Current Scene", "", DataTarget::EDITOR);

					Runtime::Reload();
					Scene::Load(scene);
				}
				if (ImGui::MenuItem("Save", "CTRL+S"))
				{
					const String& scene = Data::GetString("Current Scene", "", DataTarget::EDITOR);
					Scene::Save(scene);
				}
				ImGui::Separator();
				if (ImGui::MenuItem(ICON_FA_BOX "  Package Game..."))
				{
					show_package = true;
				}
				ImGui::Separator();
				if (ImGui::MenuItem("Exit"))
				{
					Runtime::Close();
				}

				ImGui::EndMenu();
			}
			if (ImGui::BeginMenu("Edit"))
			{
				if (ImGui::MenuItem("Undo", "CTRL+Z")) {}
				if (ImGui::MenuItem("Redo", "CTRL+Y", false, false)) {}  // Disabled item
				ImGui::Separator();
				if (ImGui::MenuItem("Cut", "CTRL+X")) {}
				if (ImGui::MenuItem("Copy", "CTRL+C")) {}
				if (ImGui::MenuItem("Paste", "CTRL+V")) {}

				ImGui::EndMenu();
			}
			ImGui::EndMainMenuBar();
		}

		bool true_that = true;

		ImGuiViewport* viewport = ImGui::GetMainViewport();
		ImGui::SetNextWindowViewport(viewport->ID);
		ImGui::SetNextWindowPos(ImVec2(0, topPanelSize.y));
		ImGui::SetNextWindowSize(ImVec2(viewport->Size.x, -1));

		ImGui::Begin("##ApplicationToolbar", &true_that,
			ImGuiWindowFlags_NoDecoration |
			ImGuiWindowFlags_NoMove |
			ImGuiWindowFlags_NoSavedSettings |
			ImGuiWindowFlags_NoScrollWithMouse |
			ImGuiWindowFlags_NoDocking);

		topPanelSize.y = ImGui::GetWindowSize().y;
		
		ImGuiStyle& style = ImGui::GetStyle();
		ImGui::PushStyleColor(ImGuiCol_Button, style.Colors[ImGuiCol_WindowBg]);

		ImGui::SameLine();
		if (ImGui::Button(ICON_FA_ADJUST))
		{
			theme = !theme;
			SelectTheme();
		}
		Tooltip("Theme");

		ImGui::SameLine();
		ImGui::Separator();

		ImGui::SameLine();
		ImGui::AlignTextToFramePadding();
		ImGui::TextDisabled("bx v%s", BX_VERSION_STR);
		Tooltip("Engine version");

		ImGui::SameLine();
		ImGui::Separator();

		ImGui::SameLine();
		if (ImGui::Button(ICON_FA_CHART_PIE))
		{
			show_profiler = !show_profiler;
		}
		Tooltip("Profiler");

		ImGui::SameLine();
		if (ImGui::Button(ICON_FA_SLIDERS_H))
		{
			show_data = !show_data;
		}
		Tooltip("Settings");

		ImGui::SameLine();
		if (ImGui::Button(ICON_FA_CODE))
		{
			show_script = !show_script;
		}
		Tooltip("Script editor");

		ImGui::SameLine();
		if (ImGui::Button(ICON_FA_BUG))
		{
			show_debug = !show_debug;
		}
		Tooltip("Debugger");

		ImGui::SameLine();
		if (ImGui::Button(ICON_FA_TERMINAL))
		{
			show_console = !show_console;
		}
		Tooltip("Console");

		ImGui::SameLine();
		ImGui::Separator();

		ImGui::SameLine();
		if (ImGui::Button(ICON_FA_LIST))
		{
			show_scene = !show_scene;
		}
		Tooltip("Scene");

		ImGui::SameLine();
		if (ImGui::Button(ICON_FA_EDIT))
		{
			show_inspector = !show_inspector;
		}
		Tooltip("Inspector");

		ImGui::SameLine();
		if (ImGui::Button(ICON_FA_IMAGES))
		{
			show_assets = !show_assets;
		}
		Tooltip("Assets");

		ImGui::SameLine();
		if (ImGui::Button(ICON_FA_ID_BADGE))
		{
			show_gameobjects = !show_gameobjects;
		}
		Tooltip("GameObjects");

		ImGui::SameLine();
		ImGui::Separator();

		ImGui::SameLine();
		if (ImGui::Button(ICON_FA_SYNC_ALT))
		{
			const String& scene = Data::GetString("Current Scene", "", DataTarget::EDITOR);

			Runtime::Reload();
			Scene::Load(scene);
		}
		Tooltip("Reload");

		ImGui::SameLine();
		ImGui::PushStyleColor(ImGuiCol_Button, style.Colors[playing ? ImGuiCol_ButtonActive : ImGuiCol_WindowBg]);
		if (ImGui::Button(playing ? ICON_FA_STOP : ICON_FA_PLAY))
			TogglePlay();
		ImGui::PopStyleColor();
		Tooltip(playing ? "Stop (F5)" : "Play (F5)");

		ImGui::BeginDisabled(!playing);
		ImGui::SameLine();
		ImGui::PushStyleColor(ImGuiCol_Button, style.Colors[paused ? ImGuiCol_ButtonActive : ImGuiCol_WindowBg]);
		if (ImGui::Button(ICON_FA_PAUSE))
			paused = !paused;
		ImGui::PopStyleColor();
		Tooltip("Pause");

		ImGui::SameLine();
		if (ImGui::Button(ICON_FA_STEP_FORWARD))
			next_frame = true;
		Tooltip("Next frame");
		ImGui::EndDisabled();

		ImGui::SameLine();
		ImGui::Separator();

		ImGui::SameLine();
		if (ok_timer > 0.0f)
		{
			ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.1f, 1.0f, 0.1f, 1.0f));
			if (ImGui::Button(ICON_FA_CHECK_CIRCLE))
				ok_timer = 0.0f;

			ImGui::PopStyleColor(1);
			Tooltip("Reload Complete");
		}

		ImGui::SameLine();
		if (Script::HasError())
		{
			paused = true;
			ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.1f, 0.1f, 1.0f));
			if (ImGui::Button(ICON_FA_TIMES_CIRCLE))
			{
				Script::ClearError();
				paused = false;
			}
			Tooltip("Script Error! Check output.");
			ImGui::PopStyleColor(1);
		}

		//if (xs::data::has_chages()) {
		//	ImGui::SameLine();
		//	ImGui::PushStyleColor(ImGuiCol_Text, 0xFFFF5FB9);
		//	if (ImGui::Button(ICON_FA_EXCLAMATION_TRIANGLE)) {
		//		show_data = true;
		//	}
		//	ImGui::PopStyleColor();
		//	Tooltip("Data has unsaved changes");
		//}

		ImGui::PopStyleColor();
		ImGui::End();
	}

	if (!IsPlaying() || IsPaused())
	{
		// Setup Dockspace
		ImGuiWindowFlags windowFlags = ImGuiWindowFlags_MenuBar | ImGuiWindowFlags_NoDocking;
		ImGuiViewport* viewport = ImGui::GetMainViewport();
		ImGui::SetNextWindowPos(ImVec2(viewport->Pos.x, viewport->Pos.y + topPanelSize.y));
		ImGui::SetNextWindowSize(ImVec2(viewport->Size.x, viewport->Size.y - topPanelSize.y));
		ImGui::SetNextWindowViewport(viewport->ID);
		windowFlags |= ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove;
		windowFlags |= ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus;

		ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
		ImGui::Begin("##DockSpace", nullptr, windowFlags);
		ImGui::PopStyleVar(2);

		// Dockspace
		ImGuiID dockspaceId = ImGui::GetID("##DockSpaceID");
		ImGui::DockSpace(dockspaceId, ImVec2(0.0f, 0.0f), ImGuiDockNodeFlags_None);

		if (show_data)
		{
			DataView::Present(show_data);
		}

		if (show_profiler)
		{
			ProfilerView::Present(show_profiler);
		}

		if (show_inspector)
		{
			InspectorView::Present(show_inspector);
		}

		if (show_assets)
		{
			AssetsView::Present(show_assets);
		}

		if (show_gameobjects)
		{
			GameObjectView::Present(show_gameobjects);
		}

		if (show_console)
		{
			ConsoleView::Present(show_console);
		}

		//if (show_settings)
		//{
		//	SettingsView::Inspect(show_settings);
		//}

		if (show_scene)
		{
			SceneView::Present(show_scene);
		}

		if (show_script)
		{
			ScriptView::Present(show_script);
		}

		if (show_package)
		{
			PackageView::Present(show_package);
		}

		if (show_debug)
		{
			ScriptView::PresentDebugger(show_debug);
		}

		ImGui::End();
	}
	else
	{
		if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::IsAnyItemHovered())
		{
			Window::SetCursorMode(CursorMode::HIDDEN);
		}
		
		if (ImGui::IsKeyDown(ImGuiKey_LeftShift) && ImGui::IsKeyPressed(ImGuiKey_F1))
		{
			Window::SetCursorMode(CursorMode::NORMAL);
		}
	}

	//ImGui::EndDisabled();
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
