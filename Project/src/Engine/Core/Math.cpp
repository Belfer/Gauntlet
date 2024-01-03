#include "Engine/Core/Math.hpp"

#define GLM_LANG_STL11_FORCED
#define GLM_ENABLE_EXPERIMENTAL

#include <glm/glm.hpp>

#include <glm/gtx/hash.hpp>
#include <glm/gtx/string_cast.hpp>

#include <glm/gtc/random.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtx/matrix_decompose.hpp>

//template <typename T>
//static T FromValuePtr(f32* vptr)
//{
//	T t;
//	memcpy(t.data, vptr, sizeof(T));
//	return t;
//}

Vec2 Vec2::FromValuePtr(f32* vptr)
{
	Vec2 v;
	memcpy(v.data, vptr, sizeof(Vec2));
	return v;

	//return FromValuePtr<Vec2>(vptr);
}

f32 Vec3::SqrMagnitude()
{
	glm::vec3 v = glm::make_vec3(data);
	return glm::dot(v, v);
}

f32 Vec3::Magnitude()
{
	glm::vec3 v = glm::make_vec3(data);
	return glm::length(v);
}

Vec3 Vec3::Normalized()
{
	glm::vec3 v = glm::normalize(glm::make_vec3(data));
	return Vec3(v.x, v.y, v.z);
}

f32 Vec3::At(i32 i)
{
	return data[i];
}

void Vec3::Set(f32 x, f32 y, f32 z)
{
	data[0] = x; data[1] = y; data[2] = z;
}

Vec3 Vec3::Plus(const Vec3& rhs) const
{
	glm::vec3 v = glm::make_vec3(data) + glm::make_vec3(rhs.data);
	return Vec3(v.x, v.y, v.z);
}

Vec3 Vec3::Negate() const
{
	return Vec3(-x, -y, -z);
}

Vec3 Vec3::Minus(const Vec3& rhs) const
{
	glm::vec3 v = glm::make_vec3(data) - glm::make_vec3(rhs.data);
	return Vec3(v.x, v.y, v.z);
}

Vec3 Vec3::Mul(f32 rhs) const
{
	glm::vec3 v = glm::make_vec3(data) * rhs;
	return Vec3(v.x, v.y, v.z);
}

Vec3 Vec3::Div(f32 rhs) const
{
	glm::vec3 v = glm::make_vec3(data) / rhs;
	return Vec3(v.x, v.y, v.z);
}

f32 Vec3::Dot(const Vec3& a, const Vec3& b)
{
	return glm::dot(glm::make_vec3(a.data), glm::make_vec3(b.data));
}

void Vec3::Normalize(Vec3& v)
{
	v = v.Normalized();
}

Vec3 Vec3::Cross(const Vec3& a, const Vec3& b)
{
	glm::vec3 v = glm::cross(glm::make_vec3(a.data), glm::make_vec3(b.data));
	return Vec3(v.x, v.y, v.z);
}

Vec3 Vec3::FromValuePtr(f32* vptr)
{
	Vec3 v;
	memcpy(v.data, vptr, sizeof(Vec3));
	return v;
}

Vec4 Vec4::FromValuePtr(f32* vptr)
{
	Vec4 v;
	memcpy(v.data, vptr, sizeof(Vec4));
	return v;
}

Vec4i Vec4i::FromValuePtr(i32* vptr)
{
	Vec4i v;
	memcpy(v.data, vptr, sizeof(Vec4i));
	return v;
}

Quat Quat::MulQuat(Quat rhs) const
{
	glm::quat l = glm::make_quat(data);
	glm::quat r = glm::make_quat(rhs.data);
	glm::quat q = l * r;
	return Quat::FromValuePtr(glm::value_ptr(q));
}

Vec3 Quat::MulVec3(Vec3 rhs) const
{
	glm::quat l = glm::make_quat(data);
	glm::vec3 r = glm::make_vec3(rhs.data);
	glm::vec3 v = l * r;
	return Vec3::FromValuePtr(glm::value_ptr(v));
}

Vec3 Quat::EulerAngles() const
{
	glm::quat q = glm::make_quat(data);
	glm::vec3 e = glm::degrees(glm::eulerAngles(q));
	return Vec3::FromValuePtr(glm::value_ptr(e));
}

Quat Quat::Inverse() const
{
	glm::quat q = glm::make_quat(data);
	glm::quat iq = glm::inverse(q);
	return Quat::FromValuePtr(glm::value_ptr(iq));
}

