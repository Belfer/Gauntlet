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
	using u8 = unsigned char;
	using u16 = unsigned short;
	using u32 = unsigned int;
	using u64 = unsigned long long;

	using i16 = short;
	using i32 = int;
	using i64 = long long;

	using f32 = float;

	struct Vec2
	{
		Vec2() : data{ 0, 0 } {}
		Vec2(float x, float y)
			: data{ x, y }
		{}

		union
		{
			float data[2];
			struct { float x, y; };
		};

		static Vec2 FromValuePtr(float* v);
	};

	struct Vec3
	{
		Vec3() : data{ 0, 0, 0 } {}
		Vec3(float x, float y, float z)
			: data{ x, y, z }
		{}

		union
		{
			float data[3];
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

		static Vec3 FromValuePtr(float* v);
	};

	struct Vec4
	{
		Vec4() : data{ 0, 0, 0, 0 } {}
		Vec4(float x, float y, float z, float w)
			: data{ x, y, z, w }
		{}

		union
		{
			float data[4];
			struct { float x, y, z, w; };
		};

		static Vec4 FromValuePtr(float* v);
	};

	struct Vec4i
	{
		Vec4i() : data{ 0, 0, 0, 0 } {}
		Vec4i(int x, int y, int z, int w)
			: data{ x, y, z, w }
		{}

		union
		{
			int data[4];
			struct { int x, y, z, w; };
		};

		static Vec4i FromValuePtr(int* v);
	};

	struct Quat
	{
		Quat() : data{ 0, 0, 0, 0 } {}
		Quat(float x, float y, float z, float w)
			: data{ x, y, z, w }
		{}

		union
		{
			float data[4];
			struct { float x, y, z, w; };
		};

		Quat MulQuat(Quat rhs);
		Vec3 MulVec3(Vec3 rhs);
		inline Quat operator*(Quat rhs) { return MulQuat(rhs); }
		inline Vec3 operator*(Vec3 rhs) { return MulVec3(rhs); }

		Vec3 EulerAngles() const;

		static Quat Euler(float x, float y, float z);

		static Quat FromValuePtr(float* v);
	};

	struct Mat4
	{
		Mat4() : data{ 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1} {}
		Mat4(Vec4 x, Vec4 y, Vec4 z, Vec4 w)
			: basis{ x, y, z, w }
		{}

		union
		{
			float data[16];
			Vec4 basis[4];
			//f32 m00, m01, m02, m03,
			//	m10, m11, m12, m13,
			//	m20, m21, m22, m23,
			//	m30, m31, m32, m33;
		};

		Mat4 Mul(const Mat4& rhs);
		inline Mat4 operator*(const Mat4& rhs) { return Mul(rhs); }

		static Mat4 Identity();
		static Mat4 Zero();

		static Mat4 LookAt(const Vec3& eye, const Vec3& target, const Vec3& up);
		static Mat4 Ortho(float left, float right, float bottom, float top, float zNear, float zFar);
		static Mat4 Perspective(float fov, float aspect, float zNear, float zFar);
		static Mat4 TRS(const Vec3& pos, const Quat& q, const Vec3& s);

		static Mat4 FromValuePtr(float* v);
	};
}