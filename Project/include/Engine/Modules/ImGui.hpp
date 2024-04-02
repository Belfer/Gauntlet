#pragma once

class ImGuiImpl
{
public:
	static bool Initialize();
	static void Shutdown();

	static void NewFrame();
	static void EndFrame();
};