#pragma once

#include "gauntlet/framework/resources/mesh.hpp"

#include <gauntlet/engine/core/ecs.hpp>
#include <gauntlet/engine/core/math.hpp>
#include <gauntlet/engine/core/resource.hpp>
#include <gauntlet/engine/modules/physics.hpp>

class Collider : public Component<Collider>
{
public:
	Collider();

	void OnPostCopy() override
	{
		m_isDirty = true;
		m_collider = PHYSICS_INVALID_HANDLE;
	}

	void OnRemoved() override
	{
		if (m_collider != PHYSICS_INVALID_HANDLE)
			Physics::DestroyCollider(m_collider);
	}

	inline ColliderShape GetShape() const { return m_shape; }
	inline void SetShape(ColliderShape shape) { m_shape = shape; m_isDirty = true; }

	inline Vec3 GetCenter() const { return m_center; }
	inline void SetCenter(const Vec3& center) { m_center = center; m_isDirty = true; }

	inline Vec3 GetSize() const { return m_size; }
	inline void SetSize(const Vec3& size) { m_size = size; m_isDirty = true; }

	inline f32 GetRadius() const { return m_radius; }
	inline void SetRadius(f32 radius) { m_radius = radius; m_isDirty = true; }

	inline f32 GetHeight() const { return m_height; }
	inline Vec3 GetScale() const { return m_scale; }
	inline void SetHeight(f32 height) { m_height = height; m_isDirty = true; }

	inline ColliderAxis GetAxis() const { return m_axis; }
	inline void SetAxis(ColliderAxis axis) { m_axis = axis; m_isDirty = true; }

	inline const Resource<Mesh>& GetMesh() const { return m_mesh; }
	inline void SetMesh(const Resource<Mesh>& mesh) { m_mesh = mesh; m_isDirty = true; }

	inline PhysicsHandle GetCollider() const { return m_collider; }

	// Fitted to the entity's meshes (its MeshFilter): a box gets their bounds, a mesh collider their
	// triangles, both as the renderer draws them and at the transform's scale. Center, size, scale and
	// mesh are then worked out, not edited.
	inline bool IsFitToMesh() const { return m_fitToMesh; }
	inline void SetFitToMesh(bool fit) { m_fitToMesh = fit; m_isDirty = true; }

	// The box around the entity's meshes in the collider's space (scaled, not rotated), as a center
	// and half size. False when there are no meshes.
	bool ComputeFittedBox(const Vec3& scale, Vec3& center, Vec3& halfSize) const;

	// Whether Build has anything to do: a changed setting, or (for a shape fitted to its mesh) a moved
	// transform, whose scale may have changed.
	inline bool NeedsBuild(bool moved) const { return m_isDirty || (m_fitToMesh && moved); }

	inline void Build(bool isObject, const Mat4& matrix)
	{
		Vec3 scale(1, 1, 1);
		if (m_fitToMesh)
		{
			// Physics can't scale a shape, so a fitted one is rebuilt when the scale changes.
			Vec3 pos;
			Quat rot;
			Mat4::Decompose(matrix, pos, rot, scale);
			if (scale.x != m_fittedScale.x || scale.y != m_fittedScale.y || scale.z != m_fittedScale.z)
				m_isDirty = true;
		}
		if (!m_isDirty)
			return;

		m_isDirty = false;

		if (m_collider != PHYSICS_INVALID_HANDLE)
			Physics::DestroyCollider(m_collider);

		ColliderInfo info;
		info.matrix = matrix;
		info.isObject = isObject;
		info.shape = m_shape;
		info.center = m_center;
		info.size = m_size;
		info.radius = m_radius;
		info.height = m_height;
		info.axis = m_axis;
		info.scale = m_scale;
		info.isConcave = m_isConcave;
		info.id = GetEntity().GetId();
		if (m_fitToMesh)
		{
			m_fittedScale = scale;
			if (m_shape == ColliderShape::BOX && ComputeFittedBox(scale, m_center, m_size))
			{
				info.center = m_center;
				info.size = m_size;
			}
			else if (m_shape == ColliderShape::MESH)
			{
				info.center = Vec3(0, 0, 0);
				ComputeFittedVertices(scale, info.vertices);
				info.verticesInColliderSpace = true;
			}
		}
		else if (m_shape == ColliderShape::MESH && m_mesh.IsValid())
		{
			const auto& meshData = m_mesh.GetData();
			ComputeColliderVertices(meshData.GetVertices(), meshData.GetTriangles(), info.vertices);
		}
		m_collider = Physics::CreateCollider(info);
	}

private:
	void ComputeColliderVertices(const List<Vec3>& inVertices, const List<u32>& inTriangles, List<Vec3>& outVertices) const;
	void ComputeFittedVertices(const Vec3& scale, List<Vec3>& outVertices) const;

private:
	template <typename T>
	friend class Serial;

	template <typename T>
	friend class Inspector;

	bool m_isDirty = true;

	ColliderShape m_shape = ColliderShape::BOX;

	Vec3 m_center = Vec3(0, 0, 0);
	Vec3 m_size = Vec3(1, 1, 1);
	f32 m_radius = 1;
	f32 m_height = 1;
	ColliderAxis m_axis = ColliderAxis::AXIS_Y;
	Vec3 m_scale = Vec3(1, 1, 1);
	bool m_isConcave = false;
	Resource<Mesh> m_mesh;
	bool m_fitToMesh = false;
	Vec3 m_fittedScale = Vec3(0, 0, 0);

	PhysicsHandle m_collider = PHYSICS_INVALID_HANDLE;
};