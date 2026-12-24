#pragma once

#include <gauntlet/engine/core/math.hpp>
#include <gauntlet/engine/containers/list.hpp>
#include <gauntlet/engine/modules/graphics.hpp>

#include <iosfwd>

struct AssetHeader;

class Mesh
{
public:
	// The vertex in the GPU buffer, 44 bytes (the float streams would be 92). Shaders read the
	// same inputs as before: normalized integers arrive as floats, so normal and tangent are
	// vec3/vec4 in -1..1, colour and weights vec4 in 0..1, bones an ivec4.
	struct Vertex
	{
		Vec3 position;		// float: tiles on a grid must meet exactly
		u8 color[4];		// unorm8, clamped to 0..1
		i8 normal[4];		// snorm8, w = 0
		i8 tangent[4];		// snorm8, w = 0
		Vec2 uv;			// float: palette textures are sampled at exact texels
		i16 bones[4];
		u8 weights[4];		// unorm8, summing to 255
	};

	// The vertex layout of every mesh pipeline, for the Vertex above.
	static const LayoutElement* GetLayout();
	static constexpr u32 LAYOUT_ELEMENTS = 7;

	// The GPU vertices for a mesh's streams, and the streams back from GPU vertices (what a
	// cooked mesh is loaded from: positions and uvs exact, the rest as quantized).
	static void PackVertices(const Mesh& mesh, List<Vertex>& out);
	static void UnpackVertices(const List<Vertex>& vertices, Mesh& mesh);

	// The payload version of a cooked mesh: the transform, then the GPU vertices and the indices,
	// each compressed with meshoptimizer's codecs (the packager's cook, mesh_cook.hpp).
	static constexpr i32 COOKED_VERSION = 2;
	static bool WriteCooked(std::ostream& stream, const Mat4& transform, const List<Vertex>& vertices, const List<u32>& indices, const AssetHeader& header);
	// Reads either payload into the streams; for a cooked one also gives its GPU vertices.
	static bool Read(std::istream& stream, Mesh& mesh, AssetHeader* header = nullptr, List<Vertex>* cooked = nullptr);

public:
	Mesh() {}
	Mesh(
		const Mat4& transform,
		const List<Vec3>& vertices,
		const List<Vec4>& colors,
		const List<Vec3>& normals,
		const List<Vec3>& tangents,
		const List<Vec2>& uvs,
		const List<Vec4i>& bones,
		const List<Vec4>& weights,
		const List<u32>& triangles)
		: m_transform(transform)
		, m_vertices(vertices)
		, m_colors(colors)
		, m_normals(normals)
		, m_tangents(tangents)
		, m_uvs(uvs)
		, m_bones(bones)
		, m_weights(weights)
		, m_triangles(triangles)
	{}

	inline const Mat4& GetMatrix() const { return m_transform; }
	inline void SetMatrix(const Mat4& matrix) { m_transform = matrix; }

	inline const List<Vec3>& GetVertices() const { return m_vertices; }
	inline void SetVertices(const List<Vec3>& vertices) { m_vertices = vertices; }

	inline const List<Vec4>& GetColors() const { return m_colors; }
	inline void SetColors(const List<Vec4>& colors) { m_colors = colors; }

	inline const List<Vec3>& GetNormals() const { return m_normals; }
	inline void SetNormals(const List<Vec3>& normals) { m_normals = normals; }

	inline const List<Vec3>& GetTangents() const { return m_tangents; }
	inline void SetTangents(const List<Vec3>& tangents) { m_tangents = tangents; }

	inline const List<Vec2>& GetUvs() const { return m_uvs; }
	inline void SetUvs(const List<Vec2>& uvs) { m_uvs = uvs; }

	inline const List<Vec4i>& GetBones() const { return m_bones; }
	inline void SetBoneIds(const List<Vec4i>& bones) { m_bones = bones; }

	inline const List<Vec4>& GetWeights() const { return m_weights; }
	inline void SetWeights(const List<Vec4>& weights) { m_weights = weights; }

	inline const List<u32>& GetTriangles() const { return m_triangles; }
	inline void SetTriangles(const List<u32>& triangles) { m_triangles = triangles; }

	// Bounding sphere of the vertices, before GetMatrix(); radius 0: not known (never culled).
	inline const Vec3& GetBoundsCenter() const { return m_boundsCenter; }
	inline f32 GetBoundsRadius() const { return m_boundsRadius; }

	inline GraphicsHandle GetVertexBuffers() const { return m_vbuffers; }
	inline GraphicsHandle GetIndexBuffer() const { return m_ibuffer; }

private:
	template <typename T>
	friend class Serial;

	template <typename T>
	friend class Resource;

	Mat4 m_transform;
	List<Vec3> m_vertices;
	List<Vec4> m_colors;
	List<Vec3> m_normals;
	List<Vec3> m_tangents;
	List<Vec2> m_uvs;
	List<Vec4i> m_bones;
	List<Vec4> m_weights;
	List<u32> m_triangles;

	Vec3 m_boundsCenter = Vec3(0, 0, 0);
	f32 m_boundsRadius = 0.0f;

	GraphicsHandle m_vbuffers = INVALID_GRAPHICS_HANDLE;
	GraphicsHandle m_ibuffer = INVALID_GRAPHICS_HANDLE;
};