#include "gauntlet/engine/modules/window.hpp"

#include "gauntlet/engine/core/macros.hpp"
#include "gauntlet/engine/core/data.hpp"
#include "gauntlet/engine/core/profiler.hpp"
#include "gauntlet/engine/core/file.hpp"
#include "gauntlet/engine/core/input.hpp"

#include "../app_icon.hpp"

#include <SDL.h>
#include <backends/imgui_impl_sdl2.h>
#include <imgui.h>

#include <stdlib.h>
#include <stdio.h>

static SDL_Window* g_window = nullptr;
static SDL_GLContext g_context = nullptr;
static bool g_open = false;
static bool (*g_closeGuard)() = nullptr;

// While the cursor is DISABLED (relative mode) SDL keeps reporting a cursor clamped to the
// window, so ImGui gets a position that keeps moving with the mouse instead.
static bool g_relative = false;
static float g_virtualMouse[2] = { 0.0f, 0.0f };

void Window::SetCloseGuard(bool (*guard)())
{
	g_closeGuard = guard;
}

bool Window::IsOpen()
{
	return g_open;
}

void Window::GetSize(int* width, int* height)
{
	SDL_GL_GetDrawableSize(g_window, width, height);
}

void Window::SetVSync(bool on)
{
	if (g_context)
		SDL_GL_SetSwapInterval(on ? 1 : 0);
}

void Window::SetFullscreen(bool on)
{
#ifdef GAUNTLET_EDITOR_BUILD
	(void)on; // the editor owns the window; the game plays in its Game panel
#else
	if (g_window && on != IsFullscreen())
		SDL_SetWindowFullscreen(g_window, on ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
#endif
}

bool Window::IsFullscreen()
{
	return g_window && (SDL_GetWindowFlags(g_window) & SDL_WINDOW_FULLSCREEN) != 0;
}

void Window::SetMouseRect(int x, int y, int width, int height)
{
#if SDL_VERSION_ATLEAST(2, 0, 18)
	const SDL_Rect rect = { x, y, width, height };
	if (g_window)
		SDL_SetWindowMouseRect(g_window, &rect);
#else
	(void)x; (void)y; (void)width; (void)height;
#endif
}

void Window::ClearMouseRect()
{
#if SDL_VERSION_ATLEAST(2, 0, 18)
	if (g_window)
		SDL_SetWindowMouseRect(g_window, nullptr);
#endif
}

void Window::SetCursorMode(CursorMode mode)
{
	const bool relative = mode == CursorMode::DISABLED;
	if (relative && !g_relative)
	{
		const ImVec2 pos = ImGui::GetCurrentContext() ? ImGui::GetIO().MousePos : ImVec2(0, 0);
		g_virtualMouse[0] = pos.x;
		g_virtualMouse[1] = pos.y;
	}
	g_relative = relative;

	SDL_SetRelativeMouseMode(relative ? SDL_TRUE : SDL_FALSE);
	SDL_SetWindowGrab(g_window, mode == CursorMode::CAPTURED ? SDL_TRUE : SDL_FALSE);
	SDL_ShowCursor(mode == CursorMode::NORMAL || mode == CursorMode::CAPTURED ? SDL_ENABLE : SDL_DISABLE);
}

bool Window::Create()
{
#ifdef __arm__
	if (putenv((char*)"DISPLAY=:0"))
	{
		GAUNTLET_LOGE("Failed to set DISPLAY environment variable!");
		return false;
	}
#endif

	// Draw at the monitor's real resolution; the UI scales itself by the DPI (ImGuiImpl).
#ifdef SDL_HINT_WINDOWS_DPI_AWARENESS // SDL 2.24+; Linux distributions may ship an older SDL2
	SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2");
#endif
	SDL_SetHint(SDL_HINT_VIDEO_HIGHDPI_DISABLED, "0");
	SDL_SetHint(SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH, "1");
	if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER | SDL_INIT_EVENTS) != 0)
	{
		GAUNTLET_LOGE("Failed to initialize SDL: {}", SDL_GetError());
		return false;
	}

	// The project sets the title and default size; the user's last size wins.
#ifdef GAUNTLET_EDITOR_BUILD
	// No project yet: the start screen, a smaller window.
	const bool startScreen = File::GetProjectFile().empty();
	const String title = startScreen ? String("Gauntlet Editor")
		: Data::GetString("Title", "Gauntlet", DataTarget::GAME) + " - Gauntlet Editor";
#else
	const bool startScreen = false;
	const String& title = Data::GetString("Title", "Gauntlet", DataTarget::GAME);
