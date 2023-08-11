#pragma once

namespace Engine
{
	class Screen
	{
	public:
		static int GetWidth();
		static int GetHeight();

		static void SetWidth(int width);
		static void SetHeight(int height);
	};

	class Window
	{
	public:
		static void GetSize(int* width, int* height);
		
	private:
		friend class Application;

		static bool Create();
		static void Destroy();

		static void* GetDevicePtr();

		static bool IsOpen();
		static void PollEvents();
		static void Display();
	};
}