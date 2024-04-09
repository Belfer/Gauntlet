#pragma once

#include "Engine/Core/Ecs.hpp"
#include "Engine/Modules/Graphics.hpp"

class Renderer : public System
{
private:
	void Initialize() override;
	void Update() override;
	void Render() override;
	void Clean() override;
};

class Shader
{
public:
	const String& GetSource() const { return m_source; }
	void SetSource(const String& src) { m_source = src; }

private:
	String m_source;

	GraphicsHandle m_shader = INVALID_GRAPHICS_HANDLE;
};

class Texture
{
public:
	i32 channels = 0;
	i32 width = 0;
	i32 height = 0;
	i32 depth = 0;
	List<u8> pixels;

private:
	friend class Serial<Texture>;
	friend class ResourceData<Texture>;

	GraphicsHandle texture = INVALID_GRAPHICS_HANDLE;
};

class Light
{
public:
	Vec4 position = Vec4(0, -1, 0, 0);
	Vec4 color = Vec4(1, 1, 1, 1);
	Vec4 pad0;
	Vec4 pad1;

private:
};

class Material
{
public:
	inline const Vec4& GetColor() const { return m_color; }
	inline void SetColor(const Vec4& color) { m_color = color; }

	inline GraphicsHandle GetPipeline() const { return m_pipeline; }
	inline GraphicsHandle GetConstantBuffer() const { return m_cbuffer; }

	void CreatePipeline();

private:
	friend class ResourceData<Material>;

	GraphicsHandle m_pipeline = INVALID_GRAPHICS_HANDLE;
	GraphicsHandle m_cbuffer = INVALID_GRAPHICS_HANDLE;

	Resource m_shader;

	Vec4 m_color = Vec4(1, 1, 1, 1);
};

class Mesh
{
public:
	Mesh() {}
	Mesh(const List<Vec3>& vertices,
		const List<Vec4>& colors,
		const List<Vec3>& normals,
		const List<Vec3>& tangents,
		const List<Vec2>& uvs,
		const List<u32>& triangles)
		: m_vertices(vertices)
		, m_colors(colors)
		, m_normals(normals)
		, m_tangents(tangents)
		, m_uvs(uvs)
		, m_triangles(triangles)
	{}

	~Mesh()
	{
	}

	inline const List<Vec3>& GetVertices() const { return m_vertices; }
	inline void SetColor(const List<Vec3>& vertices) { m_vertices = vertices; }

	inline const List<Vec4>& GetColors() const { return m_colors; }
	inline void SetColors(const List<Vec4>& colors) { m_colors = colors; }

	inline const List<Vec3>& GetNormals() const { return m_normals; }
	inline void SetNormals(const List<Vec3>& normals) { m_normals = normals; }

	inline const List<Vec3>& GetTangents() const { return m_tangents; }
	inline void SetTangents(const List<Vec3>& tangents) { m_tangents = tangents; }

	inline const List<Vec2>& GetUvs() const { return m_uvs; }
	inline void SetUvs(const List<Vec2>& uvs) { m_uvs = uvs; }

	inline const List<u32>& GetTriangles() const { return m_triangles; }
	inline void SetTriangles(const List<u32>& triangles) { m_triangles = triangles; }

	inline GraphicsHandle GetVertexBuffers() const { return vbuffers; }
	inline GraphicsHandle GetIndexBuffer() const { return ibuffer; }

	void Submit();

	struct Vertex
	{
		Vec3 position;
		Vec4 color;
		Vec3 normal;
		Vec3 tangent;
		Vec2 uv;
	};

private:
	friend class Serial<Mesh>;
	friend class ResourceData<Mesh>;

	List<Vec3> m_vertices;
	List<Vec4> m_colors;
	List<Vec3> m_normals;
	List<Vec3> m_tangents;
	List<Vec2> m_uvs;
	List<u32> m_triangles;

	GraphicsHandle vbuffers = INVALID_GRAPHICS_HANDLE;
	GraphicsHandle ibuffer = INVALID_GRAPHICS_HANDLE;
};