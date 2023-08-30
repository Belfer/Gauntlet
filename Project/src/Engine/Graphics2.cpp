#include "Engine/Graphics.hpp"
#include "Engine/Log.hpp"
#include "Engine/Guard.hpp"
#include "Engine/Window.hpp"
#include "Engine/File.hpp"
#include "Engine/Profiler.hpp"

#include <glad/glad.h>
#include <GLFW/glfw3.h>

//#define STB_IMAGE_IMPLEMENTATION
//#define STB_IMAGE_RESIZE_IMPLEMENTATION
//#include <stb_image.h>
//#include <stb_image_resize.h>
////#include <assimp/Importer.hpp>
////#include <assimp/scene.h>
////#include <assimp/postprocess.h>
//#include <cstring>
//#include <fstream>
//#include <sstream>

// Use this to debug gles calls on gl4
//#define EMULATE_GL_ES

#if defined WIN32
#define GL_BACKEND
#if defined EMULATE_GL_ES
#define GLSL_VERSION "#version 460 core\n#define EMULATE_GL_ES\n"
#else
#define GLSL_VERSION "#version 460 core\n#define GLSL\n"
#endif

#elif defined __arm__
#define GLES_BACKEND
#define IMGUI_IMPL_OPENGL_ES3
#define GLSL_VERSION "#version 310 es\n"
#endif

#define GLSL_VERT_SHADER GLSL_VERSION"#define VERT_SHADER\n"
#define GLSL_FRAG_SHADER GLSL_VERSION"#define FRAG_SHADER\n"

using namespace Engine;

void Graphics2::CreateShader(const ShaderInfo& info, Shader2& shader)
{
}

void Graphics2::CreatePipeline(const PipelineInfo& info, Pipeline& pipeline)
{
}

void Graphics2::ClearRenderTarget(const Texture2& rt, const float clearColor[4])
{
}

void Graphics2::ClearDepthStencil(const Texture2& dt, ClearFlags flags, float depth, int stencil)
{
}

void Graphics2::CreateBuffer(const BufferInfo& info, Buffer& buffer)
{
}

void Graphics2::CreateBuffer(const BufferInfo& info, const BufferData& data, Buffer& buffer)
{
}

void Graphics2::SetPipeline(const Pipeline& pipeline)
{
}

void Graphics2::SetVertexBuffers(i32 i, i32 count, const Buffer* pBuffs, const u64* offset)
{
}

void Graphics2::SetIndexBuffer(Buffer buff, i32 i)
{
}

void Graphics2::Draw(const DrawAttribs& attribs)
{
}

void Graphics2::DrawIndexed(const DrawIndexedAttribs& attribs)
{
}