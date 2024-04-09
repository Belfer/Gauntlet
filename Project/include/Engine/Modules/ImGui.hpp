#pragma once

class ImGuiImpl
{
public:
	static bool Initialize(void* pWindow);
	static void Shutdown();

	static void NewFrame();
	static void EndFrame();
};