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
//
//// Use this to debug gles calls on gl4
////#define EMULATE_GL_ES
//
//#if defined WIN32
//#define GL_BACKEND
//#if defined EMULATE_GL_ES
//#define GLSL_VERSION "#version 460 core\n#define EMULATE_GL_ES\n"
//#else
//#define GLSL_VERSION "#version 460 core\n#define GLSL\n"
//#endif
//
//#elif defined __arm__
//#define GLES_BACKEND
//#define IMGUI_IMPL_OPENGL_ES3
//#define GLSL_VERSION "#version 310 es\n"
//#endif
//
//#if defined GLES_BACKEND || defined EMULATE_GL_ES
//#define MAX_TEXTURE_SIZE 128
//#define MAX_TEXTURE_COUNT 64
//#endif
//
//#include <backends/imgui_impl_glfw.h>
//#include <backends/imgui_impl_opengl3.h>
//
//#define GLSL_VERT_SHADER GLSL_VERSION"#define VERT_SHADER\n"
//#define GLSL_FRAG_SHADER GLSL_VERSION"#define FRAG_SHADER\n"
//
//#define ENGINE_GRAPHICS_TEXTURE_BLACK 0
//#define ENGINE_GRAPHICS_TEXTURE_WHITE 1
//#define ENGINE_GRAPHICS_TEXTURE_BLUE 2

using namespace Engine;

void Graphics::CreateShader2(const ShaderInfo& info, Shader2& shader)
{
}

void Graphics::CreatePipeline(const PipelineInfo& info, Pipeline& pipeline)
{
}

void Graphics::ClearRenderTarget(const Texture2& rt, const float clearColor[4])
{
}

void Graphics::ClearDepthStencil(const Texture2& dt, ClearFlags flags, float depth, int stencil)
{
}

void Graphics::CreateBuffer(const BufferInfo& info, Buffer& buffer)
{
}

void Graphics::CreateBuffer(const BufferInfo& info, const BufferData& data, Buffer& buffer)
{
}

void Graphics::SetPipeline(const Pipeline& pipeline)
{
}

void Graphics::Draw(const DrawAttribs& attribs)
{
}

void Graphics::DrawIndexed(const DrawIndexedAttribs& attribs)
{
}