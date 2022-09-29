#include "Game/Application.hpp"

#include "Utils/Log.hpp"

#include <glad/glad.h>
#include <GLFW/glfw3.h>

namespace Gaun
{
	struct Application::Impl
	{
		GLFWwindow* pWindow = nullptr;
	};

	Application::Application()
		: m_pImpl(new Impl())
	{
	}

	Application::~Application()
	{
		delete m_pImpl;
	}

	int Application::Run(int argc, char** argv)
	{
		if (!Initialize())
			return EXIT_FAILURE;

		m_running = true;
		while (m_running && !glfwWindowShouldClose(m_pImpl->pWindow))
		{
			Update();
			Render();
		}

		Shutdown();
		return EXIT_SUCCESS;
	}

	static void glfw_error_callback(int i, const char* c);
	static void glfw_framebuffer_size_callback(GLFWwindow* window, int width, int height);
	static void glfw_process_input(GLFWwindow* window);

	bool Application::Initialize()
	{
		glfwSetErrorCallback(glfw_error_callback);
        glfwInit();
		
#ifdef WIN32
        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
        glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#endif

#ifdef __arm__
		glfwWindowHint(GLFW_CLIENT_API, GLFW_OPENGL_ES_API);
#endif

#ifdef __APPLE__
        glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
#endif

        m_pImpl->pWindow = glfwCreateWindow(800, 600, "Gauntlet", NULL, NULL);
        if (m_pImpl->pWindow == NULL)
        {
            Log::Error("Failed to create GLFW window");
            glfwTerminate();
            return false;
        }

        glfwMakeContextCurrent(m_pImpl->pWindow);
        glfwSetFramebufferSizeCallback(m_pImpl->pWindow, glfw_framebuffer_size_callback);

        if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress))
        {
            Log::Error("Failed to initialize GLAD");
            return false;
        }
	}

	void Application::Shutdown()
	{
        glfwTerminate();
	}

	void Application::Update()
	{
        glfwPollEvents();
        glfw_process_input(m_pImpl->pWindow);
	}

	void Application::Render()
	{
        glClearColor(0.2f, 0.3f, 0.3f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        glfwSwapBuffers(m_pImpl->pWindow);
	}

	void glfw_error_callback(int i, const char* c)
	{
		Log::Error(c);
	}

	void glfw_framebuffer_size_callback(GLFWwindow* window, int width, int height)
	{
		glViewport(0, 0, width, height);
	}

	void glfw_process_input(GLFWwindow* window)
	{
		if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
			glfwSetWindowShouldClose(window, true);
	}
}