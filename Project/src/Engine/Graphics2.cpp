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

#define MAX_BOUND_VERTEX_BUFFERS 16

using namespace Engine;

struct ShaderImpl
{
    GLuint handle = 0;
};

struct BufferImpl
{
    GLuint handle = 0;
    GLenum target = 0;
    GLenum usage = 0;
    GLsizei stride = 0;
};

struct PipelineImpl
{
    GLuint program = 0;
    GLuint vao = 0;
};

static std::unordered_map<u32, ShaderImpl> s_shaders;
static std::unordered_map<u32, BufferImpl> s_buffers;
static std::unordered_map<u32, PipelineImpl> s_pipelines;

void Graphics2::Initialize()
{
}

void Graphics2::Shutdown()
{
}

static bool CompileShader(GLuint& shader, GLenum type, const GLchar* source)
{
    GLint status;

    if (!source)
    {
        Log::Error("Failed to compile empty shader");
        return false;
    }

    shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);

    glCompileShader(shader);

    //#if defined(DEBUG)
    GLint log_length = 0;
    glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &log_length);
    if (log_length > 1)
    {
        GLchar* log = static_cast<GLchar*>(malloc(log_length));
        glGetShaderInfoLog(shader, log_length, &log_length, log);
        if (log) Log::Error("Program compile log: {}", log);
        free(log);
    }
    //#endif

    glGetShaderiv(shader, GL_COMPILE_STATUS, &status);
    if (status == 0)
    {
        glDeleteShader(shader);
        return false;
    }

    return true;
}

static bool LinkProgram(GLuint program)
{
    GLint status;

    glLinkProgram(program);

    //#if defined(DEBUG)
    GLint logLength = 0;
    glGetProgramiv(program, GL_INFO_LOG_LENGTH, &logLength);
    if (logLength > 1)
    {
        GLchar* log = static_cast<GLchar*>(malloc(logLength));
        glGetProgramInfoLog(program, logLength, &logLength, log);
        if (log) Log::Error("Program link log: {}", log);
        free(log);
    }
    //#endif

    glGetProgramiv(program, GL_LINK_STATUS, &status);
    return status != 0;
}

void Graphics2::CreateShader(const ShaderInfo& info, Shader2& shader)
{
    std::string header;
    GLenum shader_type = 0;

    switch (info.shaderType)
    {
    case ShaderType::VERTEX:
        header = GLSL_VERT_SHADER;
        shader_type = GL_VERTEX_SHADER;
        break;
    case ShaderType::PIXEL:
        header = GLSL_FRAG_SHADER;
        shader_type = GL_FRAGMENT_SHADER;
        break;

    default:
        Log::Error("Shader type not supported!");
        return;
    }

    auto src = header + info.source;
    const char* const psrc = src.c_str();

    GLuint shader_handle = 0;
    GLboolean ret = CompileShader(shader_handle, shader_type, psrc);
    if (!ret)
    {
        Log::Error("Renderer failed to compile shader!");
        return;
    }

    shader.id = shader_handle;

    ShaderImpl shader_impl;
    shader_impl.handle = shader_handle;
    s_shaders.insert(std::make_pair(shader_handle, shader_impl));
}

static GLenum GetValueType(ValueType vt)
{
    switch (vt)
    {
    case ValueType::FLOAT32: return GL_FLOAT;
        break;

    default:
        Log::Error("Value type not supported!");
        return 0;
    }
}

void Graphics2::CreatePipeline(const PipelineInfo& info, Pipeline& pipeline)
{
    const auto& vert_shader = s_shaders[info.vs.id];
    const auto& pixel_shader = s_shaders[info.ps.id];

    GLuint program_handle = glCreateProgram();

    glAttachShader(program_handle, vert_shader.handle);
    glAttachShader(program_handle, pixel_shader.handle);

    if (!LinkProgram(program_handle))
    {
        glDeleteProgram(program_handle);

        Log::Error("Renderer failed to link shader program!");
        return;
    }

    GLuint vao_handle;

    glGenVertexArrays(1, &vao_handle);
    glBindVertexArray(vao_handle);

    for (i32 i = 0; i < info.numElements; i++)
    {
        const auto& elem = info.layoutElements[i];
        
        glEnableVertexAttribArray(elem.inputIndex);
        glVertexAttribFormat(elem.inputIndex, elem.numComponents, GetValueType(elem.valueType), elem.isNormalized, elem.relativeOffset);
        glVertexAttribBinding(elem.inputIndex, elem.bufferSlot);
    }

    glBindVertexArray(0);

    pipeline.id = program_handle;

    PipelineImpl pipeline_impl;
    pipeline_impl.program = program_handle;
    pipeline_impl.vao = vao_handle;
    s_pipelines.insert(std::make_pair(program_handle, pipeline_impl));
}

void Graphics2::ClearRenderTarget(const Texture2& rt, const float clearColor[4])
{
    glClearColor(clearColor[0], clearColor[1], clearColor[2], clearColor[3]);
    glClear(GL_COLOR_BUFFER_BIT);
}

