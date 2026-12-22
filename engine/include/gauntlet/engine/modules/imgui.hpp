#pragma once

class ImGuiImpl
{
public:
	static bool Initialize(void* device);
	static void Shutdown();

	static void NewFrame();
	static void EndFrame();

	// The monitor's scale (1 at 96 DPI, 1.5 at 144 DPI...): fonts and sizes are multiplied by it.
	static float GetDpiScale();
	// Scales the current style's sizes and fonts by the DPI scale. Call after setting a style.
	static void ApplyDpiScale();
};