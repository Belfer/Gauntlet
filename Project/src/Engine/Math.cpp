#include "Engine/Math.hpp"

#define GLM_LANG_STL11_FORCED
#define GLM_ENABLE_EXPERIMENTAL

#include <glm/glm.hpp>

#include <glm/gtx/hash.hpp>
#include <glm/gtx/string_cast.hpp>

#include <glm/gtc/random.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/matrix_transform.hpp>

using namespace Engine;

float Vec3::SqrMagnitude()
{
	glm::vec3 v3 = glm::make_vec3(v);
	return glm::dot(v3, v3);
}

float Vec3::Magnitude()
{
	glm::vec3 v3 = glm::make_vec3(v);
	return glm::length(v3);
}

Vec3 Vec3::Normalized()
{
	glm::vec3 v3 = glm::normalize(glm::make_vec3(v));
	return Vec3(v3.x, v3.y, v3.z);
}

float Vec3::At(int i)
{
	return v[i];
}

void Vec3::Set(float x, float y, float z)
{
	v[0] = x; v[1] = y; v[2] = z;
}

Vec3 Vec3::Plus(const Vec3& rhs)
{
	glm::vec3 v3 = glm::make_vec3(v) + glm::make_vec3(rhs.v);
	return Vec3(v3.x, v3.y, v3.z);
}

Vec3 Vec3::Negate()
{
	return Vec3(-x, -y, -z);
}

Vec3 Vec3::Minus(const Vec3& rhs)
{
	glm::vec3 v3 = glm::make_vec3(v) - glm::make_vec3(rhs.v);
	return Vec3(v3.x, v3.y, v3.z);
}

Vec3 Vec3::Mul(float rhs)
{
	glm::vec3 v3 = glm::make_vec3(v) * rhs;
	return Vec3(v3.x, v3.y, v3.z);
}

Vec3 Vec3::Div(float rhs)
{
	glm::vec3 v3 = glm::make_vec3(v) / rhs;
	return Vec3(v3.x, v3.y, v3.z);
}

float Vec3::Dot(const Vec3& a, const Vec3& b)
{
	return glm::dot(glm::make_vec3(a.v), glm::make_vec3(b.v));
}

void Vec3::Normalize(Vec3& v)
{
	v = v.Normalized();
}

Vec3 Vec3::Cross(const Vec3& a, const Vec3& b)
{
	glm::vec3 v3 = glm::cross(glm::make_vec3(a.v), glm::make_vec3(b.v));
	return Vec3(v3.x, v3.y, v3.z);
}