void Graphics2::ClearDepthStencil(const Texture2& dt, ClearFlags flags, float depth, int stencil)
{
    GLbitfield mask = GL_DEPTH_BUFFER_BIT;
    glClear(mask);
}

static bool GetBufferInfo(const BufferInfo& info, GLenum& target, GLenum& usage)
{
    switch (info.bindFlags)
    {
    case BindFlags::VERTEX_BUFFER:
        target = GL_ARRAY_BUFFER;
        break;

    case BindFlags::INDEX_BUFFER:
        target = GL_ELEMENT_ARRAY_BUFFER;
        break;

    case BindFlags::UNIFORM_BUFFER:
        target = GL_UNIFORM_BUFFER;
        break;

    default:
        Log::Error("Bind flag not supported!");
        return false;
    }

    switch (info.usage)
    {
    case UsageFlags::IMMUTABLE:
        usage = GL_STATIC_DRAW;
        break;

    case UsageFlags::DEFAULT:
        usage = GL_DYNAMIC_DRAW;
        break;

    case UsageFlags::DYNAMIC:
        usage = GL_STREAM_DRAW;
        break;

    default:
        Log::Error("Usage flag not supported!");
        return false;
    }
}

void Graphics2::CreateBuffer(const BufferInfo& info, Buffer& buffer)
{
    GLenum target = 0;
    GLenum usage = 0;
    if (!GetBufferInfo(info, target, usage))
        return;

    GLuint buffer_handle;
    glGenBuffers(1, &buffer_handle);

    buffer.id = buffer_handle;

    BufferImpl buffer_impl;
    buffer_impl.handle = buffer_handle;
    buffer_impl.target = target;
    buffer_impl.usage = usage;
    buffer_impl.stride = info.strideBytes;
    s_buffers.insert(std::make_pair(buffer_handle, buffer_impl));
}

void Graphics2::CreateBuffer(const BufferInfo& info, const BufferData& data, Buffer& buffer)
{
    GLenum target = 0;
    GLenum usage = 0;
    if (!GetBufferInfo(info, target, usage))
        return;

    GLuint buffer_handle;
    glGenBuffers(1, &buffer_handle);

    glBindBuffer(target, buffer_handle);
    glBufferData(target, data.dataSize, data.pData, usage);
    glBindBuffer(target, 0);

    buffer.id = buffer_handle;

    BufferImpl buffer_impl;
    buffer_impl.handle = buffer_handle;
    buffer_impl.target = target;
    buffer_impl.usage = usage;
    buffer_impl.stride = info.strideBytes;

    s_buffers.insert(std::make_pair(buffer_handle, buffer_impl));
}

void Graphics2::UpdateBuffer(const Buffer& buffer, const BufferData& data)
{
    const auto& buffer_impl = s_buffers[buffer.id];

    glBindBuffer(buffer_impl.target, buffer_impl.handle);
    glBufferData(buffer_impl.target, data.dataSize, data.pData, buffer_impl.usage);
    glBindBuffer(buffer_impl.target, 0);
}

void Graphics2::SetVertexBuffers(i32 i, i32 count, const Buffer* pBuffs, const u64* offset)
{
    static GLuint s_tmp_buffers[MAX_BOUND_VERTEX_BUFFERS];
    static GLintptr s_tmp_offset[MAX_BOUND_VERTEX_BUFFERS];
    static GLsizei s_tmp_strides[MAX_BOUND_VERTEX_BUFFERS];
    for (i32 i = 0; i < count; i++)
    {
        const auto& buffer_impl = s_buffers[pBuffs[i].id];
        s_tmp_buffers[i] = buffer_impl.handle;
        s_tmp_offset[i] = 0;
        s_tmp_strides[i] = buffer_impl.stride;
    }
    glBindVertexBuffers(i, count, s_tmp_buffers, s_tmp_offset, s_tmp_strides);
}

void Graphics2::SetIndexBuffer(Buffer buff, i32 i)
{
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, s_buffers[buff.id].handle);
}

void Graphics2::SetStaticVariable(const Pipeline& pipeline, ShaderType shaderType, const char* name, const Buffer& buffer)
{
    const auto& pipeline_impl = s_pipelines[pipeline.id];
    const auto& buffer_impl = s_buffers[buffer.id];

    GLuint index = glGetUniformBlockIndex(pipeline_impl.program, name);
    glUniformBlockBinding(pipeline_impl.program, index, 0);

    glBindBufferRange(buffer_impl.target, 0, buffer_impl.handle, 0, buffer_impl.stride);
}

void Graphics2::SetPipeline(const Pipeline& pipeline)
{
    const auto& pipeline_impl = s_pipelines[pipeline.id];

    glUseProgram(pipeline_impl.program);
    glBindVertexArray(pipeline_impl.vao);
}

void Graphics2::Draw(const DrawAttribs& attribs)
{
}

void Graphics2::DrawIndexed(const DrawIndexedAttribs& attribs)
{
    //glDisable(GL_CULL_FACE);
    //glFrontFace(GL_CW);

    glDrawElements(GL_TRIANGLES, attribs.numIndices, GL_UNSIGNED_INT, 0);
}