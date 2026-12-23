#pragma once

#include <gauntlet/engine/core/math.hpp>
#include <gauntlet/engine/modules/graphics.hpp>
#include <gauntlet/framework/components/camera.hpp>

#include <imgui.h>

class Renderer;

// A 3D view of one asset, for the Asset Editor: its own render targets, an orbit camera and a
// studio light rig. Each frame:
//   if (vp.Begin("##id", size)) {           // lays out the image, moves the camera
//       renderer.BeginPreview(); ...add renderers...; vp.AddStudioLights(renderer); renderer.EndPreview();
//       vp.Render(renderer);                // draws it into the image
//       ...overlays with vp.Project() on vp.GetDrawList()...
//   }
//   vp.End();
// Mouse: right or Alt+left drag orbits, middle drag pans, the wheel zooms, F frames the bounds.
class PreviewViewport
{
public:
	PreviewViewport() = default;
	~PreviewViewport();
	PreviewViewport(const PreviewViewport&) = delete;
	PreviewViewport& operator=(const PreviewViewport&) = delete;

	bool Begin(const char* id, ImVec2 size);
	void Render(Renderer& renderer);
	void End();

	// What F frames, and where the camera looks the first time.
	void SetBounds(const Vec3& center, f32 radius);
	void Frame();

	// Three lights around the bounds: key, fill and back.
	void AddStudioLights(Renderer& renderer) const;

	// A world point in screen pixels (for ImGui's draw lists); false if it's behind the camera.
	bool Project(const Vec3& world, ImVec2& out) const;
	ImDrawList* GetDrawList() const { return m_drawList; }
	bool IsHovered() const { return m_hovered; }
	ImVec2 GetMin() const { return m_min; }
	ImVec2 GetMax() const { return m_max; }
	const Mat4& GetViewProjection() const { return m_camera.GetViewProjection(); }
	const Mat4& GetView() const { return m_camera.GetView(); }
	const Mat4& GetProjection() const { return m_camera.GetProjection(); }
	Vec3 GetCameraPosition() const;

	// A line grid on the ground (y = 0) under the bounds.
	void DrawGrid() const;

	bool showGrid = true;

private:
	void Resize(u32 width, u32 height);
	void UpdateCamera();

	GraphicsHandle m_color = INVALID_GRAPHICS_HANDLE;
	GraphicsHandle m_depth = INVALID_GRAPHICS_HANDLE;
	u32 m_width = 0;
	u32 m_height = 0;

	Camera m_camera;
	Vec3 m_target = Vec3(0, 0, 0);
	f32 m_yaw = 0.6f;
	f32 m_pitch = 0.35f;
	f32 m_distance = 4.0f;
	Vec3 m_center = Vec3(0, 0, 0);
	f32 m_radius = 1.0f;
	bool m_framed = false;

	ImDrawList* m_drawList = nullptr;
	ImVec2 m_min, m_max;
	bool m_hovered = false;
	bool m_begun = false;
};