#endif
	int width = Data::GetInt("Width", Data::GetInt("Window Width", 1280, DataTarget::GAME), DataTarget::SYSTEM);
	int height = Data::GetInt("Height", Data::GetInt("Window Height", 720, DataTarget::GAME), DataTarget::SYSTEM);
	// Declared after reading them: the player's size starts out as the project's.
	Data::Declare<String>("Title", "Gauntlet", DataTarget::GAME, "The game's name: the window title, and, without its spaces, the packaged executable and the save folder (%APPDATA%/<Title>).");
	Data::Declare<int>("Window Width", 1280, DataTarget::GAME, "The window's width the first time the game runs. After that it opens at the player's last size.");
	Data::Declare<int>("Window Height", 720, DataTarget::GAME, "The window's height the first time the game runs. After that it opens at the player's last size.");
	Data::Declare<int>("Width", width, DataTarget::SYSTEM, "The window's width when it was last closed.");
	Data::Declare<int>("Height", height, DataTarget::SYSTEM, "The window's height when it was last closed.");
	if (startScreen)
	{
		width = 960;
		height = 600;
	}

	// GAUNTLET_WINDOW=x,y,width,height places the window (the editor's extra Play windows).
	int x = SDL_WINDOWPOS_CENTERED, y = SDL_WINDOWPOS_CENTERED;
	const char* place = getenv("GAUNTLET_WINDOW");
	int px, py, pw, ph;
	const bool placed = place && sscanf(place, "%d,%d,%d,%d", &px, &py, &pw, &ph) == 4 && pw > 0 && ph > 0;
	if (placed)
	{
		x = px;
		y = py;
		width = pw;
		height = ph;
	}

	Uint32 flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI;
	if (!startScreen && !placed)
		flags |= SDL_WINDOW_MAXIMIZED;
#if defined __arm__
	// On the Pi the game owns the display.
	flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
#endif

	SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
	SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
	SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
	SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
#if defined GAUNTLET_DEBUG_BUILD || defined GAUNTLET_EDITOR_BUILD
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_DEBUG_FLAG);
#endif

	// The newest OpenGL ES the driver gives us: 3.2, then 3.1, then 3.0. The renderer
	// checks the version and extensions it got and falls back where a feature is missing.
	// GAUNTLET_GLES=3.0 (or 3.1) doesn't ask for anything newer.
	static const int s_versions[][2] = { { 3, 2 }, { 3, 1 }, { 3, 0 } };
	const char* cap = getenv("GAUNTLET_GLES");
	for (const auto& version : s_versions)
	{
		int major = 3, minor = 2;
		if (cap && sscanf(cap, "%d.%d", &major, &minor) == 2 && version[0] * 10 + version[1] > major * 10 + minor)
			continue;

		SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, version[0]);
		SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, version[1]);
		g_window = SDL_CreateWindow(title.c_str(), x, y, width, height, flags);
		if (g_window)
		{
			g_context = SDL_GL_CreateContext(g_window);
			if (g_context)
				break;
			SDL_DestroyWindow(g_window);
			g_window = nullptr;
		}
		GAUNTLET_LOGW("No OpenGL ES {}.{} context: {}", version[0], version[1], SDL_GetError());
	}

	if (!g_window)
	{
		GAUNTLET_LOGE("Failed to create a window with OpenGL ES 3.0 or newer!");
		SDL_Quit();
		return false;
	}

	if (SDL_Surface* icon = SDL_CreateRGBSurfaceWithFormatFrom((void*)APP_ICON_PIXELS, APP_ICON_SIZE, APP_ICON_SIZE, 32, APP_ICON_SIZE * 4, SDL_PIXELFORMAT_RGBA32))
	{
		SDL_SetWindowIcon(g_window, icon);
		SDL_FreeSurface(icon);
	}

	SDL_GL_MakeCurrent(g_window, g_context);
	SDL_GL_SetSwapInterval(1);

	SDL_GetWindowSize(g_window, &width, &height);
	Screen::SetWidth(width);
	Screen::SetHeight(height);

	g_open = true;
	return true;
}

void Window::Destroy()
{
	if (g_context)
		SDL_GL_DeleteContext(g_context);
	if (g_window)
		SDL_DestroyWindow(g_window);
	g_context = nullptr;
	g_window = nullptr;
	SDL_Quit();
}

void* Window::GetDevicePtr()
{
	return (void*)g_window;
}

void* Window::GetContextPtr()
{
	return (void*)g_context;
}

void Window::PollEvents()
{
	PROFILE_FUNCTION_IN(ProfileCategory::INPUT);

	const bool hasImGui = ImGui::GetCurrentContext() != nullptr;
	SDL_Event event;
	while (SDL_PollEvent(&event))
	{
		Input::HandleEvent(&event);

		if (hasImGui)
		{
			if (g_relative && event.type == SDL_MOUSEMOTION)
			{
				g_virtualMouse[0] += (float)event.motion.xrel;
				g_virtualMouse[1] += (float)event.motion.yrel;
				ImGui::GetIO().AddMousePosEvent(g_virtualMouse[0], g_virtualMouse[1]);
			}
			else
			{
				ImGui_ImplSDL2_ProcessEvent(&event);
			}
		}

		switch (event.type)
		{
		case SDL_QUIT:
			if (!g_closeGuard || g_closeGuard())
				g_open = false;
			break;
		case SDL_WINDOWEVENT:
			if (event.window.event == SDL_WINDOWEVENT_CLOSE && event.window.windowID == SDL_GetWindowID(g_window))
			{
				if (!g_closeGuard || g_closeGuard())
					g_open = false;
			}
			else if (event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED)
			{
				Screen::SetWidth(event.window.data1);
				Screen::SetHeight(event.window.data2);
			}
			break;
		default:
			break;
		}
	}
}

void Window::Display()
{
	PROFILE_FUNCTION_IN(ProfileCategory::PRESENT);

	SDL_GL_SwapWindow(g_window);
}