Quat Quat::Euler(f32 x, f32 y, f32 z)
{
	glm::quat q = glm::quat(glm::radians(glm::vec3(x, y, z)));
	return Quat::FromValuePtr(glm::value_ptr(q));
}

Quat Quat::FromValuePtr(f32* vptr)
{
	Quat q;
	memcpy(q.data, vptr, sizeof(Quat));
	return q;
}

Mat4 Mat4::Mul(const Mat4& rhs)
{
	glm::mat4 l = glm::make_mat4(data);
	glm::mat4 r = glm::make_mat4(rhs.data);
	glm::mat4 m = l * r;
	return Mat4::FromValuePtr(glm::value_ptr(m));
}

Mat4 Mat4::Inverse() const
{
	glm::mat4 m = glm::make_mat4(data);
	glm::mat4 im = glm::inverse(m);
	return Mat4::FromValuePtr(glm::value_ptr(im));
}

Mat4 Mat4::Identity()
{
	static Mat4 s_identity = Mat4(Vec4(1, 0, 0, 0), Vec4(0, 1, 0, 0), Vec4(0, 0, 1, 0), Vec4(0, 0, 0, 1));
	return s_identity;
}

Mat4 Mat4::Zero()
{
	return Mat4(Vec4(0, 0, 0, 0), Vec4(0, 0, 0, 0), Vec4(0, 0, 0, 0), Vec4(0, 0, 0, 0));
}

Mat4 Mat4::LookAt(const Vec3& eye, const Vec3& center, const Vec3& up)
{
	glm::vec3 e = glm::make_vec3(eye.data);
	glm::vec3 c = glm::make_vec3(center.data);
	glm::vec3 u = glm::make_vec3(up.data);
	glm::mat4 m = glm::lookAt(e, c, u);
	return Mat4::FromValuePtr(glm::value_ptr(m));
}

Mat4 Mat4::Ortho(f32 left, f32 right, f32 bottom, f32 top, f32 zNear, f32 zFar)
{
	glm::mat4 m = glm::ortho(left, right, bottom, top, zNear, zFar);
	return Mat4::FromValuePtr(glm::value_ptr(m));
}

Mat4 Mat4::Perspective(f32 fov, f32 aspect, f32 zNear, f32 zFar)
{
	glm::mat4 m = glm::perspective(glm::radians(fov), aspect, zNear, zFar);
	return Mat4::FromValuePtr(glm::value_ptr(m));
}

Mat4 Mat4::TRS(const Vec3& pos, const Quat& rot, const Vec3& scl)
{
	/* This creates a mat4 directly from pos, euler, scale
	r = rad(r)
        var cr = r.map { |n| n.cos }.toList
        var sr = r.map { |n| n.sin }.toList

        return [s[0] * ( cr[1] * cr[2]),    s[1] * (sr[0] * sr[1] * cr[2] - cr[0] * sr[2]),     s[2] * (cr[0] * sr[1] * cr[2] + sr[0] * sr[2]),     0,
                s[0] * ( cr[1] * sr[2]),    s[1] * (sr[0] * sr[1] * sr[2] + cr[0] * cr[2]),     s[2] * (cr[0] * sr[1] * sr[2] - sr[0] * cr[2]),     0,
                s[0] * (-sr[1]),            s[1] * (sr[0] * cr[1]),                             s[2] * (cr[0] * cr[1]),                             0,
                p[0],                       p[1],                                               p[2],                                               1]
	*/

	glm::vec3 p = glm::make_vec3(pos.data);
	glm::quat r = glm::make_quat(rot.data);
	glm::vec3 s = glm::make_vec3(scl.data);
	glm::mat4 m = glm::translate(glm::mat4(1.0f), p) * glm::mat4(r) * glm::scale(glm::mat4(1.0f), s);
	return Mat4::FromValuePtr(glm::value_ptr(m));
}

void Mat4::Decompose(const Mat4& m, Vec3& pos, Quat& rot, Vec3& scl)
{
	glm::mat4 transformation = glm::make_mat4(m.data);
	glm::vec3 scale;
	glm::quat rotation;
	glm::vec3 translation;
	glm::vec3 skew;
	glm::vec4 perspective;
	glm::decompose(transformation, scale, rotation, translation, skew, perspective);
	pos = Vec3::FromValuePtr(glm::value_ptr(translation));
	rot = Quat::FromValuePtr(glm::value_ptr(rotation));
	scl = Vec3::FromValuePtr(glm::value_ptr(scale));
}

Mat4 Mat4::FromValuePtr(f32* vptr)
{
	Mat4 m;
	memcpy(m.data, vptr, sizeof(Mat4));
	return m;
}