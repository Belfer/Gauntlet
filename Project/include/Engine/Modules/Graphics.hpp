#pragma once

#include "Engine/Core/Math.hpp"
#include "Engine/Core/Type.hpp"
#include "Engine/Core/Serial.hpp"
#include "Engine/Core/Resource.hpp"
#include "Engine/Core/Object.hpp"
#include "Engine/Containers/String.hpp"
#include "Engine/Containers/List.hpp"
#include "Engine/Containers/HashMap.hpp"

// TODO: Should the handle idea be abandoned in favour of Object<T>?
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

struct TextureInfo
{
	u32 width = 0;
	u32 height = 0;
};

struct BufferData
{
	const void* pData = nullptr;
	u32 dataSize = 0;
};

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

struct PipelineConstant
{
	ShaderType shaderType = ShaderType::UNKNOWN;
	u32 offset = 0;
	u32 size = 0;
};

struct SamplerInfo
{
};

struct ImmutableSampler
{
	ShaderType shaderType = ShaderType::UNKNOWN;
	const char* name = nullptr;
	SamplerInfo samplerInfo{};
};

struct PipelineInfo
{
	u32 numRenderTargets = 0;
	TextureFormat renderTargetFormats[8] = { TextureFormat::UNKNOWN };
	TextureFormat depthStencilFormat = TextureFormat::UNKNOWN;

	GeomTopology geomTopology = GeomTopology::UNDEFINED;
	FaceCull faceCull = FaceCull::NONE;

	bool depthEnabled = true;

	GraphicsHandle vertShader;
	GraphicsHandle pixelShader;
	
	const PipelineConstant* constants = nullptr;
	u32 numConstants = 0;

	const ImmutableSampler* immutableSamplers = nullptr;
	u32 numImmutableSamplers = 0;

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
	static TextureFormat GetColorBufferFormat();
	static TextureFormat GetDepthBufferFormat();

	static GraphicsHandle GetCurrentBackBufferRT();
	static GraphicsHandle GetDepthBuffer();

	static GraphicsHandle CreateShader(const ShaderInfo& info);
	static GraphicsHandle CreatePipeline(const PipelineInfo& info);

	static void ClearRenderTarget(const GraphicsHandle rt, const f32 clearColor[4]);
	static void ClearDepthStencil(const GraphicsHandle dt, ClearFlags flags, f32 depth, i32 stencil);

	static GraphicsHandle CreateBuffer(const BufferInfo& info);
	static GraphicsHandle CreateBuffer(const BufferInfo& info, const BufferData& data);
	static void UpdateBuffer(const GraphicsHandle buffer, const BufferData& data);

	static GraphicsHandle CreateTexture(const TextureInfo& info, const BufferData& data);

	static void SetStaticVariable(const GraphicsHandle pipeline, ShaderType shaderType, const char* name, const GraphicsHandle buffer);
	static void SetPipeline(const GraphicsHandle pipeline);

	static void SetVertexBuffers(i32 i, i32 count, const GraphicsHandle* pBuffers, const u64* offset);
	static void SetIndexBuffer(const GraphicsHandle buffer, i32 i);

	static void Draw(const DrawAttribs& attribs);
	static void DrawIndexed(const DrawIndexedAttribs& attribs);

private:
	friend class Application;

	static Graphics& GetBackend();

	static bool Initialize(void* device);
	static void Shutdown();

	static void Reload();
	
	static void SwapBuffers();
	static void Render();
};