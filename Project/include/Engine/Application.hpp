#pragma once

namespace Editor { class Application; }

namespace Engine
{
	class Application
	{
	public:
		static int Run(int argc, char** argv);

	private:
		friend class Editor::Application;

		static bool Initialize();
		static void Reload();
		static void Shutdown();

		static bool IsRunning();
		static void Close();

		static void PollEvents();
		static void Update();
		static void Render();
		static void Display();
	};
}