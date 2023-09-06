#pragma once

#include "Engine/Math.hpp"
#include "Engine/Type.hpp"
#include "Engine/Resource.hpp"

#include <cereal/cereal.hpp>
#include <cereal/access.hpp>
#include <cereal/types/vector.hpp>
#include <cereal/types/unordered_map.hpp>

#include <string>
#include <vector>
#include <array>
#include <unordered_map>

namespace Engine
{
	enum struct TextureFormat { UNKNOWN, RGBA8_UNORM };
	enum struct GeomTopology { UNDEFINED, POINTS, LINES, TRIANGLES };
	enum struct FaceCull { NONE, CW, CCW };
	enum struct ShaderType { UNKNOWN, VERTEX, PIXEL, GEOMETRY, COMPUTE };
	enum struct ClearFlags { NONE, DEPTH, STENCIL };
	enum struct ValueType { UNDEFINED, INT8, INT16, INT32, UINT8, UINT16, UINT32, FLOAT16, FLOAT32 };
	enum struct UsageFlags { IMMUTABLE, DEFAULT, DYNAMIC };
	enum struct BindFlags { VERTEX_BUFFER, INDEX_BUFFER, UNIFORM_BUFFER };
	enum struct CpuAccessFlags { NONE, READ, WRITE };

	struct ShaderHandle
	{
	private:
		friend class Graphics;
		u32 id = 0;
	};

	struct TextureHandle
	{
	private:
		friend class Graphics;
		u32 id = 0;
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
		void* pData = nullptr;
		u32 dataSize = 0;
	};

	struct BufferHandle
	{
	private:
		friend class Graphics;
		u32 id = 0;
	};

	struct PipelineInfo
	{
		u32 numRenderTargets = 0;
		TextureFormat rtFormats[8] = { TextureFormat::UNKNOWN };
		TextureFormat dsFormat = TextureFormat::UNKNOWN;

		GeomTopology geomTopology = GeomTopology::UNDEFINED;
		FaceCull faceCull = FaceCull::NONE;

		bool enableDepth = true;

		ShaderHandle vs;
		ShaderHandle ps;

		const LayoutElement* layoutElements = nullptr;
		u32 numElements = 0;
	};

	struct Pipeline
	{
	private:
		friend class Graphics;
		u32 id = 0;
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

	struct GraphicsSettings
	{
	};
	
	class Graphics
	{
	public:
		static GraphicsSettings& GetSettings();

		// TODO
		static TextureFormat GetColorBufferFormat() { return TextureFormat::UNKNOWN; }
		static TextureFormat GetDepthBufferFormat() { return TextureFormat::UNKNOWN; }

		static TextureHandle GetCurrentBackBufferRT() { return TextureHandle(); }
		static TextureHandle GetDepthBuffer() { return TextureHandle(); }

		static void CreateShader(const ShaderInfo& info, ShaderHandle& shader);
		static void CreatePipeline(const PipelineInfo& info, Pipeline& pipeline);

		static void ClearRenderTarget(const TextureHandle& rt, const f32 clearColor[4]);
		static void ClearDepthStencil(const TextureHandle& dt, ClearFlags flags, f32 depth, i32 stencil);

		static void CreateBuffer(const BufferInfo& info, BufferHandle& buffer);
		static void CreateBuffer(const BufferInfo& info, const BufferData& data, BufferHandle& buffer);
		static void UpdateBuffer(const BufferHandle& buffer, const BufferData& data);

		static void SetStaticVariable(const Pipeline& pipeline, ShaderType shaderType, const char* name, const BufferHandle& buffer);
		static void SetPipeline(const Pipeline& pipeline);

		static void SetVertexBuffers(i32 i, i32 count, const BufferHandle* pBuffs, const u64* offset);
		static void SetIndexBuffer(BufferHandle buff, i32 i);

		static void Draw(const DrawAttribs& attribs);
		static void DrawIndexed(const DrawIndexedAttribs& attribs);

	private:
		friend class Application;

		static bool Initialize(void* device);
		static void Reload();
		static void Shutdown();

		static void Render();

		static void NewFrame();
		static void EndFrame();
	};

	class Shader
	{
	public:
		const std::string& GetSource() const { return m_source; }
		void SetSource(const std::string& src) { m_source = src; }

	private:
		std::string m_source;

		ShaderHandle m_shader;
	};

	class Texture
	{
	public:
		i32 channels = 0;
		i32 width = 0;
		i32 height = 0;
		i32 depth = 0;
		std::vector<u8> pixels;

	private:
		TextureHandle texture;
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

	class Mesh
	{
	public:
		Mesh() {}

		Mesh(const std::vector<Vec3>& vertices,
			const std::vector<Vec4>& colors,
			const std::vector<Vec3>& normals,
			const std::vector<Vec3>& tangents,
			const std::vector<Vec2>& uvs,
			const std::vector<i32>& triangles)
			: m_vertices(vertices)
			, m_colors(colors)
			, m_normals(normals)
			, m_tangents(tangents)
			, m_uvs(uvs)
			, m_triangles(triangles)
		{}
		
	private:
		friend class ResourceData<Mesh>;

		std::vector<Vec3> m_vertices;
		std::vector<Vec4> m_colors;
		std::vector<Vec3> m_normals;
		std::vector<Vec3> m_tangents;
		std::vector<Vec2> m_uvs;
		std::vector<i32> m_triangles;

		BufferHandle vbuffers;
		BufferHandle ibuffer;
	};
}