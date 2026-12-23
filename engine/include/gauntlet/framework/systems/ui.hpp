#pragma once

#include <gauntlet/engine/core/math.hpp>
#include <gauntlet/engine/containers/string.hpp>
#include <gauntlet/engine/containers/list.hpp>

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

	// Icon fonts (button prompts and the like): registers the glyphs of a TrueType font to bake
	// into the UI atlas and returns the font's number. Calling it again for the same font adds
	// glyphs and returns the same number. The atlas is rebuilt on each call, so register icons
	// at start-up, not in the middle of drawing a frame. -1 if the font can't be read.
	static i32 IconFont(const String& path, const List<i32>& codepoints);
	// One registered glyph, centred on (x, y), size units tall (its width keeps the glyph's shape).
	static void Icon(i32 font, i32 codepoint, f32 x, f32 y, f32 size, const Vec4& color);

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
