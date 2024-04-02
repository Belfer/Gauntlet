#pragma once

#include "Engine/Core/Math.hpp"
#include "Engine/Core/Type.hpp"
#include "Engine/Core/Serial.hpp"
#include "Engine/Core/Resource.hpp"
#include "Engine/Core/Object.hpp"
#include "Engine/Containers/String.hpp"
#include "Engine/Containers/List.hpp"
#include "Engine/Containers/HashMap.hpp"

using GraphicsHandle = u64;
constexpr GraphicsHandle INVALID_GRAPHICS_HANDLE = -1;

ENUM(TextureFormat, int, UNKNOWN, RGBA8_UNORM);
ENUM(GeomTopology, int, UNDEFINED, POINTS, LINES, TRIANGLES);
ENUM(FaceCull, int,  NONE, CW, CCW);
ENUM(ShaderType, int, UNKNOWN, VERTEX, PIXEL, GEOMETRY, COMPUTE);
ENUM(ClearFlags, int, NONE, DEPTH, STENCIL);
ENUM(ValueType, int, UNDEFINED, INT8, INT16, INT32, UINT8, UINT16, UINT32, FLOAT16, FLOAT32);
ENUM(UsageFlags, int, IMMUTABLE, DEFAULT, DYNAMIC);
ENUM(BindFlags, int, VERTEX_BUFFER, INDEX_BUFFER, UNIFORM_BUFFER);
ENUM(CpuAccessFlags, int, NONE, READ, WRITE);

// http://diligentgraphics.com/doc/struct_diligent_1_1_layout_element.html#ab26b2052508c0af9bc3020a466b95016
struct LayoutElement
{
	u32 inputIndex = 0;
	u32 bufferSlot = 0;
	u32 numComponents = 0;
	ValueType valueType = ValueType::FLOAT32;
	bool isNormalized = false;
	u32 relativeOffset = 0;
	u32 instanceDataStepRate = 0;
};

struct ShaderInfo
{
	ShaderType shaderType = ShaderType::UNKNOWN;
	const char* source = nullptr;
};

struct BufferInfo
{
	u32 strideBytes = 0;
	BindFlags bindFlags = BindFlags::UNIFORM_BUFFER;
	UsageFlags usage = UsageFlags::DYNAMIC;
	CpuAccessFlags cpuAccessFlags = CpuAccessFlags::WRITE;
};

struct BufferData
{
	const void* pData = nullptr;
	u32 dataSize = 0;
};

struct PipelineInfo
{
	u32 numRenderTargets = 0;
	TextureFormat rtFormats[8] = { TextureFormat::UNKNOWN };
	TextureFormat dsFormat = TextureFormat::UNKNOWN;

	GeomTopology geomTopology = GeomTopology::UNDEFINED;
	FaceCull faceCull = FaceCull::NONE;

	bool enableDepth = true;

	GraphicsHandle vs;
	GraphicsHandle ps;

	const LayoutElement* layoutElements = nullptr;
	u32 numElements = 0;
};

struct DrawAttribs
{
	u32 numVertices = 0;
};

struct DrawIndexedAttribs
{
	ValueType indexType = ValueType::UINT32;
	u32 numIndices = 0;
	//DrawFlag flags = DrawFlags::VERIFY_ALL; // Verify the state of vertex and index buffers
};

class Graphics
{
public:
	// TODO
	static TextureFormat GetColorBufferFormat() { return TextureFormat::UNKNOWN; }
	static TextureFormat GetDepthBufferFormat() { return TextureFormat::UNKNOWN; }

	static GraphicsHandle GetCurrentBackBufferRT() { return 0; }
	static GraphicsHandle GetDepthBuffer() { return 0; }

	static GraphicsHandle CreateShader(const ShaderInfo& info);
	static GraphicsHandle CreatePipeline(const PipelineInfo& info);

	static void ClearRenderTarget(const GraphicsHandle rt, const f32 clearColor[4]);
	static void ClearDepthStencil(const GraphicsHandle dt, ClearFlags flags, f32 depth, i32 stencil);

	static GraphicsHandle CreateBuffer(const BufferInfo& info);
	static GraphicsHandle CreateBuffer(const BufferInfo& info, const BufferData& data);
	static void UpdateBuffer(const GraphicsHandle buffer, const BufferData& data);

	static void SetStaticVariable(const GraphicsHandle pipeline, ShaderType shaderType, const char* name, const GraphicsHandle buffer);
	static void SetPipeline(const GraphicsHandle pipeline);

	static void SetVertexBuffers(i32 i, i32 count, const GraphicsHandle* pBuffers, const u64* offset);
	static void SetIndexBuffer(const GraphicsHandle buffer, i32 i);

	static void Draw(const DrawAttribs& attribs);
	static void DrawIndexed(const DrawIndexedAttribs& attribs);

private:
	friend class Application;

	// Common
	static bool Initialize(void* device);
	static void Shutdown();

	static void Reload();
	
	static void SwapBuffers();
	static void Render();

	// API backend
	static bool InitializeBackend(void* device);
	static void ShutdownBackend();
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