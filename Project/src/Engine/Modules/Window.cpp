#include "Engine/Modules/Window.hpp"

#include "Engine/Core/Log.hpp"
#include "Engine/Core/Data.hpp"
#include "Engine/Core/Profiler.hpp"

#include <GLFW/glfw3.h>
#include <stdlib.h>

static GLFWwindow* pWindow = nullptr;

static int screenWidth = 1;
static int screenHeight = 1;

int Screen::GetWidth()
{
	return screenWidth;
}

int Screen::GetHeight()
{
	return screenHeight;
}

void Screen::SetWidth(int width)
{
	screenWidth = width;
	Data::SetInt("Width", width, DataTarget::SYSTEM);
}

void Screen::SetHeight(int height)
{
	screenHeight = height;
	Data::SetInt("Height", height, DataTarget::SYSTEM);
}

bool Window::IsOpen()
{
	return !glfwWindowShouldClose(pWindow);
}

void Window::GetSize(int* width, int* height)
{
	glfwGetFramebufferSize(pWindow, width, height);
}

static void glfw_error_callback(int i, const char* c)
{
	Log::Error("GLFW ({}) {}", i, c);
}

static void glfw_window_size_callback(GLFWwindow* window, int width, int height)
{
	Screen::SetWidth(width);
	Screen::SetHeight(height);
}

#ifdef GRAPHICS_GL_BACKEND
static bool CreateGlWindow()
{
#ifdef __arm__
	if (putenv((char*)"DISPLAY=:0"))
	{
		Log::Error("Failed to set DISPLAY enviroment variable!");
		return false;
	}
#endif

	glfwSetErrorCallback(glfw_error_callback);
	if (!glfwInit())
	{
		Log::Error("Failed to initialize GLFW!");
		return false;
	}

	const std::string& title = Data::GetString("Title", "Title", DataTarget::SYSTEM);
	int width = Data::GetInt("Width", 800, DataTarget::SYSTEM);
	int height = Data::GetInt("Height", 600, DataTarget::SYSTEM);

#ifdef WIN32
	glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
	glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 6);
	glfwWindowHint(GLFW_CLIENT_API, GLFW_OPENGL_API);
	glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
	glfwWindowHint(GLFW_SAMPLES, 8);

#ifdef BUILD_DEBUG
	glfwWindowHint(GLFW_OPENGL_DEBUG_CONTEXT, true);
#else
	glfwWindowHint(GLFW_OPENGL_DEBUG_CONTEXT, false);
#endif

	glfwWindowHint(GLFW_MAXIMIZED, GLFW_TRUE);

	pWindow = glfwCreateWindow(width, height, title.c_str(), NULL, NULL);
#endif

#ifdef __arm__
	glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
	glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
	glfwWindowHint(GLFW_CLIENT_API, GLFW_OPENGL_ES_API);
	//glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
	//glfwWindowHint(GLFW_SAMPLES, 2);

#ifdef BUILD_DEBUG
	glfwWindowHint(GLFW_OPENGL_DEBUG_CONTEXT, true);
#else
	glfwWindowHint(GLFW_OPENGL_DEBUG_CONTEXT, false);
#endif

	GLFWmonitor* pMonitor = glfwGetPrimaryMonitor();
	const GLFWvidmode* pMode = glfwGetVideoMode(pMonitor);

	glfwWindowHint(GLFW_RED_BITS, pMode->redBits);
	glfwWindowHint(GLFW_GREEN_BITS, pMode->greenBits);
	glfwWindowHint(GLFW_BLUE_BITS, pMode->blueBits);
	glfwWindowHint(GLFW_REFRESH_RATE, pMode->refreshRate);

	pWindow = glfwCreateWindow(pMode->width, pMode->height, "Gauntlet", pMonitor, NULL);
