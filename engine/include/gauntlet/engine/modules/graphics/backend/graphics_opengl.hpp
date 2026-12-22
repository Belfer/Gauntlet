#pragma once

#include "gauntlet/engine/modules/graphics.hpp"

#include "gauntlet/engine/containers/string.hpp"
#include "gauntlet/engine/containers/hash_map.hpp"
#include "gauntlet/engine/containers/list.hpp"

#include <glad/glad.h>

// Shader sources get a header at compile time: the newest GLSL ES the context has
// (#version 320 es, 310 es or 300 es), high precision defaults and GAUNTLET_GLSL_ES
// (320, 310 or 300), then one of these to say which stage is being compiled.
#define GLSL_VERT_SHADER "#define VERTEX\n"
#define GLSL_FRAG_SHADER "#define PIXEL\n"

#define GPU_MEMORY_INFO_DEDICATED_VIDMEM_NVX            0x9047
#define GPU_MEMORY_INFO_TOTAL_AVAILABLE_MEMORY_NVX      0x9048
#define GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NVX    0x9049
#define GPU_MEMORY_INFO_EVICTION_COUNT_NVX              0x904A
#define GPU_MEMORY_INFO_EVICTED_MEMORY_NVX              0x904B

#define VBO_FREE_MEMORY_ATI                             0x87FB
#define TEXTURE_FREE_MEMORY_ATI                         0x87FC
#define RENDERBUFFER_FREE_MEMORY_ATI                    0x87FD

#define MAX_BOUND_VERTEX_BUFFERS                        16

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

struct TextureImpl
{
    GLuint texture = 0;
    GLuint sampler = 0;
    GLuint fbo = 0;
    GLuint rbo = 0;

    bool depthOnly = false; // depth texture used as its own render target (e.g. shadow maps)
};

struct ResourceBindingImpl
{
    struct Data
    {
        ShaderType shaderType = ShaderType::UNKNOWN;
        u32 count = 0;
        ResourceBindingType type = ResourceBindingType::UNKNOWN;
        ResourceBindingAccess access = ResourceBindingAccess::STATIC;

        GraphicsHandle handle = INVALID_GRAPHICS_HANDLE;
        u32 offset = 0; // uniform buffers: the bound range (size 0: the whole buffer)
        u32 size = 0;
    };
    HashMap<String, Data> resources;
    u32 version = 0; // bumped when a name is added, so pipelines re-resolve their slots
};

// A pipeline's slot for one entry of a resource binding: resolved once, then reused every draw.
struct ResolvedResource
{
    const ResourceBindingImpl::Data* data = nullptr;
    GLint slot = -1; // uniform buffer binding point or texture unit; -1: not in this shader
};

// One vertex input, kept for contexts without ES 3.1's separate attribute format, where
// it is set again with glVertexAttribPointer whenever its buffer is bound.
struct VertexAttribImpl
{
    GLuint index = 0;
    GLint components = 0;
    GLenum type = 0;
    GLboolean normalized = GL_FALSE;
    bool integer = false;
    GLuint offset = 0;
    GLuint slot = 0;
};

struct PipelineImpl
{
    GLuint program = 0;
    GLuint vao = 0;
    List<VertexAttribImpl> attribs;

    bool cullEnable = true;
    GLenum frontFace = GL_CCW;

    bool depthEnable = true;
    bool depthWrite = true;
    bool blendEnable = true;
    GLenum blendDst = GL_ONE_MINUS_SRC_ALPHA;

    // Slots the shader uses, by name: binding points (shared by every pipeline, so a buffer
    // bound once serves them all) and texture units (this shader's own). -1: not declared.
    HashMap<String, GLint> blockSlots;
    HashMap<String, GLint> textureSlots;
    GLuint textureCount = 0;
    struct Resolved { u32 version = ~0u; List<ResolvedResource> entries; };
    HashMap<GraphicsHandle, Resolved> resolved; // per resource binding

    // Vertex array state, kept with the pipeline that owns the array.
    GLuint vertexBuffers[MAX_BOUND_VERTEX_BUFFERS] = {};
    GLuint indexBuffer = 0;
};

class GraphicsOpenGL
{
public:
    static GLuint GetTextureHandle(GraphicsHandle texture);
};