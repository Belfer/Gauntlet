#include "gauntlet/editor/core/preview_viewport.hpp"

#include <gauntlet/engine/modules/graphics/backend/graphics_opengl.hpp>
#include <gauntlet/framework/components/light.hpp>
#include <gauntlet/framework/systems/renderer.hpp>

#include <cmath>

PreviewViewport::~PreviewViewport()
{
	if (m_color != INVALID_GRAPHICS_HANDLE)
		Graphics::DestroyTexture(m_color);
	if (m_depth != INVALID_GRAPHICS_HANDLE)
		Graphics::DestroyTexture(m_depth);
}

void PreviewViewport::Resize(u32 width, u32 height)
{
	if (width == m_width && height == m_height && m_color != INVALID_GRAPHICS_HANDLE)
		return;
	if (m_color != INVALID_GRAPHICS_HANDLE)
		Graphics::DestroyTexture(m_color);
	if (m_depth != INVALID_GRAPHICS_HANDLE)
		Graphics::DestroyTexture(m_depth);

	TextureInfo info;
	info.width = width;
	info.height = height;
	info.format = TextureFormat::RGBA8_UNORM;
	info.flags = TextureFlags::SHADER_RESOURCE | TextureFlags::RENDER_TARGET;
	m_color = Graphics::CreateTexture(info);
	info.format = TextureFormat::D24_UNORM_S8_UINT;
	info.flags = TextureFlags::DEPTH_STENCIL;
	m_depth = Graphics::CreateTexture(info);
	m_width = width;
	m_height = height;
}

void PreviewViewport::SetBounds(const Vec3& center, f32 radius)
{
	m_center = center;
	m_radius = radius > 0.001f ? radius : 1.0f;
	if (!m_framed)
	{
		Frame();
		m_framed = true;
	}
}

void PreviewViewport::Frame()
{
	m_target = m_center;
	// Fits the bounding sphere in the 60 degree view, with a little room.
	m_distance = m_radius / std::sin(0.5f * 60.0f * 3.14159265f / 180.0f) * 1.15f;
}

Vec3 PreviewViewport::GetCameraPosition() const
{
	const Vec3 dir(std::cos(m_pitch) * std::sin(m_yaw), std::sin(m_pitch), std::cos(m_pitch) * std::cos(m_yaw));
	return m_target + dir * m_distance;
}

void PreviewViewport::UpdateCamera()
{
	const Vec3 eye = GetCameraPosition();
	m_camera.SetFov(60);
	m_camera.SetAspect((f32)m_width / (f32)Math::Max(m_height, 1u));
	m_camera.SetZNear(Math::Max(m_distance * 0.01f, 0.01f));
	m_camera.SetZFar(Math::Max(m_distance * 20.0f + m_radius * 4.0f, 100.0f));
	m_camera.SetView(Mat4::LookAt(eye, m_target, Vec3(0, 1, 0)));
	m_camera.Update();
}

