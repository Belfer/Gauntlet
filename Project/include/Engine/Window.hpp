#pragma once

namespace Engine
{
	class Window
	{
	public:
		static void GetSize(int* width, int* height);
		
	private:
		friend class Application;
		friend class Graphics;

		static bool Create();
		static void Destroy();

		static void* GetWindowPtr();
		static void* GetLoadProc();

		static bool IsOpen();
		static void PollEvents();
		static void Display();
	};
}