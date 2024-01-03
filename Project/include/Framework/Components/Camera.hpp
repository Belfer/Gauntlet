#pragma once

#include "Engine/Core/Math.hpp"

class Camera
{
public:
	inline const f32& GetFov() const { return m_fov; }
	inline void SetFov(f32 fov) { m_fov = fov; m_dirty = true; }

	inline const f32& GetAspect() const { return m_aspect; }
	inline void SetAspect(f32 fov) { m_aspect = fov; m_dirty = true; }

	inline const f32& GetZNear() const { return m_zNear; }
	inline void SetZNear(f32 zNear) { m_zNear = zNear; m_dirty = true; }

	inline const f32& GetZFar() const { return m_zFar; }
	inline void SetZFar(f32 zFar) { m_zFar = zFar; m_dirty = true; }

	inline const Mat4& GetProjection() const { return m_projection; }
	inline void SetProjection(const Mat4& projection)
	{
		m_projection = projection;
		m_invProjection = m_projection.Inverse();
	}

	inline void Update()
	{
		if (!m_dirty)
			return;

		m_projection = Mat4::Perspective(m_fov, m_aspect, m_zNear, m_zFar);
		m_invProjection = m_projection.Inverse();
	}

private:
	bool m_dirty = true;

	f32 m_fov = 60.0f;
	f32 m_aspect = 1.0f;
	f32 m_zNear = 0.01f;
	f32 m_zFar = 1000.0f;

	Mat4 m_projection = Mat4::Identity();
	Mat4 m_invProjection = Mat4::Identity();
};