bool PreviewViewport::Begin(const char* id, ImVec2 size)
{
	m_begun = false;
	m_drawList = nullptr;
	size.x = Math::Max(size.x, 1.0f);
	size.y = Math::Max(size.y, 1.0f);
	m_min = ImGui::GetCursorScreenPos();
	m_max = ImVec2(m_min.x + size.x, m_min.y + size.y);
	ImGui::InvisibleButton(id, size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
	m_hovered = ImGui::IsItemHovered();
	const bool active = ImGui::IsItemActive();
	if (size.x < 8 || size.y < 8)
		return false;

	const ImGuiIO& io = ImGui::GetIO();
	if (active)
	{
		const ImVec2 d = io.MouseDelta;
		if (ImGui::IsMouseDown(ImGuiMouseButton_Right) || (io.KeyAlt && ImGui::IsMouseDown(ImGuiMouseButton_Left)))
		{
			m_yaw -= d.x * 0.008f;
			m_pitch = Math::Clamp(m_pitch + d.y * 0.008f, -1.5f, 1.5f);
		}
		else if (ImGui::IsMouseDown(ImGuiMouseButton_Middle))
		{
			// Pan in the view plane, at the speed the target moves on screen.
			const f32 scale = m_distance * 2.0f * std::tan(0.5f * 60.0f * 3.14159265f / 180.0f) / size.y;
			const Vec3 fwd = (m_target - GetCameraPosition()).Normalized();
			Vec3 right = Vec3::Cross(fwd, Vec3(0, 1, 0)).Normalized();
			const Vec3 up = Vec3::Cross(right, fwd);
			m_target = m_target - right * (d.x * scale) + up * (d.y * scale);
		}
	}
	if (m_hovered)
	{
		if (io.MouseWheel != 0.0f)
			m_distance = Math::Clamp(m_distance * std::pow(0.88f, io.MouseWheel), m_radius * 0.05f + 0.01f, m_radius * 50.0f + 10.0f);
		if (ImGui::IsKeyPressed(ImGuiKey_F, false) && !io.WantTextInput)
			Frame();
	}

	Resize((u32)size.x, (u32)size.y);
	UpdateCamera();
	m_drawList = ImGui::GetWindowDrawList();
	m_begun = true;
	return true;
}

void PreviewViewport::Render(Renderer& renderer)
{
	if (!m_begun)
		return;
	RenderView view;
	view.position = GetCameraPosition();
	view.viewMtx = m_camera.GetView();
	view.projMtx = m_camera.GetProjection();
	view.viewProjMtx = m_camera.GetViewProjection();
	view.width = m_width;
	view.height = m_height;
	view.target = m_color;
	view.depth = m_depth;
	view.preview = true;
	renderer.RenderView(view);
	Graphics::SetRenderTarget(INVALID_GRAPHICS_HANDLE, INVALID_GRAPHICS_HANDLE);

	m_drawList->AddImage((void*)(intptr_t)GraphicsOpenGL::GetTextureHandle(m_color), m_min, m_max, ImVec2(0, 1), ImVec2(1, 0));
	if (showGrid)
		DrawGrid();
}

void PreviewViewport::End()
{
	m_begun = false;
}

void PreviewViewport::AddStudioLights(Renderer& renderer) const
{
	// Lights add nothing past 11 units (LIGHT_RANGE): big assets get them close to their surface.
	const f32 away = Math::Min(m_radius * 1.6f + 1.0f, m_radius + 6.0f);
	struct Rig { f32 yaw, pitch, intensity; Vec3 color; };
	const Rig rig[] = {
		{ m_yaw + 0.7f, 0.6f, 2.2f, Vec3(1.0f, 0.95f, 0.88f) },  // key, above and to one side of the camera
		{ m_yaw - 1.2f, 0.1f, 0.9f, Vec3(0.75f, 0.82f, 1.0f) },  // fill, the other side
		{ m_yaw + 3.14159f, 0.8f, 1.4f, Vec3(1.0f, 1.0f, 1.0f) }, // back
	};
	for (const auto& r : rig)
	{
		Light light;
		light.SetIntensity(r.intensity);
		light.SetColor(r.color);
		light.SetConstant(1.0f);
		light.SetLinear(0.05f);
		light.SetQuadratic(0.005f);
		const Vec3 dir(std::cos(r.pitch) * std::sin(r.yaw), std::sin(r.pitch), std::cos(r.pitch) * std::cos(r.yaw));
		renderer.AddPreviewLight(m_center + dir * away, light);
	}
}

bool PreviewViewport::Project(const Vec3& p, ImVec2& out) const
{
	const f32* m = m_camera.GetViewProjection().data;
	const f32 x = m[0] * p.x + m[4] * p.y + m[8] * p.z + m[12];
	const f32 y = m[1] * p.x + m[5] * p.y + m[9] * p.z + m[13];
	const f32 w = m[3] * p.x + m[7] * p.y + m[11] * p.z + m[15];
	if (w <= 1e-5f)
		return false;
	out.x = m_min.x + (x / w * 0.5f + 0.5f) * (m_max.x - m_min.x);
	out.y = m_min.y + (0.5f - y / w * 0.5f) * (m_max.y - m_min.y);
	return true;
}

void PreviewViewport::DrawGrid() const
{
	if (!m_drawList)
		return;
	// A step that gives about ten lines across the bounds.
	f32 step = 0.1f;
	while (step * 10.0f < m_radius * 2.0f)
		step *= 2.0f;
	const i32 half = 12;
	const f32 cx = std::round(m_center.x / step) * step;
	const f32 cz = std::round(m_center.z / step) * step;
	m_drawList->PushClipRect(m_min, m_max, true);
	for (i32 i = -half; i <= half; ++i)
	{
		const ImU32 color = i == 0 ? IM_COL32(255, 255, 255, 70) : IM_COL32(255, 255, 255, 28);
		ImVec2 a, b;
		if (Project(Vec3(cx + i * step, 0, cz - half * step), a) && Project(Vec3(cx + i * step, 0, cz + half * step), b))
			m_drawList->AddLine(a, b, color);
		if (Project(Vec3(cx - half * step, 0, cz + i * step), a) && Project(Vec3(cx + half * step, 0, cz + i * step), b))
			m_drawList->AddLine(a, b, color);
	}
	m_drawList->PopClipRect();
}
