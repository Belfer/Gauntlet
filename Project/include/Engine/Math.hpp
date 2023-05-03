#pragma once

#define GLM_LANG_STL11_FORCED
#define GLM_ENABLE_EXPERIMENTAL

#include <glm/glm.hpp>

#include <glm/gtx/hash.hpp>
#include <glm/gtx/string_cast.hpp>

#include <glm/gtc/random.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace Engine
{
	class Vec3
	{
	public:
		Vec3(float x, float y, float z)
			: x(x), y(y), z(z)
		{
		}

		inline float Length() { return glm::sqrt(x * x + y * y + z * z); }

		static float Dot(const Vec3& a, const Vec3& b)
		{
			return 0;
		}

		static Vec3 Cross(const Vec3& a, const Vec3& b)
		{
			return Vec3(0, 0, 0);
		}

	private:
		float x = 0;
		float y = 0;
		float z = 0;
	};
}