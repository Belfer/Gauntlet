#pragma once

#include "gauntlet/engine/core/math.hpp"
#include "gauntlet/engine/core/type.hpp"
#include "gauntlet/engine/core/macros.hpp"

using GraphicsHandle = u64;
constexpr GraphicsHandle INVALID_GRAPHICS_HANDLE = -1;

ENUM(GraphicsClearFlags, NONE, DEPTH, STENCIL);
ENUM(GraphicsValueType, UNDEFINED, INT8, INT16, INT32, UINT8, UINT16, UINT32, FLOAT16, FLOAT32);

ENUM(ShaderType, UNKNOWN, VERTEX, PIXEL, GEOMETRY, COMPUTE);

ENUM(BufferType, VERTEX_BUFFER, INDEX_BUFFER, UNIFORM_BUFFER, STORAGE_BUFFER);
ENUM(BufferUsage, IMMUTABLE, DEFAULT, DYNAMIC);
ENUM(BufferAccess, NONE, READ, WRITE);

// The BC formats are block-compressed (4x4 pixels a block): BC1 RGB, 8 bytes a block; BC4 one channel
// (red), 8 bytes; BC5 two (red, green), 16 bytes; BC7 RGBA, 16 bytes.
ENUM(TextureFormat, UNKNOWN, RGB8_UNORM, RGBA8_UNORM, RG32_UINT, D24_UNORM_S8_UINT, D32_FLOAT, RGBA16_FLOAT, BC1_UNORM, BC4_UNORM, BC5_UNORM, BC7_UNORM);
ENUM(TextureFlags, NONE = GAUNTLET_BIT(0), SHADER_RESOURCE = GAUNTLET_BIT(1), RENDER_TARGET = GAUNTLET_BIT(2), DEPTH_STENCIL = GAUNTLET_BIT(3), LINEAR_FILTER = GAUNTLET_BIT(4));

ENUM(ResourceBindingType, UNKNOWN, TEXTURE, UNIFORM_BUFFER, STORAGE_BUFFER);
ENUM(ResourceBindingAccess, STATIC, MUTABLE, DYNAMIC);

ENUM(PipelineTopology, UNDEFINED, POINTS, LINES, TRIANGLES);
ENUM(PipelineFaceCull, NONE, CW, CCW);
ENUM(PipelineBlend, ALPHA, ADDITIVE);

struct ShaderInfo
{
	ShaderType shaderType = ShaderType::UNKNOWN;
	const char* source = nullptr;
};

struct BufferInfo
{
	u32 strideBytes = 0;
	BufferType type = BufferType::UNIFORM_BUFFER;
	BufferUsage usage = BufferUsage::DYNAMIC;
	BufferAccess access = BufferAccess::WRITE;
};

struct TextureInfo
{
	TextureFormat format = TextureFormat::UNKNOWN;
	u32 width = 0;
	u32 height = 0;
	TextureFlags flags = TextureFlags::SHADER_RESOURCE;
	u32 mipLevels = 1;	// with data: the levels in it, one after the other, largest first
};

struct BufferData
{
	BufferData() {}
	BufferData(const void* pData, u32 dataSize)
		: pData(pData)
		, dataSize(dataSize) {}

	const void* pData = nullptr;
	u32 dataSize = 0;
};

struct ResourceBindingElement
{
	ResourceBindingElement() {}
	ResourceBindingElement(ShaderType shaderType, const char* name, u32 count, ResourceBindingType type, ResourceBindingAccess access)
		: shaderType(shaderType)
		, name(name)
		, count(count)
		, type(type)
		, access(access) {}

	ShaderType shaderType = ShaderType::UNKNOWN;
	const char* name = nullptr;
	u32 count = 0;
	ResourceBindingType type = ResourceBindingType::UNKNOWN;
	ResourceBindingAccess access = ResourceBindingAccess::STATIC;
};

struct ResourceBindingInfo
{
	const ResourceBindingElement* resources = nullptr;
	u32 numResources = 0;
};

struct LayoutElement
{
	LayoutElement() {}
	LayoutElement(u32 inputIndex, u32 bufferSlot, u32 numComponents, GraphicsValueType valueType, bool isNormalized, u32 relativeOffset, u32 instanceDataStepRate)
		: inputIndex(inputIndex)
		, bufferSlot(bufferSlot)
		, numComponents(numComponents)
		, valueType(valueType)
		, isNormalized(isNormalized)
		, relativeOffset(relativeOffset)
		, instanceDataStepRate(instanceDataStepRate) {}

	u32 inputIndex = 0;
	u32 bufferSlot = 0;
	u32 numComponents = 0;
	GraphicsValueType valueType = GraphicsValueType::FLOAT32;
	bool isNormalized = false;
	u32 relativeOffset = 0;
	u32 instanceDataStepRate = 0;
};

struct PipelineInfo
{
	u32 numRenderTargets = 0;
	TextureFormat renderTargetFormats[8] = { TextureFormat::UNKNOWN };
	TextureFormat depthStencilFormat = TextureFormat::UNKNOWN;

	PipelineTopology topology = PipelineTopology::UNDEFINED;
	PipelineFaceCull faceCull = PipelineFaceCull::NONE;

	bool depthEnable = true;
	bool depthWrite = true;
	bool blendEnable = false;
	PipelineBlend blend = PipelineBlend::ALPHA; // used when blendEnable is set

