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
	struct Vec3
	{
		Vec3(float x, float y, float z)
			: v{ x, y, z }
		{}

		union
		{
			float v[3];
			struct { float x, y, z; };
		};

		float SqrMagnitude();
		float Magnitude();
		Vec3 Normalized();

		float At(int i);
		inline float operator[](int i) { return At(i); }

		void Set(float x, float y, float z);

		Vec3 Plus(const Vec3& rhs);
		inline Vec3 operator+(const Vec3& rhs) { return Plus(rhs); }

		Vec3 Negate();
		inline Vec3 operator-() { return Negate(); }

		Vec3 Minus(const Vec3& rhs);
		inline Vec3 operator-(const Vec3& rhs) { return Minus(rhs); }

		Vec3 Mul(float rhs);
		inline Vec3 operator*(float rhs) { return Mul(rhs); }

		Vec3 Div(float rhs);
		inline Vec3 operator/(float rhs) { return Div(rhs); }

		static float Dot(const Vec3& a, const Vec3& b);
		
		static void Normalize(Vec3& v);

		static Vec3 Cross(const Vec3& a, const Vec3& b);
	};
}