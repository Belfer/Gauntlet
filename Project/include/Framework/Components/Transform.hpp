#pragma once

#include "Engine/Core/Serial.hpp"
#include "Engine/Core/Math.hpp"
#include "Engine/Containers/String.hpp"

class Transform
{
public:
	inline const String& GetName() const { return m_name; }
	inline void SetName(const String& name) { m_name = name; }

	inline const Vec3& GetPosition() const { return m_position; }
	inline void SetPosition(const Vec3& pos) { m_position = pos; m_dirty = true; }

	inline const Quat& GetRotation() const { return m_rotation; }
	inline void SetRotation(const Quat& rot) { m_rotation = rot; m_dirty = true; }

	inline const Vec3& GetScale() const { return m_scale; }
	inline void SetScale(const Vec3& scl) { m_scale = scl; m_dirty = true; }

	inline void Set(const Vec3& pos, const Quat& rot, const Vec3& scl)
	{
		m_position = pos;
		m_rotation = rot;
		m_scale = scl;
		m_dirty = true;
	}

	inline const Mat4& GetMatrix() const { return m_matrix; }
	inline void SetMatrix(const Mat4& matrix)
	{
		m_matrix = matrix;
		m_invMatrix = m_matrix.Inverse();

		Mat4::Decompose(m_matrix, m_position, m_rotation, m_scale);
	}

	inline const Mat4& GetInvMatrix() const { return m_invMatrix; }

	inline void Update()
	{
		if (!m_dirty)
			return;

		m_matrix = Mat4::TRS(m_position, m_rotation, m_scale);
		m_invMatrix = m_matrix.Inverse();
	}

	//inline const Vec3& GetPosition() const { return m_position; }
	//inline const Quat& GetRotation() const { return m_rotation; }
	//inline const Vec3& GetEulerRotation() const { return glm::degrees(glm::eulerAngles(m_rotation)); }
	//inline const Vec3& GetScale() const { return m_scale; }
	//
	//inline const glm::mat4& GetMatrix() { Update();  return m_model; }
	//inline const glm::mat4& GetInvMatrix() { Update();  return m_invModel; }
	//
	//inline void SetPosition(const glm::vec3& pos) { m_position = pos; SetDirty(); }
	//inline void SetRotation(const glm::quat& rot) { m_rotation = rot; SetDirty(); }
	//inline void SetEulerRotation(const glm::vec3& rot) { m_rotation = glm::quat(glm::radians(rot)); SetDirty(); }
	//inline void SetScale(const glm::vec3& scl) { m_scale = scl; SetDirty(); }
	//
	//inline void SetTransform(const glm::vec3& pos, const glm::quat& rot, const glm::vec3& scl)
	//{
	//	SetPosition(pos); SetRotation(rot); SetScale(scl);
	//}
	//
	//inline void SetTransform(const Vec3& pos, const Vec3& rot, const Vec3& scl)
	//{
	//	SetPosition(pos); SetEulerRotation(rot); SetScale(scl);
	//}

private:
	friend class Serial<Transform>;

	bool m_dirty = true;

	String m_name = "Name";
	Vec3 m_position = Vec3(0, 0, 0);
	Quat m_rotation = Quat::Euler(0, 0, 0);
	Vec3 m_scale = Vec3(1, 1, 1);

	Mat4 m_matrix = Mat4::Identity();
	Mat4 m_invMatrix = Mat4::Identity();
};