	GraphicsHandle vertShader = INVALID_GRAPHICS_HANDLE;
	GraphicsHandle pixelShader = INVALID_GRAPHICS_HANDLE;
	
	const LayoutElement* layoutElements = nullptr;
	u32 numElements = 0;
};

struct DrawAttribs
{
	DrawAttribs() {}
	DrawAttribs(u32 numVertices)
		: numVertices(numVertices) {}

	u32 numVertices = 0;
};

struct DrawIndexedAttribs
{
	DrawIndexedAttribs() {}
	DrawIndexedAttribs(GraphicsValueType indexType, u32 numIndices)
		: indexType(indexType), numIndices(numIndices) {}

	GraphicsValueType indexType = GraphicsValueType::UINT32;
	u32 numIndices = 0;
	u32 numInstances = 1; // more than one: instanced (gl_InstanceID counts them)
};

struct DebugVertex
{
	DebugVertex() {}
	DebugVertex(const Vec3& vert, u32 col)
		: vert(vert), col(col) {}

	Vec3 vert{ 0, 0, 0 };
	u32 col{ 0 };
};

struct DebugDrawAttribs
{
};

// Running totals since start-up: take the difference around a pass to know what it drew.
// Running totals since start; diff two reads for a frame's worth.
struct GraphicsStats
{
	u64 drawCalls = 0;
	u64 triangles = 0;
	u64 bufferUploads = 0; // UpdateBuffer calls
	u64 pipelineBinds = 0; // shader program changes
	u64 resourceBinds = 0; // uniform buffer and texture bindings actually sent to the driver
	u64 instances = 0;     // objects drawn by instanced draws (each counted once in drawCalls)
};

class Graphics
{
public:
	// Whether textures of a format can be made from data on this device (the BC formats need
	// driver extensions). Texture loading decodes an unsupported one to RGBA8.
	static bool IsFormatSupported(TextureFormat format);
	static TextureFormat GetColorBufferFormat();
	static TextureFormat GetDepthBufferFormat();

	static GraphicsHandle GetCurrentBackBufferRT();
	static GraphicsHandle GetDepthBuffer();

	static void SetRenderTarget(const GraphicsHandle renderTarget, const GraphicsHandle depthStencil);
	static void ReadPixels(u32 x, u32 y, u32 w, u32 h, void* pixelData, const GraphicsHandle renderTarget);
	// The window's back buffer as RGBA rows, top row first (for tools that capture the screen).
	static void ReadBackBuffer(int& width, int& height, List<u8>& rgba);

	static void SetViewport(const f32 viewport[4]);

	static void ClearRenderTarget(const GraphicsHandle renderTarget, const f32 clearColor[4]);
	static void ClearDepthStencil(const GraphicsHandle depthStencil, GraphicsClearFlags flags, f32 depth, i32 stencil);

	static GraphicsHandle CreateShader(const ShaderInfo& info);
	static void DestroyShader(const GraphicsHandle shader);

	static GraphicsHandle CreateTexture(const TextureInfo& info);
	static GraphicsHandle CreateTexture(const TextureInfo& info, const BufferData& data);
	static void DestroyTexture(const GraphicsHandle texture);

	static GraphicsHandle CreateResourceBinding(const ResourceBindingInfo& info);
	static void DestroyResourceBinding(const GraphicsHandle resources);
	static void BindResource(const GraphicsHandle resources, const char* name, GraphicsHandle resource);

	static GraphicsHandle CreatePipeline(const PipelineInfo& info);
	static void DestroyPipeline(const GraphicsHandle pipeline);
	static void SetPipeline(const GraphicsHandle pipeline);
	static void CommitResources(const GraphicsHandle pipeline, const GraphicsHandle resources);

	static GraphicsHandle CreateBuffer(const BufferInfo& info);
	static GraphicsHandle CreateBuffer(const BufferInfo& info, const BufferData& data);
	static void DestroyBuffer(const GraphicsHandle buffer);
	static void UpdateBuffer(const GraphicsHandle buffer, const BufferData& data);

	static void SetVertexBuffers(i32 i, i32 count, const GraphicsHandle* pBuffers, const u64* offset);
	static void SetIndexBuffer(const GraphicsHandle buffer, i32 i);

	static void Draw(const DrawAttribs& attribs);
	static void DrawIndexed(const DrawIndexedAttribs& attribs);
	static const GraphicsStats& GetStats();
	static const char* GetDeviceName(); // the GPU, as the driver names it

	// Binds part of a uniform buffer: offset must be a multiple of GetUniformBufferAlignment().
	static void BindResourceRange(const GraphicsHandle resources, const char* name, GraphicsHandle buffer, u32 offset, u32 size);
	static u32 GetUniformBufferAlignment();
	// Forget what the backend thinks is bound, after drawing with the API directly (ImGui).
	static void InvalidateState();

	// Debug draw utilities
	static void DebugLine(const Vec3& a, const Vec3& b, u32 color = 0xFFFFFFFF, f32 lifespan = 0.0f);

	static void UpdateDebugLines();
	static void DrawDebugLines(const Mat4& viewProj);
	static void ClearDebugLines();

	static void DebugDraw(const Mat4& viewProj, const DebugDrawAttribs& attribs, const List<DebugVertex>& vertices);

private:
	friend class Runtime;

	static bool Initialize(void* device);
	static void Shutdown();

	static void NewFrame();
	static void EndFrame();
};