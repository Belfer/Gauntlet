#pragma once

#include "Engine/Math.hpp"
#include "Engine/Enum.hpp"
#include "Engine/Resource.hpp"

#include <string>
#include <vector>
#include <array>
#include <unordered_map>

namespace Engine
{
	struct ShaderData
	{
		std::string source;
	};

	struct TextureData
	{
		i32 width = 0;
		i32 height = 0;
		i32 channels = 0;
		std::vector<unsigned char> pixels;
	};

	struct ModelData
	{
		struct Vertex
		{
			glm::vec4 position = glm::vec4(0, 0, 0, 1);
			glm::vec4 normal = glm::vec4(0, 0, 0, 1);
			glm::vec4 tangent = glm::vec4(0, 0, 0, 1);
			glm::vec4 bitangent = glm::vec4(0, 0, 0, 1);

			glm::vec2 texcoord0 = glm::vec2(0);
			glm::vec2 texcoord1 = glm::vec2(0);
			glm::vec2 texcoord2 = glm::vec2(0);
			glm::vec2 texcoord3 = glm::vec2(0);
			glm::vec4 bones = glm::vec4(-1);
			glm::vec4 weights = glm::vec4(0);
		};

		struct Triangle
		{
			u16 a = 0;
			u16 b = 0;
			u16 c = 0;
		};

		struct Material
		{
			glm::vec4 diffuse = glm::vec4(1.0f);

			f32 metallic = 0.1f;
			f32 roughness = 0.9f;
			f32 ao = 0.5f;
			f32 animationFrames = 0;

			Resource<TextureData> albedoMap;
			Resource<TextureData> normalMap;
			Resource<TextureData> emmisionMap;
			i32 animationIdx = -1;

			Resource<TextureData> metallicMap;
			Resource<TextureData> roughnessMap;
			Resource<TextureData> aoMap;
			i32 animationTime = 0;
		};

		struct Bone
		{
			std::size_t idx = 0;
			glm::mat4 offset = glm::mat4(1);
		};

		struct Armature
		{
			std::unordered_map<std::string, Bone> bones;
		};

		struct Animation
		{
			f32 duration = 0.f;
			f32 speed = 0.f;
			std::unordered_map<std::string, std::vector<glm::mat4>> keyframes;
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
	};

	ENUM_STRUCT(Primitive, int, NONE = 0, POINTS = 1, LINES = 2, TRIANGLES = 3);

	struct Model
	{
		Resource<ModelData> data;

		struct Part
		{
			unsigned primCount = 0;
			unsigned firstIndex = 0;
			unsigned baseVertex = 0;
		};
		std::vector<Part> parts;
	};

	class Graphics
	{
	public:
		static int LoadShader(const char* filename);
		static int LoadShaderRes(const Resource<ShaderData>& res);
		static int LoadTexture(const char* filename);
		static int LoadTextureRes(const Resource<TextureData>& res);
		static int LoadCubemap(const std::array<const char*, 6>& filenames);
		static int LoadCubemapRes(const std::array<Resource<TextureData>, 6>& resArray);
		static int LoadModel(const char* filename);
		static int LoadModelRes(const Resource<ModelData>& res);

		static void BatchBegin();
		static void BatchInstance(const Mat4& matrix, const Vec4& diffuse, const Vec4& pbr, const Vec4i& maps, const Vec4i& mapsPbr);
		static void BatchDraw(int modelId, int count);
		static void BatchEnd();

		static void DrawBegin(int shaderId);
		static void DrawSetFloat(int loc, float v);
		static void DrawSetVec2(int loc, const Vec2& v);
		static void DrawSetVec3(int loc, const Vec3& v);
		static void DrawSetVec4(int loc, const Vec4& v);
		static void DrawSetMat4(int loc, const Mat4& v);
		static void DrawBindTexture(int i, int loc, int id);
		//static void DrawBindTextureArray(int i, int loc, int id);
		static void DrawBindCubemap(int loc, int i, int id);
		static void DrawEnd(Primitive p);

		static int ConvoluteEnvMap(int shaderId, int cubemapId, int resolution);
		static int PrefilterEnvMap(int shaderId, int cubemapId, int resolution);
		static int GenBrdfLut(int shaderId, int resolution);

		static void DrawScreen(int shaderId, int textureId);
		static void DrawSkybox(int shaderId, int cubemapId, const Mat4& view, const Mat4& proj);

	private:
		friend class Application;

		static bool Initialize(void* device);
		static void Reload();
		static void Shutdown();

		static void Render();

		static void NewFrame();
		static void EndFrame();
	};

	//class DebugDraw
	//{
	//public:
	//
	//private:
	//	friend class Application;
	//
	//	static bool Initialize();
	//	static void Shutdown();
	//
	//	static void Render();
	//};
}