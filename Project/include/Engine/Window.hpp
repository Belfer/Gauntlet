#pragma once

#include "Engine/Graphics.hpp"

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

		// TODO
		static TextureFormat GetColorBufferFormat() { return TextureFormat::UNKNOWN; }
		static TextureFormat GetDepthBufferFormat() { return TextureFormat::UNKNOWN; }
		
		static Texture2 GetCurrentBackBufferRT() { return Texture2(); }
		static Texture2 GetDepthBuffer() { return Texture2(); }
		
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