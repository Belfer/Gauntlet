#include "Engine/Runtime.hpp"
#include "Engine/Application.hpp"

#include "Engine/Core/Log.hpp"
#include "Engine/Core/Time.hpp"
#include "Engine/Core/Data.hpp"
#include "Engine/Core/Profiler.hpp"
#include "Engine/Core/File.hpp"
#include "Engine/Core/Version.hpp"
#include "Engine/Core/Input.hpp"
#include "Engine/Core/Module.hpp"
#include "Engine/Core/Ecs.hpp"

#include "Engine/Modules/Script.hpp"
#include "Engine/Modules/Window.hpp"
#include "Engine/Modules/Graphics.hpp"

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

static void InitializeUI();
static void ShutdownUI();

int Runtime::Run(int argc, char** argv)
{
	if (!Application::Initialize())
		return EXIT_FAILURE;

	InitializeUI();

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

	ShutdownUI();
	Application::Shutdown();
	return EXIT_SUCCESS;
}

static void InitializeUI()
{
	ImPlot::CreateContext();

	ImGuiIO& io = ImGui::GetIO();

	const float uiScale = 1.0f;
	const float fontSize = 14.0f;
	const float iconSize = 12.0f;

	//ImFontConfig config;
	//config.OversampleH = 8;
	//config.OversampleV = 8;
	//io.Fonts->AddFontFromFileTTF(FREE_FONTS_DROID_SANS, fontSize * uiScale, &config);
	//static const ImWchar icons_ranges[] = { 0xf000, 0xf3ff, 0 }; // will not be copied by AddFont* so keep in scope.
	//config.MergeMode = true;
	//config.OversampleH = 8;
	//config.OversampleV = 8;
	//io.Fonts->AddFontFromFileTTF(FONT_AWESOME_6_FREE_SOLID_900, iconSize * uiScale, &config, icons_ranges);

	Toolbar::Initialize();
	AssetsView::Initialize();
}

static void ShutdownUI()
{
	ImPlot::DestroyContext();
}