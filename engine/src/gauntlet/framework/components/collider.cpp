#include "gauntlet/framework/components/collider.hpp"
#include "gauntlet/framework/components/collider.serial.hpp"
#include "gauntlet/framework/components/mesh_filter.hpp"

#include <algorithm>

Collider::Collider()
{
	// Dummy so compiler doesn't optimize away this source file
}

void Collider::ComputeColliderVertices(const List<Vec3>& inVertices, const List<u32>& inTriangles, List<Vec3>& outVertices) const
{
	if (m_isConcave)
	{
		outVertices.reserve(inTriangles.size());
		for (auto i : inTriangles)
		{
			outVertices.emplace_back(inVertices[i]);
		}
	}
	else
	{
		outVertices.reserve(inVertices.size());
		for (const auto& v : inVertices)
		{
			outVertices.emplace_back(v);
		}
	}
}

namespace
{
	// A point through a column-major matrix.
	inline Vec3 TransformPoint(const Mat4& m, const Vec3& p)
	{
		return Vec3(
			m.basis[0].x * p.x + m.basis[1].x * p.y + m.basis[2].x * p.z + m.basis[3].x,
			m.basis[0].y * p.x + m.basis[1].y * p.y + m.basis[2].y * p.z + m.basis[3].y,
			m.basis[0].z * p.x + m.basis[1].z * p.y + m.basis[2].z * p.z + m.basis[3].z);
	}
}

bool Collider::ComputeFittedBox(const Vec3& scale, Vec3& center, Vec3& halfSize) const
{
	if (!GetEntity().IsValid() || !GetEntity().HasComponent<MeshFilter>())
		return false;

	// Same placement as the renderer (the mesh node's matrix), then the transform's scale.
	const Mat4 scaling = Mat4::Scale(scale);
	bool any = false;
	Vec3 mn, mx;
	for (const auto& mesh : GetEntity().GetComponent<MeshFilter>().GetMeshes())
	{
		if (!mesh.IsValid())
			continue;
		const auto& data = mesh.GetData();
		const Mat4 m = scaling * data.GetMatrix();
		for (const auto& v : data.GetVertices())
		{
			const Vec3 p = TransformPoint(m, v);
			if (!any)
			{
				mn = mx = p;
				any = true;
				continue;
			}
			mn = Vec3(std::min(mn.x, p.x), std::min(mn.y, p.y), std::min(mn.z, p.z));
			mx = Vec3(std::max(mx.x, p.x), std::max(mx.y, p.y), std::max(mx.z, p.z));
		}
	}
	if (!any)
		return false;

	center = (mn + mx) * 0.5f;
	halfSize = (mx - mn) * 0.5f;
	return true;
}

void Collider::ComputeFittedVertices(const Vec3& scale, List<Vec3>& outVertices) const
{
	outVertices.clear();
	if (!GetEntity().IsValid() || !GetEntity().HasComponent<MeshFilter>())
		return;

	const Mat4 scaling = Mat4::Scale(scale);
	for (const auto& mesh : GetEntity().GetComponent<MeshFilter>().GetMeshes())
	{
		if (!mesh.IsValid())
			continue;
		const auto& data = mesh.GetData();
		const Mat4 m = scaling * data.GetMatrix();
		const auto& vertices = data.GetVertices();
		if (m_isConcave)
		{
			// A triangle soup, three corners per triangle
			for (const u32 i : data.GetTriangles())
				outVertices.emplace_back(TransformPoint(m, vertices[i]));
		}
		else
		{
			for (const auto& v : vertices)
				outVertices.emplace_back(TransformPoint(m, v));
		}
	}
}
