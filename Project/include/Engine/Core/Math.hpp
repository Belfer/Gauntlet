#pragma once

#include <cstdint>

using u8 = uint8_t;
using u16 = uint16_t;
using u32 = uint32_t;
using u64 = uint64_t;

using i8 = int8_t;
using i16 = int16_t;
using i32 = int32_t;
using i64 = int64_t;

using f32 = float;

namespace Math
{
	template <typename T>
	static T Max(const T& a, const T& b)
	{
		return (a > b) ? a : b;
	}

	template <typename T>
	static T Min(const T& a, const T& b)
	{
		return (a < b) ? a : b;
	}
}

struct Vec2
{
	Vec2() : data{ 0, 0 } {}
	Vec2(f32 x, f32 y)
		: data{ x, y }
	{}

	union
	{
		f32 data[2];
		struct { f32 x, y; };
	};

	//f32 At(i32 i);
	inline f32& operator[](i32 i) { return data[i]; }

	static Vec2 FromValuePtr(f32* v);
};

struct Vec3
{
	Vec3() : data{ 0, 0, 0 } {}
	Vec3(f32 x, f32 y, f32 z)
		: data{ x, y, z }
	{}

	union
	{
		f32 data[3];
		struct { f32 x, y, z; };
	};

	f32 At(i32 i);
	inline f32& operator[](i32 i) { return data[i]; }

	f32 SqrMagnitude();
	f32 Magnitude();
	Vec3 Normalized();

	void Set(f32 x, f32 y, f32 z);

	Vec3 Plus(const Vec3& rhs) const;
	inline Vec3 operator+(const Vec3& rhs) const { return Plus(rhs); }
	inline Vec3& operator+=(const Vec3& rhs) { *this = *this + rhs; return *this; }

	Vec3 Negate() const;
	inline Vec3 operator-() const { return Negate(); }

	Vec3 Minus(const Vec3& rhs) const;
	inline Vec3 operator-(const Vec3& rhs) const { return Minus(rhs); }

	Vec3 Mul(f32 rhs) const;
	inline Vec3 operator*(f32 rhs) const { return Mul(rhs); }

	Vec3 Div(f32 rhs) const;
	inline Vec3 operator/(f32 rhs) const { return Div(rhs); }

	static Vec3 Right() { return Vec3(1, 0, 0); }
	static Vec3 Up() { return Vec3(0, 1, 0); }
	static Vec3 Forward() { return Vec3(0, 0, 1); }

	static f32 Dot(const Vec3& a, const Vec3& b);
		
	static void Normalize(Vec3& v);

	static Vec3 Cross(const Vec3& a, const Vec3& b);

	static Vec3 FromValuePtr(f32* v);
};

struct Vec4
{
	Vec4() : data{ 0, 0, 0, 0 } {}
	Vec4(f32 x, f32 y, f32 z, f32 w)
		: data{ x, y, z, w }
	{}

	union
	{
		f32 data[4];
		struct { f32 x, y, z, w; };
	};

	//f32 At(i32 i);
	inline f32& operator[](i32 i) { return data[i]; }

	static Vec4 FromValuePtr(f32* v);
};

struct Color
{
	Color() : data{ 0, 0, 0, 0 } {}
	Color(f32 r, f32 g, f32 b, f32 a)
		: data{ r, g, b, a }
	{}

	union
	{
		f32 data[4];
		struct { f32 r, g, b, a; };
	};

	//f32 At(i32 i);
	inline f32& operator[](i32 i) { return data[i]; }

	static Vec4 FromValuePtr(f32* v);
};

struct Vec4i
{
	Vec4i() : data{ 0, 0, 0, 0 } {}
	Vec4i(i32 x, i32 y, i32 z, i32 w)
		: data{ x, y, z, w }
	{}

	union
	{
		i32 data[4];
		struct { i32 x, y, z, w; };
	};

	//i32 At(i32 i);
	inline i32& operator[](i32 i) { return data[i]; }

	static Vec4i FromValuePtr(i32* v);
};

struct Quat
{
	Quat() : data{ 0, 0, 0, 0 } {}
	Quat(f32 x, f32 y, f32 z, f32 w)
		: data{ x, y, z, w }
	{}

	union
	{
		f32 data[4];
		struct { f32 x, y, z, w; };
	};

	//f32 At(i32 i);
	inline f32& operator[](i32 i) { return data[i]; }

	Quat MulQuat(Quat rhs) const;
	Vec3 MulVec3(Vec3 rhs) const;
	inline Quat operator*(Quat rhs) const { return MulQuat(rhs); }
	inline Vec3 operator*(Vec3 rhs) const { return MulVec3(rhs); }

	Vec3 EulerAngles() const;
	Quat Inverse() const;

	static Quat Euler(f32 x, f32 y, f32 z);

	static Quat FromValuePtr(f32* v);
};

struct Mat4
{
	Mat4() : data{ 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1} {}
	Mat4(Vec4 x, Vec4 y, Vec4 z, Vec4 w)
		: basis{ x, y, z, w }
	{}

	union
	{
		f32 data[16];
		Vec4 basis[4];
		//f32 m00, m01, m02, m03,
		//	m10, m11, m12, m13,
		//	m20, m21, m22, m23,
		//	m30, m31, m32, m33;
	};

	//Vec4 At(i32 i);
	inline Vec4& operator[](i32 i) { return basis[i]; }

	//f32 At(i32 i, i32 j);
	//inline f32 operator[](i32 i, i32 j) { return At(i, j); }

	Mat4 Mul(const Mat4& rhs);
	inline Mat4 operator*(const Mat4& rhs) { return Mul(rhs); }

	Mat4 Inverse() const;

	static Mat4 Identity();
	static Mat4 Zero();

	static Mat4 LookAt(const Vec3& eye, const Vec3& target, const Vec3& up);
	static Mat4 Ortho(f32 left, f32 right, f32 bottom, f32 top, f32 zNear, f32 zFar);
	static Mat4 Perspective(f32 fov, f32 aspect, f32 zNear, f32 zFar);
	static Mat4 TRS(const Vec3& pos, const Quat& q, const Vec3& s);

	static void Decompose(const Mat4& m, Vec3& pos, Quat& rot, Vec3& scl);

	static Mat4 FromValuePtr(f32* v);
};