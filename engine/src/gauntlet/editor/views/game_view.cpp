#include "gauntlet/editor/views/game_view.hpp"
#include <gauntlet/engine/core/profiler.hpp>

#include <gauntlet/engine/core/input.hpp>
#include <gauntlet/engine/core/math.hpp>
#include <gauntlet/engine/modules/window.hpp>
#include <gauntlet/engine/modules/graphics.hpp>
#include <gauntlet/engine/modules/graphics/backend/graphics_opengl.hpp>
#include <gauntlet/framework/systems/renderer.hpp>

#include <imgui.h>
#include <imgui_internal.h>
#include <IconsFontAwesome5.h>

static GraphicsHandle g_color = INVALID_GRAPHICS_HANDLE;
static GraphicsHandle g_depth = INVALID_GRAPHICS_HANDLE;
static u32 g_width = 0;
static u32 g_height = 0;
static bool g_focusRequest = false;
static bool g_hasFrame = false; // the target holds a frame of the current play session
static bool g_maximized = false;

static void DestroyTargets()
{
	if (g_color != INVALID_GRAPHICS_HANDLE)
		Graphics::DestroyTexture(g_color);
	if (g_depth != INVALID_GRAPHICS_HANDLE)
		Graphics::DestroyTexture(g_depth);
	g_color = g_depth = INVALID_GRAPHICS_HANDLE;
	g_width = g_height = 0;
}

// Sizes the game's output to the area it is shown in. The game renders before the editor UI,
// so a new size is used from the next frame.
static void Resize(u32 width, u32 height)
{
	width = Math::Max(width, 1u);
	height = Math::Max(height, 1u);
	if (width == g_width && height == g_height && g_color != INVALID_GRAPHICS_HANDLE)
		return;

	DestroyTargets();
	g_width = width;
	g_height = height;

	TextureInfo info;
	info.width = width;
	info.height = height;
	info.format = TextureFormat::RGBA8_UNORM;
	info.flags = TextureFlags::SHADER_RESOURCE | TextureFlags::RENDER_TARGET;
	g_color = Graphics::CreateTexture(info);

	info.format = TextureFormat::D24_UNORM_S8_UINT;
	info.flags = TextureFlags::DEPTH_STENCIL;
	g_depth = Graphics::CreateTexture(info);

	Renderer::SetOutput(g_color, g_depth, width, height);
	Screen::SetOverride((int)width, (int)height);
}

// Draws the game at the cursor, filling size, and routes the game's input to it.
static void DrawGame(const ImVec2& size, bool playing, bool paused, bool focused)
{
	Resize((u32)size.x, (u32)size.y);

	const ImVec2 pos = ImGui::GetCursorScreenPos();
	ImDrawList* draw = ImGui::GetWindowDrawList();

	if (playing && g_hasFrame)
		ImGui::Image((void*)(intptr_t)GraphicsOpenGL::GetTextureHandle(g_color), size, ImVec2(0, 1), ImVec2(1, 0));
	else
		ImGui::Dummy(size);

	const bool hovered = ImGui::IsItemHovered();
	const ImVec2 origin = ImGui::GetMainViewport()->Pos;
	const bool active = playing && !paused && focused;

	if (playing)
	{
		Input::SetViewport(pos.x - origin.x, pos.y - origin.y, active);
		g_hasFrame = true; // the game renders into the target from the next frame on

		// The game draws its own aim reticle
		if (active && hovered)
			ImGui::SetMouseCursor(ImGuiMouseCursor_None);
	}

	const char* hint = nullptr;
	if (!playing)
		hint = "Press Play (F5) to run the game here";
	else if (!focused && !paused)
		hint = "Click to give the game input";

	if (!playing)
		draw->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), IM_COL32(12, 12, 14, 255));

	if (hint)
	{
		const ImVec2 ts = ImGui::CalcTextSize(hint);
		const ImVec2 p(pos.x + (size.x - ts.x) * 0.5f, playing ? pos.y + size.y - ts.y - 16.0f : pos.y + (size.y - ts.y) * 0.5f);
		if (playing)
			draw->AddRectFilled(ImVec2(p.x - 10, p.y - 6), ImVec2(p.x + ts.x + 10, p.y + ts.y + 6), IM_COL32(0, 0, 0, 170), 6.0f);
		draw->AddText(p, ImGui::GetColorU32(ImGuiCol_TextDisabled), hint);
	}
}

void GameView::Shutdown()
{
	Renderer::ClearOutput();
	Screen::ClearOverride();
	Input::ClearViewport();
	DestroyTargets();
}

void GameView::OnPlay()
{
	g_focusRequest = true;
	g_hasFrame = false;
}

bool GameView::IsMaximized()
{
	return g_maximized;
}

void GameView::SetMaximized(bool maximized)
{
	g_maximized = maximized;
}

void GameView::OnStop()
{
	g_maximized = false;
	Input::ClearViewport();
	g_hasFrame = false;
}

void GameView::Present(bool& show, bool playing, bool paused)
{
	PROFILE_SECTION("Game View");
	if (g_focusRequest)
	{
		ImGui::SetNextWindowFocus();
		g_focusRequest = false;
	}

	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
	const bool open = ImGui::Begin(ICON_FA_GAMEPAD "  Game###Game", &show, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
	ImGui::PopStyleVar();

	if (open)
	{
		const bool focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
		const ImVec2 size = ImGui::GetContentRegionAvail();
		const ImVec2 start = ImGui::GetCursorScreenPos();
		DrawGame(ImVec2(Math::Max(size.x, 1.0f), Math::Max(size.y, 1.0f)), playing, paused, focused);

		// Size readout and maximize, top right
		char label[32];
		snprintf(label, sizeof(label), "%u x %u", g_width, g_height);
		const float buttonW = ImGui::GetFrameHeight();
		const float labelW = ImGui::CalcTextSize(label).x;
		ImGui::SetCursorScreenPos(ImVec2(start.x + size.x - buttonW - labelW - 18.0f, start.y + 6.0f));
		ImGui::AlignTextToFramePadding();
		ImGui::TextDisabled("%s", label);
		ImGui::SameLine();
		ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0.35f));
		if (ImGui::Button(ICON_FA_EXPAND "##maximize", ImVec2(buttonW, 0)))
			g_maximized = true;
		ImGui::PopStyleColor();
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
			ImGui::SetTooltip("Maximize (F11)");
	}
	else if (playing)
	{
		// Hidden behind another tab: the game keeps running but gets no input
		Input::SetViewport(0.0f, 0.0f, false);
	}

	ImGui::End();
}

void GameView::PresentMaximized(bool playing, bool paused)
{
	const ImGuiViewport* vp = ImGui::GetMainViewport();
	ImGui::SetNextWindowPos(vp->Pos);
	ImGui::SetNextWindowSize(vp->Size);
	ImGui::SetNextWindowViewport(vp->ID);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
	ImGui::Begin("##GameMaximized", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
	ImGui::PopStyleVar(3);

	DrawGame(vp->Size, playing, paused, true);

	ImGui::End();
}
