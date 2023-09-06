#include "Engine/Runtime.hpp"
#include "Engine/Application.hpp"
#include "Engine/Log.hpp"
#include "Engine/Time.hpp"
#include "Engine/Data.hpp"
#include "Engine/Profiler.hpp"
#include "Engine/File.hpp"
#include "Engine/Script.hpp"
#include "Engine/Window.hpp"
#include "Engine/Version.hpp"
#include "Engine/Input.hpp"
#include "Engine/Graphics.hpp"
#include "Engine/Module.hpp"
#include "Engine/Ecs.hpp"
#include "Framework/Systems/Renderer.hpp"

#include "Editor/Toolbar.hpp"
#include "Editor/ProfilerView.hpp"
#include "Editor/DataView.hpp"
#include "Editor/SceneView.hpp"
#include "Editor/InspectorView.hpp"
#include "Editor/AssetsView.hpp"
#include "Editor/SettingsView.hpp"

#include <imgui.h>
#include <imgui_internal.h>
#include <implot.h>
#include <IconsFontAwesome5.h>

#include <cstdlib>

using namespace Engine;
using namespace Editor;

static void Initialize();
static void Shutdown();

int Runtime::Launch(int argc, char** argv)
{
	if (!Application::Initialize())
		return EXIT_FAILURE;

	Initialize();

	while (Application::IsRunning())
	{
		Application::PollEvents();

		if (!AssetsView::IsImporting())
		{
			if (Toolbar::IsPlaying() && !Toolbar::IsPaused())
				Application::Update();
		}

		Application::Render();
		
		AssetsView::Import();
		Toolbar::Inspect();

		Application::Display();
	}

	Shutdown();
	Application::Shutdown();
	return EXIT_SUCCESS;
}

static void Initialize()
{
	ImPlot::CreateContext();

	ImGuiIO& io = ImGui::GetIO();

	const float uiScale = 1.0f;
	const float fontSize = 14.0f;
	const float iconSize = 12.0f;

	ImFontConfig config;
	config.OversampleH = 8;
	config.OversampleV = 8;
	io.Fonts->AddFontFromFileTTF(FREE_FONTS_DROID_SANS, fontSize * uiScale, &config);
	static const ImWchar icons_ranges[] = { 0xf000, 0xf3ff, 0 }; // will not be copied by AddFont* so keep in scope.
	config.MergeMode = true;
	config.OversampleH = 8;
	config.OversampleV = 8;
	io.Fonts->AddFontFromFileTTF(FONT_AWESOME_6_FREE_SOLID_900, iconSize * uiScale, &config, icons_ranges);

	Toolbar::Initialize();
	AssetsView::Initialize();
}

static void Shutdown()
{
	ImPlot::DestroyContext();
}