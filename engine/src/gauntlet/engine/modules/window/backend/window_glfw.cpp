#include "gauntlet/engine/modules/window.hpp"

#include "gauntlet/engine/core/macros.hpp"
#include "gauntlet/engine/core/data.hpp"
#include "gauntlet/engine/core/profiler.hpp"
#include "gauntlet/engine/core/file.hpp"

#include "../app_icon.hpp"

#include <GLFW/glfw3.h>
#include <stdlib.h>
#include <stdio.h>

static GLFWwindow* pWindow = nullptr;

bool Window::IsOpen()
{
	return !glfwWindowShouldClose(pWindow);
}

void Window::GetSize(int* width, int* height)
{
	glfwGetFramebufferSize(pWindow, width, height);
}

void Window::SetCursorMode(CursorMode mode)
{
	switch (mode)
	{
	case CursorMode::NORMAL:
		glfwSetInputMode(pWindow, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
		break;
	case CursorMode::HIDDEN:
		glfwSetInputMode(pWindow, GLFW_CURSOR, GLFW_CURSOR_HIDDEN);
		break;
	case CursorMode::DISABLED:
		glfwSetInputMode(pWindow, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
		break;
	case CursorMode::CAPTURED:
		glfwSetInputMode(pWindow, GLFW_CURSOR, GLFW_CURSOR_CAPTURED);
		break;
	default:
		glfwSetInputMode(pWindow, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
	}
}

static void glfw_error_callback(int i, const char* c)
{
	GAUNTLET_LOGE("GLFW ({}) {}", i, c);
}

static void glfw_window_size_callback(GLFWwindow* window, int width, int height)
{
	Screen::SetWidth(width);
	Screen::SetHeight(height);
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

	glfwSetErrorCallback(glfw_error_callback);
	if (!glfwInit())
	{
		GAUNTLET_LOGE("Failed to initialize GLFW!");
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
	Data::Declare<String>("Title", "Gauntlet", DataTarget::GAME, "The game's name: the window title, the packaged executable and the save folder (%APPDATA%/<Title>).");
	Data::Declare<int>("Window Width", 1280, DataTarget::GAME, "The window's width the first time the game runs. After that it opens at the player's last size.");
	Data::Declare<int>("Window Height", 720, DataTarget::GAME, "The window's height the first time the game runs. After that it opens at the player's last size.");
	Data::Declare<int>("Width", width, DataTarget::SYSTEM, "The window's width when it was last closed.");
	Data::Declare<int>("Height", height, DataTarget::SYSTEM, "The window's height when it was last closed.");
	if (startScreen)
	{
		width = 960;
		height = 600;
	}

	GLFWmonitor* pMonitor = nullptr;

	glfwWindowHint(GLFW_CLIENT_API, GLFW_OPENGL_ES_API);
#if defined GAUNTLET_DEBUG_BUILD || defined GAUNTLET_EDITOR_BUILD
	glfwWindowHint(GLFW_OPENGL_DEBUG_CONTEXT, GLFW_TRUE);
#endif
	glfwWindowHint(GLFW_SAMPLES, 4);
	glfwWindowHint(GLFW_MAXIMIZED, startScreen ? GLFW_FALSE : GLFW_TRUE);

#if defined __arm__
	// On the Pi the game owns the display.
	pMonitor = glfwGetPrimaryMonitor();
	const GLFWvidmode* pMode = glfwGetVideoMode(pMonitor);
	width = pMode->width;
	height = pMode->height;
	glfwWindowHint(GLFW_RED_BITS, pMode->redBits);
	glfwWindowHint(GLFW_GREEN_BITS, pMode->greenBits);
	glfwWindowHint(GLFW_BLUE_BITS, pMode->blueBits);
	glfwWindowHint(GLFW_REFRESH_RATE, pMode->refreshRate);
#endif

	// The newest OpenGL ES the driver gives us: 3.2, then 3.1, then 3.0. The renderer
	// checks the version and extensions it got and falls back where a feature is missing.
	static const int s_versions[][2] = { { 3, 2 }, { 3, 1 }, { 3, 0 } };
	const char* cap = getenv("GAUNTLET_GLES"); // e.g. 3.0: don't ask for anything newer
	for (const auto& version : s_versions)
	{
		int major = 3, minor = 2;
		if (cap && sscanf(cap, "%d.%d", &major, &minor) == 2 && version[0] * 10 + version[1] > major * 10 + minor)
			continue;
		glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, version[0]);
		glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, version[1]);
		pWindow = glfwCreateWindow(width, height, title.c_str(), pMonitor, NULL);
		if (pWindow != NULL)
			break;
		GAUNTLET_LOGW("No OpenGL ES {}.{} context", version[0], version[1]);
	}


	if (pWindow == NULL)
	{
		GAUNTLET_LOGE("Failed to create a window with OpenGL ES 3.0 or newer!");
		glfwTerminate();
		return false;
	}

	GLFWimage icon{ APP_ICON_SIZE, APP_ICON_SIZE, (unsigned char*)APP_ICON_PIXELS };
	glfwSetWindowIcon(pWindow, 1, &icon);

	glfwGetWindowSize(pWindow, &width, &height);
	Screen::SetWidth(width);
	Screen::SetHeight(height);

	glfwSetWindowSizeCallback(pWindow, glfw_window_size_callback);

	glfwMakeContextCurrent(pWindow);
	glfwSwapInterval(1);

	return true;
}

void Window::Destroy()
{
	glfwDestroyWindow(pWindow);
	glfwTerminate();
}

void* Window::GetDevicePtr()
{
	return (void*)pWindow;
}

void Window::PollEvents()
{
	PROFILE_FUNCTION_IN(ProfileCategory::INPUT);
	glfwPollEvents();
}

void Window::Display()
{
	PROFILE_FUNCTION_IN(ProfileCategory::PRESENT);

	glfwSwapBuffers(pWindow);
}