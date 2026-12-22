#pragma once

#include <gauntlet/engine/core/ecs.hpp>
#include <gauntlet/engine/core/math.hpp>
#include <gauntlet/engine/containers/string.hpp>

class Transform : public Component<Transform>
{
public:
	Transform();

	inline const Vec3& GetPosition() const { return m_position; }
	inline void SetPosition(const Vec3& pos) { m_position = pos; m_isDirty = true; m_matrixStale = true; }

	inline const Quat& GetRotation() const { return m_rotation; }
	inline void SetRotation(const Quat& rot) { m_rotation = rot; m_isDirty = true; m_matrixStale = true; }

	inline const Vec3& GetScale() const { return m_scale; }
	inline void SetScale(const Vec3& scl) { m_scale = scl; m_isDirty = true; m_matrixStale = true; }

	inline void Set(const Vec3& pos, const Quat& rot, const Vec3& scl)
	{
		m_position = pos;
		m_rotation = rot;
		m_scale = scl;
		m_isDirty = true; m_matrixStale = true;
	}

	// The matrix follows position, rotation and scale as soon as they change, so an object
	// moved or spawned by a script this frame is drawn where it now is, not where it was.
	inline const Mat4& GetMatrix() const { Refresh(); return m_matrix; }
	inline const Mat4& GetInvMatrix() const
	{
		Refresh();
		if (m_invStale) { m_invMatrix = m_matrix.Inverse(); m_invStale = false; }
		return m_invMatrix;
	}

	inline void SetMatrix(const Mat4& matrix)
	{
		m_matrix = matrix;
		m_invStale = true; // the inverse is only worked out when asked for
		m_matrixStale = false;
		m_isDirty = true; // moved: physics updates its collider next frame

		Mat4::Decompose(m_matrix, m_position, m_rotation, m_scale);
	}

	// Whether the transform changed since the previous Update (read by physics).
	inline bool WasDirty() const { return m_wasDirty; }

	inline void Update()
	{
		m_wasDirty = m_isDirty;
		m_isDirty = false;
		Refresh();
	}

private:
	template <typename T>
	friend class Serial;

	template <typename T>
	friend class Inspector;

	inline void Refresh() const
	{
		if (!m_matrixStale) return;
		m_matrixStale = false;
		m_matrix = Mat4::TRS(m_position, m_rotation, m_scale);
		m_invStale = true; // the inverse is only worked out when asked for
	}

	bool m_isDirty = true;
	bool m_wasDirty = true;

	Vec3 m_position = Vec3(0, 0, 0);
	Quat m_rotation = Quat::Euler(0, 0, 0);
	Vec3 m_scale = Vec3(1, 1, 1);

	mutable bool m_matrixStale = true;
	mutable Mat4 m_matrix = Mat4::Identity();
	mutable Mat4 m_invMatrix = Mat4::Identity();
	mutable bool m_invStale = false;
};