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

	struct Shader2
	{
	private:
		friend class Graphics2;
		u32 id = 0;
	};

	struct Texture2
	{
	private:
		friend class Graphics2;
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

	struct Buffer
	{
	private:
		friend class Graphics2;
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

		Shader2 vs;
		Shader2 ps;

		const LayoutElement* layoutElements = nullptr;
		u32 numElements = 0;
	};

	struct Pipeline
	{
	private:
		friend class Graphics2;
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

	class Graphics2
	{
	public:
		static void Initialize();
		static void Shutdown();

		// TODO
		static TextureFormat GetColorBufferFormat() { return TextureFormat::UNKNOWN; }
		static TextureFormat GetDepthBufferFormat() { return TextureFormat::UNKNOWN; }

		static Texture2 GetCurrentBackBufferRT() { return Texture2(); }
		static Texture2 GetDepthBuffer() { return Texture2(); }

		static void CreateShader(const ShaderInfo& info, Shader2& shader);
		static void CreatePipeline(const PipelineInfo& info, Pipeline& pipeline);

		static void ClearRenderTarget(const Texture2& rt, const f32 clearColor[4]);
		static void ClearDepthStencil(const Texture2& dt, ClearFlags flags, f32 depth, i32 stencil);

		static void CreateBuffer(const BufferInfo& info, Buffer& buffer);
		static void CreateBuffer(const BufferInfo& info, const BufferData& data, Buffer& buffer);
		static void UpdateBuffer(const Buffer& buffer, const BufferData& data);

		static void SetStaticVariable(const Pipeline& pipeline, ShaderType shaderType, const char* name, const Buffer& buffer);
		static void SetPipeline(const Pipeline& pipeline);

		static void SetVertexBuffers(i32 i, i32 count, const Buffer* pBuffs, const u64* offset);
		static void SetIndexBuffer(Buffer buff, i32 i);

		static void Draw(const DrawAttribs& attribs);
		static void DrawIndexed(const DrawIndexedAttribs& attribs);
	};


	/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////


	ENUM(Primitive, int, NONE = 0, POINTS = 1, LINES = 2, TRIANGLES = 3);

	ENUM(ShaderParamType, int, FLOAT = 0, VEC4 = 1, COLOR = 2, TEXTURE_2D = 3);

	struct ShaderParamInfo
	{
		std::string name = "";
		ShaderParamType type = ShaderParamType::TEXTURE_2D;
	};

	class Shader
	{
	public:
		inline const std::string& GetSource() const { return m_source; }
		inline void SetSource(const std::string& source) { m_source = source; }

		inline const std::vector<ShaderParamInfo>& GetParams() const { return m_params; }
		inline void SetParams(const std::vector<ShaderParamInfo>& params) { m_params = params; }

	private:
		friend class Graphics;

		std::string m_source;
		std::vector<ShaderParamInfo> m_params;

		u32 id = -1;
	};

	class Texture
	{
	private:
		friend class Graphics;
		u32 id = -1;
	};

	class Texture2D : public Texture
	{
	public:
		i32 width = 0;
		i32 height = 0;
		i32 channels = 0;
		std::vector<unsigned char> pixels;
	};

	ENUM(CubemapMode, int, SIX_SIDED);

	class Cubemap : public Texture
	{
	public:
		CubemapMode mode = CubemapMode::SIX_SIDED;

		Resource<Texture2D> rightPx;
		Resource<Texture2D> leftNx;
		Resource<Texture2D> topPy;
		Resource<Texture2D> bottomNy;
		Resource<Texture2D> frontPz;
		Resource<Texture2D> backNz;

		i32 width = 0;
		i32 height = 0;
		i32 channels = 0;
	};

	class Model
	{
	public:
		struct Vertex
		{
			Vec4 position = Vec4(0, 0, 0, 1);
			Vec4 normal = Vec4(0, 0, 0, 1);
			Vec4 tangent = Vec4(0, 0, 0, 1);
			Vec4 bitangent = Vec4(0, 0, 0, 1);

			Vec2 texcoord0 = Vec2(0, 0);
			Vec2 texcoord1 = Vec2(0, 0);
			Vec2 texcoord2 = Vec2(0, 0);
			Vec2 texcoord3 = Vec2(0, 0);
			Vec4 bones = Vec4(-1, -1, -1, -1);
			Vec4 weights = Vec4(0, 0, 0, 0);
		};

		struct Triangle
		{
			u16 a = 0;
			u16 b = 0;
			u16 c = 0;
		};

		struct Material
		{
			Vec4 diffuse = Vec4(1.0f, 1.0f, 1.0f, 1.0f);

			f32 metallic = 0.1f;
			f32 roughness = 0.9f;
			f32 ao = 0.5f;
			f32 animationFrames = 0;

			Resource<Texture2D> albedoMap;
			Resource<Texture2D> normalMap;
			Resource<Texture2D> emmisionMap;
			i32 animationIdx = -1;

			Resource<Texture2D> metallicMap;
			Resource<Texture2D> roughnessMap;
			Resource<Texture2D> aoMap;
			i32 animationTime = 0;
		};

		struct Bone
		{
			std::size_t idx = 0;
			Mat4 offset = Mat4::Identity();
		};

		struct Armature
		{
			std::unordered_map<std::string, Bone> bones;
		};

		struct Animation
		{
			f32 duration = 0.f;
			f32 speed = 0.f;
			std::unordered_map<std::string, std::vector<Mat4>> keyframes;
		};

		struct Mesh
		{
			i32 materialIdx = -1;

			std::vector<Vertex> vertices;
			std::vector<Triangle> triangles;

			Armature armature;
		};

		std::vector<Mesh> meshes;
		std::vector<Material> materials;
		std::vector<Animation> animations;

	private:
		friend class Graphics;

		struct Part
		{
			u32 primCount = 0;
			u32 firstIndex = 0;
			u32 baseVertex = 0;
		};
		std::vector<Part> parts;
	};

	class Material
	{
	public:
		inline const Resource<Shader>& GetShader() const { return m_shader; }
		inline void SetShader(const Resource<Shader>& shader) { m_shader = shader; }

		inline f32 GetFloat(const std::string& name) { return m_floats[name]; }
		inline void SetFloat(const std::string& name, f32 v) { m_floats[name] = v; }

		inline const Vec4& GetVec4(const std::string& name) { return m_vec4s[name]; }
		inline void SetVec4(const std::string& name, const Vec4& v) { m_vec4s[name] = v; }

		inline const Color& GetColor(const std::string& name) { return m_colors[name]; }
		inline void SetColor(const std::string& name, const Color& v) { m_colors[name] = v; }

		inline const Resource<Texture2D>& GetTexture2D(const std::string& name) { return m_textures2d[name]; }
		inline void SetTexture2D(const std::string& name, const Resource<Texture2D>& v) { m_textures2d[name] = v; }

	private:
		friend struct MaterialSerial;

		Resource<Shader> m_shader;
		std::unordered_map<std::string, f32> m_floats;
		std::unordered_map<std::string, Vec4> m_vec4s;
		std::unordered_map<std::string, Color> m_colors;
		std::unordered_map<std::string, Resource<Texture2D>> m_textures2d;
	};

	struct Light
	{
		Vec4 position = Vec4(0, -1, 0, 0);
		Vec4 color = Vec4(1, 1, 1, 1);
		Vec4 pad0;
		Vec4 pad1;
	};

	struct GraphicsSettings
	{
		Resource<Material> skybox;

		Resource<Shader> screenShader;
		Resource<Shader> irrConvShader;
		Resource<Shader> prefilterShader;
		Resource<Shader> brdfShader;
	};
	
	class Graphics
	{
	public:
		static GraphicsSettings& GetSettings();

		static bool CreateShader(Shader& shader);
		//static void DestroyShader(Shader& shader);

		static bool CreateTexture2D(Texture2D& texture);
		//static void DestroyTexture2D(Texture2D& texture);

		static bool CreateCubemap(Cubemap& cubemap);
		//static void DestroyCubemap(Cubemap& cubemap);

		static bool CreateMesh(Model& model);
		//static void DestroyModel(Model& model);

		static void BatchBegin();
		static void BatchInstance(const Mat4& matrix, Material& material);
		static void BatchDraw(const Model& model, int count);
		static void BatchEnd();

		static void DrawBegin(const Shader& shader);
		static void DrawSetFloat(int id, float v);
		static void DrawSetVec2(int id, const Vec2& v);
		static void DrawSetVec3(int id, const Vec3& v);
		static void DrawSetVec4(int id, const Vec4& v);
		static void DrawSetMat4(int id, const Mat4& v);
		static void DrawBindTexture2D(int id, int i, const Texture2D& texture);
		static void DrawBindCubemap(int id, int i, const Cubemap& cubemap);
		static void DrawEnd(Primitive p);

		static Cubemap ConvoluteEnvMap(const Shader& shader, const Cubemap& cubemap, int resolution);
		static Cubemap PrefilterEnvMap(const Shader& shader, const Cubemap& cubemap, int resolution);
		static Texture2D GenBrdfLut(const Shader& shader, int resolution);

		static void DrawScreen(const Shader& shader, const Texture2D& texture);
		static void DrawSkybox(const Shader& shader, const Cubemap& cubemap, const Mat4& view, const Mat4& proj);

	private:
		friend class Application;

		static bool Initialize(void* device);
		static void Reload();
		static void Shutdown();

		static void Render();

		static void NewFrame();
		static void EndFrame();
	};
}