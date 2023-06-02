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

	private:
		std::string m_name = "Name";
		Vec3 m_position = Vec3(0, 0, 0);
	};
}