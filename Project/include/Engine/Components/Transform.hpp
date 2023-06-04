#pragma once

#include "Engine/Math.hpp"

#include <string>

namespace Engine
{
	class Transform
	{
	public:
		inline const std::string& GetName() const { return m_name; }
		inline void SetName(const std::string& name) { m_name = name; }

		inline const Vec3& GetPosition() const { return m_position; }
		inline void SetPosition(const Vec3& pos) { m_position = pos; }

		inline const Quat& GetRotation() const { return m_rotation; }
		inline void SetRotation(const Quat& rot) { m_rotation = rot; }

		inline const Vec3& GetScale() const { return m_scale; }
		inline void SetScale(const Vec3& scl) { m_scale = scl; }

		inline void Set(const Vec3& pos, const Quat& rot, const Vec3& scl)
		{
			m_position = pos;
			m_rotation = rot;
			m_scale = scl;
		}

	private:
		std::string m_name = "Name";
		Vec3 m_position = Vec3(0, 0, 0);
		Quat m_rotation = Quat(0, 0, 0, 1);
		Vec3 m_scale = Vec3(1, 1, 1);
	};
}