#endif

	if (pWindow == NULL)
	{
		Log::Error("Failed to create GLFW window!");
		glfwTerminate();
		return false;
	}

	glfwGetWindowSize(pWindow, &width, &height);
	Screen::SetWidth(width);
	Screen::SetHeight(height);

	glfwSetWindowSizeCallback(pWindow, glfw_window_size_callback);

	glfwMakeContextCurrent(pWindow);
	glfwSwapInterval(1);

	return true;
}
#endif

#ifdef GRAPHICS_VK_BACKEND
static bool CreateVkWindow()
{
	glfwSetErrorCallback(glfw_error_callback);
	if (!glfwInit())
	{
		Log::Error("Failed to initialize GLFW!");
		return false;
	}

	const std::string& title = Data::GetString("Title", "Title", DataTarget::SYSTEM);
	int width = Data::GetInt("Width", 800, DataTarget::SYSTEM);
	int height = Data::GetInt("Height", 600, DataTarget::SYSTEM);

#ifdef WIN32
//	glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
//	glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 6);
//	glfwWindowHint(GLFW_CLIENT_API, GLFW_OPENGL_API);
//	glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
//	glfwWindowHint(GLFW_SAMPLES, 8);
//
//#ifdef BUILD_DEBUG
//	glfwWindowHint(GLFW_OPENGL_DEBUG_CONTEXT, true);
//#else
//	glfwWindowHint(GLFW_OPENGL_DEBUG_CONTEXT, false);
//#endif

	glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);

	glfwWindowHint(GLFW_MAXIMIZED, GLFW_TRUE);

	pWindow = glfwCreateWindow(width, height, title.c_str(), NULL, NULL);
#endif

#ifdef __arm__
//	glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
//	glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
//	glfwWindowHint(GLFW_CLIENT_API, GLFW_OPENGL_ES_API);
//	//glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
//	//glfwWindowHint(GLFW_SAMPLES, 2);
//
//#ifdef BUILD_DEBUG
//	glfwWindowHint(GLFW_OPENGL_DEBUG_CONTEXT, true);
//#else
//	glfwWindowHint(GLFW_OPENGL_DEBUG_CONTEXT, false);
//#endif

	GLFWmonitor* pMonitor = glfwGetPrimaryMonitor();
	const GLFWvidmode* pMode = glfwGetVideoMode(pMonitor);

	glfwWindowHint(GLFW_RED_BITS, pMode->redBits);
	glfwWindowHint(GLFW_GREEN_BITS, pMode->greenBits);
	glfwWindowHint(GLFW_BLUE_BITS, pMode->blueBits);
	glfwWindowHint(GLFW_REFRESH_RATE, pMode->refreshRate);

	pWindow = glfwCreateWindow(pMode->width, pMode->height, "Gauntlet", pMonitor, NULL);
#endif

	if (pWindow == NULL)
	{
		Log::Error("Failed to create GLFW window!");
		glfwTerminate();
		return false;
	}

	glfwGetWindowSize(pWindow, &width, &height);
	Screen::SetWidth(width);
	Screen::SetHeight(height);

	glfwSetWindowSizeCallback(pWindow, glfw_window_size_callback);

#ifdef GRAPHICS_GL_BACKEND
	glfwMakeContextCurrent(pWindow);
	glfwSwapInterval(1);
#endif

	return true;
}
#endif

bool Window::Create()
{
#if defined GRAPHICS_GL_BACKEND
	return CreateGlWindow();
#elif defined GRAPHICS_VK_BACKEND
	return CreateVkWindow();
#endif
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
	PROFILE_FUNCTION();
	glfwPollEvents();

	if (glfwGetKey(pWindow, GLFW_KEY_ESCAPE) == GLFW_PRESS)
		glfwSetWindowShouldClose(pWindow, true);
}

void Window::Display()
{
	PROFILE_FUNCTION();

#ifdef GRAPHICS_GL_BACKEND
	glfwSwapBuffers(pWindow);
#endif
}