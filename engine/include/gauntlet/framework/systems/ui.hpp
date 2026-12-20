#pragma once

#include <gauntlet/engine/core/math.hpp>
#include <gauntlet/engine/containers/string.hpp>

// Immediate-mode 2D overlay for in-game UI (HUD, health bars, menus).
// Scripts submit rectangles and text every frame; the renderer draws them on top of
// the scene. Coordinates are on a virtual canvas that is always 720 units tall, with
// the origin in the top-left corner, so layouts scale with the window.
class UI
{
public:
	static constexpr f32 CANVAS_HEIGHT = 720.0f;

	static f32 GetWidth();
	static f32 GetHeight();

	static void Rect(f32 x, f32 y, f32 w, f32 h, const Vec4& color);

	// align: 0 = left, 1 = centre, 2 = right of x. Text gets a soft drop shadow.
	static void Text(const String& text, f32 x, f32 y, f32 size, const Vec4& color, i32 align);
	static f32 TextWidth(const String& text, f32 size);

	// Projects a world position with the game camera onto the canvas.
	// z is the view depth: negative when the point is behind the camera.
	static Vec3 WorldToScreen(const Vec3& position);

private:
	friend class Renderer;

	static void Initialize();
	static void Shutdown();

	static void SetCamera(const Mat4& viewProj, f32 viewportWidth, f32 viewportHeight);
	static void Render();
	static void Clear();
};
