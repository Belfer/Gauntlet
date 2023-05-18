#pragma once

#include "Engine/Math.hpp"
#include "Engine/Utils.hpp"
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
			int a = 0;
			int b = 0;
			int c = 0;
		};

		struct Material
		{
			glm::vec4 diffuse = glm::vec4(1.0f);

			Resource<TextureData> diffuseMap;
			Resource<TextureData> normalMap;
			Resource<TextureData> emmisionMap;

			f32 metallic = 0.1f;
			f32 roughness = 0.9f;
			f32 ao = 0.5f;

			Resource<TextureData> metallicMap;
			Resource<TextureData> roughnessMap;
			Resource<TextureData> aoMap;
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

	struct DrawData
	{
		glm::mat4 matrix = glm::mat4(1.0f);

		glm::vec4 diffuse = glm::vec4(1.0f, 1.0f, 1.0f, 1.0f);

		f32 diffuseMap = -1;
		f32 normalMap = -1;
		f32 emmisionMap = -1;
		f32 animationIdx = -1;

		f32 metallic = 0.5f;
		f32 roughness = 0.5f;
		f32 ao = 0.5f;
		f32 animationFrames = 0;

		f32 metallicMap = -1;
		f32 roughnessMap = -1;
		f32 aoMap = -1;
		f32 animationTime = 0;
	};

	ENUM_STRUCT(Primitive, int, NONE = 0, POINTS = 1, LINES = 2, TRIANGLES = 3);

	struct Shader
	{
		Resource<ShaderData> data;
		unsigned id = 0;
	};

	struct Texture
	{
		Resource<TextureData> data;
		unsigned id = 0;
	};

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
		static int LoadModel(const char* filename);
		static int LoadModelRes(const Resource<ModelData>& res);

		static void BatchBegin();
		static void BatchInstance(const Mat4& m, const Mat4& e);
		static void BatchDraw(int modelId, int count);
		static void BatchEnd();

		static void DrawBegin(int shaderId);
		static void DrawSetFloat(int i, float v);
		static void DrawSetVec2(int i, const Vec2& v);
		static void DrawSetVec3(int i, const Vec3& v);
		static void DrawSetVec4(int i, const Vec4& v);
		static void DrawSetMat4(int i, const Mat4& v);
		static void DrawEnd(Primitive p);

		static void Reset();

	private:
		friend class Application;

		static bool Initialize(void* device);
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