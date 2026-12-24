#include "gauntlet/engine/modules/graphics/backend/graphics_opengl.hpp"

#include "gauntlet/engine/core/file.hpp"
#include "gauntlet/engine/core/macros.hpp"
#include "gauntlet/engine/core/profiler.hpp"
#include "gauntlet/engine/modules/window.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <cstdlib>

// TODO: Temp should be replaced by Window.hpp completely
#include <SDL.h>

constexpr float MAX_LOAD_FACTOR = 0.75f;

static HashMap<GraphicsHandle, ShaderImpl> s_shaders;
static HashMap<GraphicsHandle, BufferImpl> s_buffers;
static HashMap<GraphicsHandle, TextureImpl> s_textures;
static HashMap<GraphicsHandle, ResourceBindingImpl> s_resources;
static HashMap<GraphicsHandle, PipelineImpl> s_pipelines;

// What the context has beyond plain OpenGL ES 3.0, read once at start-up. Each feature
// has a fallback that works on ES 3.0 alone.
struct GlCaps
{
    int esVersion = 300;          // 320, 310 or 300
    bool attribBinding = false;   // ES 3.1: glVertexAttribFormat/Binding, glBindVertexBuffer
    bool floatTargets = false;    // ES 3.2 or EXT_color_buffer_(half_)float: RGBA16F render targets
    bool debugOutput = false;     // ES 3.2 or KHR_debug: driver messages in the log
    bool bc1 = false;             // EXT_texture_compression_s3tc (or _dxt1)
    bool rgtc = false;            // EXT_texture_compression_rgtc: BC4, BC5
    bool bptc = false;            // EXT_texture_compression_bptc: BC7
};
static GlCaps s_caps;
static String s_glslHeader;
static PipelineImpl* s_currentPipeline = nullptr;
static GraphicsHandle s_currentPipelineHandle = INVALID_GRAPHICS_HANDLE;

// What the driver has bound, so calls that would change nothing are never sent. On drivers
// behind a translation layer (Chrome OS, ANGLE, virtualised GL) every call costs real time.
// UNKNOWN entries are always sent; InvalidateState marks everything unknown.
static constexpr GLuint UNKNOWN = 0xFFFFFFFFu;
static constexpr u32 MAX_UBO_SLOTS = 72;
static constexpr u32 MAX_TEXTURE_UNITS = 32;
struct GlState
{
    GLuint cull, frontFace, depthTest, depthMask, blend, blendDst, program, vao, copyWrite;
    GLuint ubo[MAX_UBO_SLOTS];
    GLuint uboOffset[MAX_UBO_SLOTS];
    GLuint uboSize[MAX_UBO_SLOTS];
    GLuint activeUnit;
    GLuint texture[MAX_TEXTURE_UNITS];
    GLuint sampler[MAX_TEXTURE_UNITS];
};
static GlState s_gl;
static HashMap<String, GLint> s_blockSlots; // uniform block name -> binding point, for every shader
static GLint s_maxUboSlots = 24;
static GLint s_maxTextureUnits = 16;

static void InvalidateGlState()
{
    memset(&s_gl, 0xFF, sizeof(s_gl));
    s_currentPipeline = nullptr;
    s_currentPipelineHandle = INVALID_GRAPHICS_HANDLE;
}

// Texture uploads bind on the active unit; whatever was cached there is gone.
static void ForgetActiveTexture()
{
    if (s_gl.activeUnit < MAX_TEXTURE_UNITS)
        s_gl.texture[s_gl.activeUnit] = UNKNOWN;
}

static void SetCap(GLenum cap, GLuint& cached, bool on)
{
    if (cached == (GLuint)on)
        return;
    cached = on;
    on ? glEnable(cap) : glDisable(cap);
}

void Graphics::InvalidateState()
{
    InvalidateGlState();
}

static GLuint g_debugVao = 0;
static GLuint g_debugVbo = 0;
static GLuint g_debugShader = 0;

template <typename T>
static T& GetImpl(GraphicsHandle handle, HashMap<GraphicsHandle, T>& map)
{
    auto it = map.find(handle);
    GAUNTLET_ENSURE(it != map.end());
    return it->second;
}

GLuint GraphicsOpenGL::GetTextureHandle(GraphicsHandle texture)
{
    const auto& texture_impl = GetImpl(texture, s_textures);
    return texture_impl.texture;
}


template <typename T>
void RebalanceMap(std::unordered_map<GraphicsHandle, T>& map)
{
    if (map.load_factor() > MAX_LOAD_FACTOR)
    {
        size_t newCount = map.bucket_count() * 2;
        map.rehash(newCount);
    }
}

static void PrintGlInfo()
{
    GAUNTLET_LOGI("Renderer: {}", (const char*)glGetString(GL_RENDERER));
    GAUNTLET_LOGI("OpenGL ES version: {}", (const char*)glGetString(GL_VERSION));
    GAUNTLET_LOGI("GLSL ES version: {}", (const char*)glGetString(GL_SHADING_LANGUAGE_VERSION));

    i32 numOfExtensions = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &numOfExtensions);
    String extensions;
    for (i32 i = 0; i < numOfExtensions; i++)
    {
        extensions += i ? " " : "";
        extensions += (const char*)glGetStringi(GL_EXTENSIONS, i);
    }
    GAUNTLET_LOGD("{} GL extensions: {}", numOfExtensions, extensions);
}

static void APIENTRY OnGlDebugMessage(GLenum source, GLenum type, GLuint id, GLenum severity, GLsizei length, const GLchar* message, const void* userParam)
{
    if (severity == GL_DEBUG_SEVERITY_NOTIFICATION)
        return;
    if (type == GL_DEBUG_TYPE_PERFORMANCE)
        GAUNTLET_LOGD("GL: {}", message);
    else if (type == GL_DEBUG_TYPE_ERROR || severity == GL_DEBUG_SEVERITY_HIGH)
        GAUNTLET_LOGE("GL: {}", message);
    else
        GAUNTLET_LOGW("GL: {}", message);
}

static void DetectCaps()
{
    s_caps.esVersion = GLAD_GL_ES_VERSION_3_2 ? 320 : GLAD_GL_ES_VERSION_3_1 ? 310 : 300;

    // GAUNTLET_GLES=3.0 (or 3.1) makes the renderer act as if that is all the context has,
    // without extensions, to test the fallbacks on a driver that always gives 3.2.
    bool useExtensions = true;
    if (const char* cap = getenv("GAUNTLET_GLES"))
    {
        int major = 3, minor = 2;
        if (sscanf(cap, "%d.%d", &major, &minor) == 2 && major * 100 + minor * 10 < s_caps.esVersion)
        {
            s_caps.esVersion = std::max(300, major * 100 + minor * 10);
            useExtensions = false;
            GAUNTLET_LOGW("GAUNTLET_GLES={}: limited to OpenGL ES {} without extensions", cap, cap);
        }
    }

    const bool es31 = s_caps.esVersion >= 310;
    const bool es32 = s_caps.esVersion >= 320;
    s_caps.attribBinding = es31;
    s_caps.floatTargets = es32 || (useExtensions && (GLAD_GL_EXT_color_buffer_float || GLAD_GL_EXT_color_buffer_half_float));
    s_caps.debugOutput = es32 || (useExtensions && GLAD_GL_KHR_debug);
    s_caps.bc1 = useExtensions && (GLAD_GL_EXT_texture_compression_s3tc || GLAD_GL_EXT_texture_compression_dxt1);
    s_caps.rgtc = useExtensions && GLAD_GL_EXT_texture_compression_rgtc;
    s_caps.bptc = useExtensions && GLAD_GL_EXT_texture_compression_bptc;

    s_glslHeader = "#version " + std::to_string(s_caps.esVersion) + " es\n"
        "#define GAUNTLET_GLSL_ES " + std::to_string(s_caps.esVersion) + "\n"
        "precision highp float;\nprecision highp int;\n"
        "precision highp sampler2D;\nprecision highp sampler2DShadow;\n";

    GAUNTLET_LOGI("Using OpenGL ES {}.{}: vertex attrib binding {}, float render targets {}, debug output {}",
        s_caps.esVersion / 100, (s_caps.esVersion / 10) % 10,
        s_caps.attribBinding ? "yes" : "no (3.0 fallback)",
        s_caps.floatTargets ? "yes" : "no (HDR targets use RGBA8)",
        s_caps.debugOutput ? "yes" : "no");
    GAUNTLET_LOGI("Compressed textures: BC1 {}, BC4/BC5 {}, BC7 {} (the ones without are decoded at load)",
        s_caps.bc1 ? "yes" : "no", s_caps.rgtc ? "yes" : "no", s_caps.bptc ? "yes" : "no");

    if (s_caps.debugOutput)
    {
        // Core in ES 3.2; the KHR_debug entry points carry a KHR suffix.
        if (es32)
            glDebugMessageCallback(OnGlDebugMessage, nullptr);
        else
            glDebugMessageCallbackKHR(OnGlDebugMessage, nullptr);
    }
}

// Compiles a stage with the GLSL ES header the context wants in front of the source.
static bool CompileShader(GLuint& shader, GLenum type, const GLchar* source)
{
    GLint status;

    if (!source)
    {
        GAUNTLET_LOGE("Failed to compile empty shader");
        return false;
    }

    shader = glCreateShader(type);
    const GLchar* sources[] = { s_glslHeader.c_str(), source };
    glShaderSource(shader, 2, sources, nullptr);

    glCompileShader(shader);

    //#if defined(DEBUG)
    GLint log_length = 0;
    glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &log_length);
    if (log_length > 1)
    {
        GLchar* log = static_cast<GLchar*>(malloc(log_length));
        glGetShaderInfoLog(shader, log_length, &log_length, log);
        if (log) GAUNTLET_LOGW("Program compile log: {}", log);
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
        if (log) GAUNTLET_LOGW("Program link log: {}", log);
        free(log);
    }
    //#endif

    glGetProgramiv(program, GL_LINK_STATUS, &status);
    return status != 0;
}

static bool InitializeDebugDraw()
{
    glGenVertexArrays(1, &g_debugVao);
    glGenBuffers(1, &g_debugVbo);

    glBindVertexArray(g_debugVao);
    glBindBuffer(GL_ARRAY_BUFFER, g_debugVbo);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(DebugVertex), (void*)0);
    glEnableVertexAttribArray(0);
    // Colours are packed 0xAARRGGBB, so the bytes are B, G, R, A (swizzled in the shader).
    glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(DebugVertex), (void*)sizeof(Vec3));
    glEnableVertexAttribArray(1);
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    static const char* vsrc =
        "layout (location = 0) in vec3 Position;\n"
        "layout (location = 1) in vec4 Color;\n"
        "uniform mat4 ViewProjMtx;\n"
        "out vec4 Frag_Color;\n"
        "void main() { gl_Position = ViewProjMtx * vec4(Position, 1.0); Frag_Color = Color.bgra; }\n";

    static const char* psrc =
        "layout (location = 0) out vec4 Out_Color;\n"
        "in vec4 Frag_Color;\n"
        "void main() { Out_Color = Frag_Color; }\n";

    GLuint vshader;
    if (!CompileShader(vshader, GL_VERTEX_SHADER, vsrc))
    {
        GAUNTLET_LOGE("Renderer failed to compile shader!");
        return false;
    }

    GLuint pshader;
    if (!CompileShader(pshader, GL_FRAGMENT_SHADER, psrc))
    {
        GAUNTLET_LOGE("Renderer failed to compile shader!");
        return false;
    }

    g_debugShader = glCreateProgram();
    glAttachShader(g_debugShader, vshader);
    glAttachShader(g_debugShader, pshader);

    if (!LinkProgram(g_debugShader))
    {
        glDeleteProgram(g_debugShader);
        GAUNTLET_LOGE("Renderer failed to link shader program!");
        return false;
    }

    glDeleteShader(vshader);
    glDeleteShader(pshader);

    return true;
}

bool Graphics::Initialize(void* device)
{
    if (!gladLoadGLES2Loader((GLADloadproc)SDL_GL_GetProcAddress))
    {
        GAUNTLET_LOGE("Failed to load OpenGL ES!");
        return false;
    }
    if (!GLAD_GL_ES_VERSION_3_0)
    {
        GAUNTLET_LOGE("Gauntlet needs OpenGL ES 3.0 or newer; this driver has {}", (const char*)glGetString(GL_VERSION));
        return false;
    }

    PrintGlInfo();
    DetectCaps();
    glGetIntegerv(GL_MAX_UNIFORM_BUFFER_BINDINGS, &s_maxUboSlots);
    glGetIntegerv(GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS, &s_maxTextureUnits);
    s_maxUboSlots = std::min<GLint>(s_maxUboSlots, MAX_UBO_SLOTS);
    s_maxTextureUnits = std::min<GLint>(s_maxTextureUnits, MAX_TEXTURE_UNITS);
    InvalidateGlState();
    glDisable(GL_DITHER);

    InitializeDebugDraw();

    return true;
}

void Graphics::Shutdown()
{
    for (const auto& it : s_shaders)
    {
        glDeleteShader(it.second.handle);
    }

    for (const auto& it : s_buffers)
    {
        glDeleteBuffers(1, &it.second.handle);
    }

    for (const auto& it : s_pipelines)
    {
        glDeleteProgram(it.second.program);
        glDeleteVertexArrays(1, &it.second.vao);
    }

    s_shaders.clear();
    s_buffers.clear();
    s_pipelines.clear();
}

void Graphics::NewFrame()
{
    PROFILE_FUNCTION_IN(ProfileCategory::RENDER);
    InvalidateGlState(); // ImGui and others drew since the last frame

    i32 width, height;
    Window::GetSize(&width, &height);

    glViewport(0, 0, width, height);
    glClearColor(0.f, 0.f, 0.f, 1.f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);

    // TODO: Find way to track GPU memory on Rpi
    //int values[4] = { -1, -1, -1, -1 };
    //glGetIntegerv(GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NVX, values);
    //if (values[0] > -1) Log::Info("GPU memory: {}", values[0]);
    //glGetIntegerv(TEXTURE_FREE_MEMORY_ATI, values);
    //if (values[0] > -1) Log::Info("GPU memory: {}", values[0]);
}

void Graphics::EndFrame()
{
    PROFILE_FUNCTION_IN(ProfileCategory::RENDER);

    RebalanceMap(s_shaders);
    RebalanceMap(s_buffers);
    RebalanceMap(s_textures);
    RebalanceMap(s_resources);
    RebalanceMap(s_pipelines);
}

TextureFormat Graphics::GetColorBufferFormat()
{
    return TextureFormat::UNKNOWN;
}

TextureFormat Graphics::GetDepthBufferFormat()
{
    return TextureFormat::UNKNOWN;
}

GraphicsHandle Graphics::GetCurrentBackBufferRT()
{
    return INVALID_GRAPHICS_HANDLE;
}

GraphicsHandle Graphics::GetDepthBuffer()
{
    return INVALID_GRAPHICS_HANDLE;
}

void Graphics::SetRenderTarget(const GraphicsHandle renderTarget, const GraphicsHandle depthStencil)
{
    if (renderTarget == INVALID_GRAPHICS_HANDLE)
    {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return;
    }

    const auto& renderTarget_impl = GetImpl(renderTarget, s_textures);
    if (renderTarget_impl.depthOnly)
    {
        glBindFramebuffer(GL_FRAMEBUFFER, renderTarget_impl.fbo);
        return;
    }

    glBindFramebuffer(GL_FRAMEBUFFER, renderTarget_impl.fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, renderTarget_impl.texture, 0);

    // A depth-stencil is a renderbuffer, or a texture when shaders read it; none detaches the
    // last one, so a pass can sample the depth it would otherwise be drawing into.
    if (depthStencil != INVALID_GRAPHICS_HANDLE)
    {
        const auto& depthStencil_impl = GetImpl(depthStencil, s_textures);
        if (depthStencil_impl.rbo != 0)
            glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, depthStencil_impl.rbo);
        else
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D, depthStencil_impl.texture, 0);
    }
    else
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, 0);
}

void Graphics::ReadPixels(u32 x, u32 y, u32 w, u32 h, void* pixelData, const GraphicsHandle renderTarget)
{
    const auto& renderTarget_impl = GetImpl(renderTarget, s_textures);

    // ES reads unsigned integer targets only as RGBA_INTEGER; keep the two channels the target has.
    glBindFramebuffer(GL_READ_FRAMEBUFFER, renderTarget_impl.fbo);
    glReadBuffer(GL_COLOR_ATTACHMENT0);
    static List<u32> s_rgba;
    s_rgba.resize((size_t)w * h * 4);
    glReadPixels(x, y, w, h, GL_RGBA_INTEGER, GL_UNSIGNED_INT, s_rgba.data());
    u32* out = static_cast<u32*>(pixelData);
    for (size_t i = 0; i < (size_t)w * h; ++i)
    {
        out[i * 2 + 0] = s_rgba[i * 4 + 0];
        out[i * 2 + 1] = s_rgba[i * 4 + 1];
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
}

void Graphics::ReadBackBuffer(int& width, int& height, List<u8>& rgba)
{
    SDL_GL_GetDrawableSize(SDL_GL_GetCurrentWindow(), &width, &height);
    rgba.resize((size_t)width * height * 4);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    // GL's rows start at the bottom.
    const size_t row = (size_t)width * 4;
    List<u8> line(row);
    for (int y = 0; y < height / 2; y++)
    {
        u8* top = rgba.data() + y * row;
        u8* bottom = rgba.data() + (height - 1 - y) * row;
        std::memcpy(line.data(), top, row);
        std::memcpy(top, bottom, row);
        std::memcpy(bottom, line.data(), row);
    }
}

void Graphics::SetViewport(const f32 viewport[4])
{
    glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
}

void Graphics::ClearRenderTarget(const GraphicsHandle rt, const float clearColor[4])
{
    glClearColor(clearColor[0], clearColor[1], clearColor[2], clearColor[3]);
    glClear(GL_COLOR_BUFFER_BIT);
}

void Graphics::ClearDepthStencil(const GraphicsHandle dt, GraphicsClearFlags flags, float depth, int stencil)
{
    glDepthMask(GL_TRUE);
    s_gl.depthMask = 1;
    glClearDepthf(depth);
    glClear(GL_DEPTH_BUFFER_BIT);
}

GraphicsHandle Graphics::CreateShader(const ShaderInfo& info)
{
    String header;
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
        GAUNTLET_LOGE("Shader type not supported!");
        return INVALID_GRAPHICS_HANDLE;
    }

    auto src = header + info.source;
    const char* const psrc = src.c_str();

    GLuint shader_handle = 0;
    GLboolean ret = CompileShader(shader_handle, shader_type, psrc);
    if (!ret)
    {
        GAUNTLET_LOGE("Renderer failed to compile shader!");
        return INVALID_GRAPHICS_HANDLE;
    }

    ShaderImpl shader_impl;
    shader_impl.handle = shader_handle;
    s_shaders.insert(std::make_pair(shader_handle, shader_impl));

    return shader_handle;
}

void Graphics::DestroyShader(const GraphicsHandle shader)
{
    auto it = s_shaders.find(shader);
    if (it == s_shaders.end())
        return;

    auto& shader_impl = it->second;
    glDeleteShader(shader_impl.handle);

    s_shaders.erase(it);
}

static GLenum GetTextureFormat(TextureFormat format)
{
    switch (format)
    {
    case TextureFormat::RGB8_UNORM: return GL_RGB8;
    case TextureFormat::RGBA8_UNORM: return GL_RGBA8;
    case TextureFormat::RG32_UINT: return GL_RG32UI;
    case TextureFormat::D24_UNORM_S8_UINT: return GL_DEPTH24_STENCIL8;
    case TextureFormat::D32_FLOAT: return GL_DEPTH_COMPONENT32F;
    case TextureFormat::RGBA16_FLOAT: return s_caps.floatTargets ? GL_RGBA16F : GL_RGBA8;
    case TextureFormat::BC1_UNORM: return GL_COMPRESSED_RGB_S3TC_DXT1_EXT;
    case TextureFormat::BC4_UNORM: return GL_COMPRESSED_RED_RGTC1_EXT;
    case TextureFormat::BC5_UNORM: return GL_COMPRESSED_RED_GREEN_RGTC2_EXT;
    case TextureFormat::BC7_UNORM: return GL_COMPRESSED_RGBA_BPTC_UNORM_EXT;

    default:
        GAUNTLET_FAIL("Texture format not supported!");
        return 0;
    }
}

// Texture handles: the GL texture name, or for textures without one (a depth-stencil
// renderbuffer) a number above any texture name, so two of those never share a handle.
static GraphicsHandle StoreTexture(const TextureImpl& texture_impl)
{
    static GraphicsHandle s_nextUnnamed = GraphicsHandle(1) << 32;
    const GraphicsHandle handle = texture_impl.texture != 0 ? GraphicsHandle(texture_impl.texture) : s_nextUnnamed++;
    s_textures[handle] = texture_impl;
    return handle;
}

// The sampling state, on the sampler object (used when the renderer binds the texture) and
// on the texture itself (used when ImGui draws it).
// With mips, minifying blends between levels (linear) or picks the nearest one (nearest).
static void SetSampling(GLuint texture, GLuint sampler, bool linear, bool clamp, bool mips = false)
{
    const GLint wrap = clamp ? GL_CLAMP_TO_EDGE : GL_REPEAT;
    const GLint filter = linear ? GL_LINEAR : GL_NEAREST;
    const GLint minFilter = !mips ? filter : linear ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST_MIPMAP_NEAREST;
    glSamplerParameteri(sampler, GL_TEXTURE_WRAP_S, wrap);
    glSamplerParameteri(sampler, GL_TEXTURE_WRAP_T, wrap);
    glSamplerParameteri(sampler, GL_TEXTURE_MIN_FILTER, minFilter);
    glSamplerParameteri(sampler, GL_TEXTURE_MAG_FILTER, filter);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, minFilter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
}

bool Graphics::IsFormatSupported(TextureFormat format)
{
    switch (format)
    {
    case TextureFormat::BC1_UNORM: return s_caps.bc1;
    case TextureFormat::BC4_UNORM:
    case TextureFormat::BC5_UNORM: return s_caps.rgtc;
    case TextureFormat::BC7_UNORM: return s_caps.bptc;
    case TextureFormat::UNKNOWN: return false;
    default: return true;
    }
}

// A sampleable depth texture that is also its own render target. Sampled with
// hardware depth comparison (sampler2DShadow) and bilinear filtering.
static GraphicsHandle CreateDepthTexture(const TextureInfo& info)
{
    TextureImpl texture_impl;
    texture_impl.depthOnly = true;

    glGenTextures(1, &texture_impl.texture);
    glBindTexture(GL_TEXTURE_2D, texture_impl.texture);
    glTexStorage2D(GL_TEXTURE_2D, 1, GetTextureFormat(info.format), info.width, info.height);

    glGenSamplers(1, &texture_impl.sampler);
    SetSampling(texture_impl.texture, texture_impl.sampler, true, true);
    glSamplerParameteri(texture_impl.sampler, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glSamplerParameteri(texture_impl.sampler, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glBindTexture(GL_TEXTURE_2D, 0);
    ForgetActiveTexture();

    glGenFramebuffers(1, &texture_impl.fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, texture_impl.fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, texture_impl.texture, 0);
    const GLenum none = GL_NONE;
    glDrawBuffers(1, &none);
    glReadBuffer(GL_NONE);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    return StoreTexture(texture_impl);
}

GraphicsHandle Graphics::CreateTexture(const TextureInfo& info)
{
    if (info.format == TextureFormat::D32_FLOAT)
        return CreateDepthTexture(info);

    TextureImpl texture_impl;

    GLenum format = GetTextureFormat(info.format);

    // A depth-stencil that shaders read: a texture, sampled unfiltered (ES can't filter depth)
    // and without comparison, so a shader gets the stored depth (0..1) in .r.
    if ((info.flags & TextureFlags::DEPTH_STENCIL) && (info.flags & TextureFlags::SHADER_RESOURCE))
    {
        glGenTextures(1, &texture_impl.texture);
        glBindTexture(GL_TEXTURE_2D, texture_impl.texture);
        glTexStorage2D(GL_TEXTURE_2D, 1, format, info.width, info.height);
        glGenSamplers(1, &texture_impl.sampler);
        SetSampling(texture_impl.texture, texture_impl.sampler, false, true);
        glBindTexture(GL_TEXTURE_2D, 0);
        ForgetActiveTexture();
        return StoreTexture(texture_impl);
    }

    if (info.flags & TextureFlags::SHADER_RESOURCE)
    {
        // Render textures sampled by post-processing want LINEAR_FILTER (clamped, bilinear).
        const bool linear = info.flags & TextureFlags::LINEAR_FILTER;
        glGenTextures(1, &texture_impl.texture);
        glBindTexture(GL_TEXTURE_2D, texture_impl.texture);
        glTexStorage2D(GL_TEXTURE_2D, 1, format, info.width, info.height);
        glGenSamplers(1, &texture_impl.sampler);
        SetSampling(texture_impl.texture, texture_impl.sampler, linear, linear);
        glBindTexture(GL_TEXTURE_2D, 0);
        ForgetActiveTexture();
    }

    if (info.flags & TextureFlags::RENDER_TARGET)
    {
        glGenFramebuffers(1, &texture_impl.fbo);
    }

    if (info.flags & TextureFlags::DEPTH_STENCIL)
    {
        glGenRenderbuffers(1, &texture_impl.rbo);
        glBindRenderbuffer(GL_RENDERBUFFER, texture_impl.rbo);
        glRenderbufferStorage(GL_RENDERBUFFER, format, info.width, info.height);
        glBindRenderbuffer(GL_RENDERBUFFER, 0);
    }

    return StoreTexture(texture_impl);
}

GraphicsHandle Graphics::CreateTexture(const TextureInfo& info, const BufferData& data)
{
    TextureImpl texture_impl;

    // Uncompressed pixels are always RGBA bytes; ES only takes those into an RGBA texture.
    GLenum internalFormat = GetTextureFormat(info.format);
    if (internalFormat == GL_RGB8)
        internalFormat = GL_RGBA8;
    u32 blockBytes = 0;
    switch (info.format)
    {
    case TextureFormat::BC1_UNORM:
    case TextureFormat::BC4_UNORM: blockBytes = 8; break;
    case TextureFormat::BC5_UNORM:
    case TextureFormat::BC7_UNORM: blockBytes = 16; break;
    default: break;
    }
    const u32 levels = std::max(1u, info.mipLevels);

    // Model textures are small colour palettes and want NEAREST; UI atlases ask for LINEAR.
    const bool linear = info.flags & TextureFlags::LINEAR_FILTER;
    glGenTextures(1, &texture_impl.texture);
    glBindTexture(GL_TEXTURE_2D, texture_impl.texture);
    glTexStorage2D(GL_TEXTURE_2D, levels, internalFormat, info.width, info.height);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    const u8* bytes = static_cast<const u8*>(data.pData);
    u64 offset = 0;
    for (u32 level = 0; level < levels; ++level)
    {
        const u32 w = std::max(1u, info.width >> level);
        const u32 h = std::max(1u, info.height >> level);
        const u64 size = blockBytes ? u64((w + 3) / 4) * ((h + 3) / 4) * blockBytes : u64(w) * h * 4;
        if (offset + size > data.dataSize)
        {
            GAUNTLET_LOGE("Texture data ends at level {} of {} ({} bytes, {} needed)", level, levels, data.dataSize, offset + size);
            break;
        }
        if (blockBytes)
            glCompressedTexSubImage2D(GL_TEXTURE_2D, level, 0, 0, w, h, internalFormat, (GLsizei)size, bytes + offset);
        else
            glTexSubImage2D(GL_TEXTURE_2D, level, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, bytes + offset);
        offset += size;
    }
    glGenSamplers(1, &texture_impl.sampler);
    SetSampling(texture_impl.texture, texture_impl.sampler, linear, linear, levels > 1);
    glBindTexture(GL_TEXTURE_2D, 0);
    ForgetActiveTexture();

    if (info.flags & TextureFlags::RENDER_TARGET)
    {
        glGenFramebuffers(1, &texture_impl.fbo);
    }

    return StoreTexture(texture_impl);
}

void Graphics::DestroyTexture(const GraphicsHandle texture)
{
    auto it = s_textures.find(texture);
    if (it == s_textures.end())
        return;

    auto& texture_impl = it->second;

    // Deleting unbinds it, and the driver may hand the name out again.
    for (u32 unit = 0; unit < MAX_TEXTURE_UNITS; ++unit)
    {
        if (s_gl.texture[unit] == texture_impl.texture)
            s_gl.texture[unit] = UNKNOWN;
        if (s_gl.sampler[unit] == texture_impl.sampler)
            s_gl.sampler[unit] = UNKNOWN;
    }

    if (texture_impl.texture != 0)
        glDeleteTextures(1, &texture_impl.texture);

    if (texture_impl.sampler != 0)
        glDeleteSamplers(1, &texture_impl.sampler);

    if (texture_impl.fbo != 0)
        glDeleteFramebuffers(1, &texture_impl.fbo);

    if (texture_impl.rbo != 0)
        glDeleteRenderbuffers(1, &texture_impl.rbo);

    s_textures.erase(it);
}

GraphicsHandle Graphics::CreateResourceBinding(const ResourceBindingInfo& info)
{
    ResourceBindingImpl resource_impl;
    for (u32 i = 0; i < info.numResources; ++i)
    {
        const auto& elem = info.resources[i];

        ResourceBindingImpl::Data data;
        data.shaderType = elem.shaderType;
        data.count = elem.count;
        data.type = elem.type;
        data.access = elem.access;

        resource_impl.resources.insert(std::make_pair(elem.name, data));
    }

    static GraphicsHandle counter = 0;
    GraphicsHandle handle = counter++;
    s_resources.insert(std::make_pair(handle, resource_impl));
    return handle;
}

void Graphics::DestroyResourceBinding(const GraphicsHandle resources)
{
    s_resources.erase(resources);
}

void Graphics::BindResource(const GraphicsHandle resources, const char* name, GraphicsHandle resource)
{
    auto& resource_impl = GetImpl(resources, s_resources);

    auto it = resource_impl.resources.find(name);
    if (it == resource_impl.resources.end())
    {
        ResourceBindingImpl::Data data;
        data.handle = resource;
        resource_impl.resources.insert(std::make_pair(name, data));
        resource_impl.version++;
        return;
    }

    it->second.handle = resource;
    it->second.offset = 0;
    it->second.size = 0;
}

void Graphics::BindResourceRange(const GraphicsHandle resources, const char* name, GraphicsHandle buffer, u32 offset, u32 size)
{
    auto& resource_impl = GetImpl(resources, s_resources);
    auto it = resource_impl.resources.find(name);
    if (it == resource_impl.resources.end())
    {
        BindResource(resources, name, buffer);
        it = resource_impl.resources.find(name);
    }
    it->second.handle = buffer;
    it->second.offset = offset;
    it->second.size = size;
}

u32 Graphics::GetUniformBufferAlignment()
{
    static GLint alignment = 0;
    if (alignment == 0)
    {
        glGetIntegerv(GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT, &alignment);
        if (alignment <= 0)
            alignment = 256;
    }
    return (u32)alignment;
}

static GLenum GetValueType(GraphicsValueType vt)
{
    switch (vt)
    {
    case GraphicsValueType::FLOAT32: return GL_FLOAT;
        break;
    case GraphicsValueType::UINT32: return GL_UNSIGNED_INT;
        break;
    case GraphicsValueType::INT32: return GL_INT;
        break;
    case GraphicsValueType::INT8: return GL_BYTE;
    case GraphicsValueType::UINT8: return GL_UNSIGNED_BYTE;
    case GraphicsValueType::INT16: return GL_SHORT;
    case GraphicsValueType::UINT16: return GL_UNSIGNED_SHORT;
    case GraphicsValueType::FLOAT16: return GL_HALF_FLOAT;

    default:
        GAUNTLET_LOGE("Value type not supported!");
        return 0;
    }
}

static u32 GetValueSize(GraphicsValueType vt)
{
    switch (vt)
    {
    case GraphicsValueType::FLOAT32: return sizeof(f32);
        break;
    case GraphicsValueType::UINT32: return sizeof(u32);
        break;
    case GraphicsValueType::INT32: return sizeof(i32);
        break;
    case GraphicsValueType::INT8:
    case GraphicsValueType::UINT8: return 1;
    case GraphicsValueType::INT16:
    case GraphicsValueType::UINT16:
    case GraphicsValueType::FLOAT16: return 2;

    default:
        GAUNTLET_LOGE("Value type not supported!");
        return 0;
    }
}

GraphicsHandle Graphics::CreatePipeline(const PipelineInfo& info)
{
    const auto& vert_shader = GetImpl(info.vertShader, s_shaders);
    const auto& pixel_shader = GetImpl(info.pixelShader, s_shaders);

    GLuint program_handle = glCreateProgram();

    glAttachShader(program_handle, vert_shader.handle);
    glAttachShader(program_handle, pixel_shader.handle);

    if (!LinkProgram(program_handle))
    {
        glDeleteProgram(program_handle);

        GAUNTLET_LOGE("Renderer failed to link shader program!");
        return INVALID_GRAPHICS_HANDLE;
    }

    GLuint vao_handle;

    glGenVertexArrays(1, &vao_handle);
    glBindVertexArray(vao_handle);

    List<VertexAttribImpl> attribs;
    u32 relativeOffset = 0;
    for (u32 i = 0; i < info.numElements; i++)
    {
        const auto& elem = info.layoutElements[i];

        if (elem.relativeOffset > 0)
        {
            relativeOffset = elem.relativeOffset;
        }

        VertexAttribImpl attrib;
        attrib.index = elem.inputIndex;
        attrib.components = elem.numComponents;
        attrib.type = GetValueType(elem.valueType);
        attrib.normalized = elem.isNormalized;
        // Integer inputs (ivec4): 32-bit ints, and the smaller signed and unsigned ones unless
        // normalized (those are read as floats in 0..1 or -1..1).
        const GraphicsValueType vt = elem.valueType;
        attrib.integer = vt == GraphicsValueType::INT32 || (!elem.isNormalized && (vt == GraphicsValueType::INT8
            || vt == GraphicsValueType::UINT8 || vt == GraphicsValueType::INT16 || vt == GraphicsValueType::UINT16));
        attrib.offset = relativeOffset;
        attrib.slot = elem.bufferSlot;
        attribs.push_back(attrib);

        glEnableVertexAttribArray(attrib.index);
        if (s_caps.attribBinding)
        {
            if (attrib.integer)
                glVertexAttribIFormat(attrib.index, attrib.components, attrib.type, attrib.offset);
            else
                glVertexAttribFormat(attrib.index, attrib.components, attrib.type, attrib.normalized, attrib.offset);
            glVertexAttribBinding(attrib.index, attrib.slot);
        }

        relativeOffset += elem.numComponents * GetValueSize(elem.valueType);
    }
    glBindVertexArray(0);
    s_gl.vao = 0;

    PipelineImpl pipeline_impl;
    pipeline_impl.program = program_handle;
    pipeline_impl.vao = vao_handle;
    pipeline_impl.attribs = std::move(attribs);
    pipeline_impl.depthEnable = info.depthEnable;
    pipeline_impl.depthWrite = info.depthWrite;
    pipeline_impl.blendEnable = info.blendEnable;
    pipeline_impl.blendDst = info.blend == PipelineBlend::ADDITIVE ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA;
    pipeline_impl.cullEnable = info.faceCull != PipelineFaceCull::NONE;
    pipeline_impl.frontFace = info.faceCull == PipelineFaceCull::CW ? GL_CW : GL_CCW;
    s_pipelines.insert(std::make_pair(program_handle, pipeline_impl));

    return program_handle;
}

void Graphics::DestroyPipeline(const GraphicsHandle pipeline)
{
    auto it = s_pipelines.find(pipeline);
    if (it == s_pipelines.end())
        return;

    if (s_currentPipeline == &it->second)
    {
        s_currentPipeline = nullptr;
        s_currentPipelineHandle = INVALID_GRAPHICS_HANDLE;
    }
    if (s_gl.program == it->second.program)
        s_gl.program = UNKNOWN;
    if (s_gl.vao == it->second.vao)
        s_gl.vao = UNKNOWN;
    glDeleteProgram(it->second.program);
    glDeleteVertexArrays(1, &it->second.vao);
    s_pipelines.erase(it);
}

static GraphicsStats s_stats;

void Graphics::SetPipeline(const GraphicsHandle pipeline)
{
    if (pipeline == s_currentPipelineHandle && s_currentPipeline)
        return;
    auto& pipeline_impl = GetImpl(pipeline, s_pipelines);

    SetCap(GL_CULL_FACE, s_gl.cull, pipeline_impl.cullEnable);
    if (s_gl.frontFace != pipeline_impl.frontFace)
    {
        s_gl.frontFace = pipeline_impl.frontFace;
        glFrontFace(pipeline_impl.frontFace);
    }
    SetCap(GL_DEPTH_TEST, s_gl.depthTest, pipeline_impl.depthEnable);
    if (s_gl.depthMask != (GLuint)pipeline_impl.depthWrite)
    {
        s_gl.depthMask = pipeline_impl.depthWrite;
        glDepthMask(pipeline_impl.depthWrite ? GL_TRUE : GL_FALSE);
    }
    SetCap(GL_BLEND, s_gl.blend, pipeline_impl.blendEnable);
    if (pipeline_impl.blendEnable && s_gl.blendDst != pipeline_impl.blendDst)
    {
        s_gl.blendDst = pipeline_impl.blendDst;
        glBlendFunc(GL_SRC_ALPHA, pipeline_impl.blendDst);
    }

    if (s_gl.program != pipeline_impl.program)
    {
        s_gl.program = pipeline_impl.program;
        glUseProgram(pipeline_impl.program);
        s_stats.pipelineBinds++;
    }
    if (s_gl.vao != pipeline_impl.vao)
    {
        s_gl.vao = pipeline_impl.vao;
        glBindVertexArray(pipeline_impl.vao);
    }
    s_currentPipeline = &pipeline_impl;
    s_currentPipelineHandle = pipeline;
}

// The binding point every shader uses for a uniform block of this name.
static GLint BlockSlot(const String& name)
{
    auto it = s_blockSlots.find(name);
    if (it != s_blockSlots.end())
        return it->second;
    const GLint slot = (GLint)s_blockSlots.size();
    if (slot >= s_maxUboSlots)
    {
        GAUNTLET_LOGE("More uniform block names than the driver's {} binding points: {}", s_maxUboSlots, name);
        return -1;
    }
    s_blockSlots.insert(std::make_pair(name, slot));
    return slot;
}

static GLint ResolveSlot(PipelineImpl& pipeline_impl, const String& name, ResourceBindingType type)
{
    if (type == ResourceBindingType::UNIFORM_BUFFER)
    {
        auto it = pipeline_impl.blockSlots.find(name);
        if (it != pipeline_impl.blockSlots.end())
            return it->second;
        GLint slot = -1;
        const GLuint index = glGetUniformBlockIndex(pipeline_impl.program, name.c_str());
        if (index != GL_INVALID_INDEX)
        {
            slot = BlockSlot(name);
            if (slot >= 0)
                glUniformBlockBinding(pipeline_impl.program, index, (GLuint)slot);
        }
        pipeline_impl.blockSlots.insert(std::make_pair(name, slot));
        return slot;
    }

    if (type == ResourceBindingType::TEXTURE)
    {
        auto it = pipeline_impl.textureSlots.find(name);
        if (it != pipeline_impl.textureSlots.end())
            return it->second;
        GLint slot = -1;
        const GLint location = glGetUniformLocation(pipeline_impl.program, name.c_str());
        if (location >= 0 && (GLint)pipeline_impl.textureCount < s_maxTextureUnits)
        {
            slot = (GLint)pipeline_impl.textureCount++;
            // The sampler's unit is program state: set it once, with the program bound.
            if (s_gl.program != pipeline_impl.program)
            {
                s_gl.program = pipeline_impl.program;
                glUseProgram(pipeline_impl.program);
            }
            glUniform1i(location, slot);
        }
        pipeline_impl.textureSlots.insert(std::make_pair(name, slot));
        return slot;
    }
    return -1;
}

void Graphics::CommitResources(const GraphicsHandle pipeline, const GraphicsHandle resources)
{
    auto& pipeline_impl = (pipeline == s_currentPipelineHandle && s_currentPipeline) ? *s_currentPipeline : GetImpl(pipeline, s_pipelines);
    const auto& resource_impl = GetImpl(resources, s_resources);

    // Which of this binding's entries the shader uses, and where: worked out once.
    auto& resolved = pipeline_impl.resolved[resources];
    if (resolved.version != resource_impl.version)
    {
        resolved.version = resource_impl.version;
        resolved.entries.clear();
        for (const auto& entry : resource_impl.resources)
        {
            const GLint slot = ResolveSlot(pipeline_impl, entry.first, entry.second.type);
            if (slot >= 0)
                resolved.entries.push_back(ResolvedResource{ &entry.second, slot });
        }
    }

    for (const ResolvedResource& r : resolved.entries)
    {
        const auto& data = *r.data;
        if (data.handle == INVALID_GRAPHICS_HANDLE)
            continue;

        if (data.type == ResourceBindingType::UNIFORM_BUFFER)
        {
            const GLuint handle = GetImpl(data.handle, s_buffers).handle;
            const GLuint slot = (GLuint)r.slot;
            if (s_gl.ubo[slot] == handle && s_gl.uboOffset[slot] == data.offset && s_gl.uboSize[slot] == data.size)
                continue;
            s_gl.ubo[slot] = handle;
            s_gl.uboOffset[slot] = data.offset;
            s_gl.uboSize[slot] = data.size;
            if (data.size > 0)
                glBindBufferRange(GL_UNIFORM_BUFFER, slot, handle, data.offset, data.size);
            else
                glBindBufferBase(GL_UNIFORM_BUFFER, slot, handle);
            s_stats.resourceBinds++;
        }
        else if (data.type == ResourceBindingType::TEXTURE)
        {
            const auto& texture_impl = GetImpl(data.handle, s_textures);
            const GLuint unit = (GLuint)r.slot;
            if (s_gl.texture[unit] == texture_impl.texture && s_gl.sampler[unit] == texture_impl.sampler)
                continue;
            if (s_gl.activeUnit != unit)
            {
                s_gl.activeUnit = unit;
                glActiveTexture(GL_TEXTURE0 + unit);
            }
            if (s_gl.texture[unit] != texture_impl.texture)
            {
                s_gl.texture[unit] = texture_impl.texture;
                glBindTexture(GL_TEXTURE_2D, texture_impl.texture);
            }
            if (s_gl.sampler[unit] != texture_impl.sampler)
            {
                s_gl.sampler[unit] = texture_impl.sampler;
                glBindSampler(unit, texture_impl.sampler);
            }
            s_stats.resourceBinds++;
        }
    }
}

// Fills a buffer through the copy-write binding, so uploading an index buffer doesn't
// change the element buffer of whichever vertex array is bound.
static void UploadBuffer(GLuint buffer, const BufferData& data, GLenum usage)
{
    if (s_gl.copyWrite != buffer)
    {
        s_gl.copyWrite = buffer;
        glBindBuffer(GL_COPY_WRITE_BUFFER, buffer);
    }
    glBufferData(GL_COPY_WRITE_BUFFER, data.dataSize, data.pData, usage);
}

static bool GetBufferInfo(const BufferInfo& info, GLenum& target, GLenum& usage)
{
    switch (info.type)
    {
    case BufferType::VERTEX_BUFFER:
        target = GL_ARRAY_BUFFER;
        break;

    case BufferType::INDEX_BUFFER:
        target = GL_ELEMENT_ARRAY_BUFFER;
        break;

    case BufferType::UNIFORM_BUFFER:
        target = GL_UNIFORM_BUFFER;
        break;

    case BufferType::STORAGE_BUFFER:
        target = GL_SHADER_STORAGE_BUFFER;
        break;

    default:
        GAUNTLET_LOGE("Bind flag not supported!");
        return false;
    }

    switch (info.usage)
    {
    case BufferUsage::IMMUTABLE:
        usage = GL_STATIC_DRAW;
        break;

    case BufferUsage::DEFAULT:
        usage = GL_DYNAMIC_DRAW;
        break;

    case BufferUsage::DYNAMIC:
        usage = GL_STREAM_DRAW;
        break;

    default:
        GAUNTLET_LOGE("Usage flag not supported!");
        return false;
    }

    return true;
}

GraphicsHandle Graphics::CreateBuffer(const BufferInfo& info)
{
    GLenum target = 0;
    GLenum usage = 0;
    if (!GetBufferInfo(info, target, usage))
        return INVALID_GRAPHICS_HANDLE;

    GLuint buffer_handle;
    glGenBuffers(1, &buffer_handle);

    BufferImpl buffer_impl;
    buffer_impl.handle = buffer_handle;
    buffer_impl.target = target;
    buffer_impl.usage = usage;
    buffer_impl.stride = info.strideBytes;
    s_buffers.insert(std::make_pair(buffer_handle, buffer_impl));
    
    return buffer_handle;
}

GraphicsHandle Graphics::CreateBuffer(const BufferInfo& info, const BufferData& data)
{
    GLenum target = 0;
    GLenum usage = 0;
    if (!GetBufferInfo(info, target, usage))
        return INVALID_GRAPHICS_HANDLE;

    GLuint buffer_handle;
    glGenBuffers(1, &buffer_handle);
    UploadBuffer(buffer_handle, data, usage);

    BufferImpl buffer_impl;
    buffer_impl.handle = buffer_handle;
    buffer_impl.target = target;
    buffer_impl.usage = usage;
    buffer_impl.stride = info.strideBytes;

    s_buffers.insert(std::make_pair(buffer_handle, buffer_impl));

    return buffer_handle;
}

void Graphics::DestroyBuffer(const GraphicsHandle buffer)
{
    auto it = s_buffers.find(buffer);
    if (it == s_buffers.end())
        return;

    const GLuint handle = it->second.handle;
    if (s_gl.copyWrite == handle)
        s_gl.copyWrite = UNKNOWN;
    for (GLuint& ubo : s_gl.ubo)
        if (ubo == handle)
            ubo = UNKNOWN;
    for (auto& pipeline : s_pipelines)
    {
        for (GLuint& vb : pipeline.second.vertexBuffers)
            if (vb == handle)
                vb = 0;
        if (pipeline.second.indexBuffer == handle)
            pipeline.second.indexBuffer = 0;
    }
    glDeleteBuffers(1, &handle);
    s_buffers.erase(it);
}

void Graphics::UpdateBuffer(const GraphicsHandle buffer, const BufferData& data)
{
    const auto& buffer_impl = GetImpl(buffer, s_buffers);
    UploadBuffer(buffer_impl.handle, data, buffer_impl.usage);
    s_stats.bufferUploads++;
}

void Graphics::SetVertexBuffers(i32 i, i32 count, const GraphicsHandle* pBuffers, const u64* offset)
{
    for (i32 k = 0; k < count; k++)
    {
        const auto& buffer_impl = GetImpl(pBuffers[k], s_buffers);
        // Vertex buffer bindings belong to the pipeline's vertex array: skip one it already has.
        if (s_currentPipeline && i + k < MAX_BOUND_VERTEX_BUFFERS)
        {
            GLuint& bound = s_currentPipeline->vertexBuffers[i + k];
            if (bound == buffer_impl.handle)
                continue;
            bound = buffer_impl.handle;
        }
        if (s_caps.attribBinding)
        {
            glBindVertexBuffer(i + k, buffer_impl.handle, 0, buffer_impl.stride);
            continue;
        }

        // ES 3.0: point every input of the bound pipeline that reads this slot at the buffer.
        if (!s_currentPipeline)
            continue;
        glBindBuffer(GL_ARRAY_BUFFER, buffer_impl.handle);
        for (const auto& attrib : s_currentPipeline->attribs)
        {
            if (attrib.slot != (GLuint)(i + k))
                continue;
            const void* offsetPtr = (const void*)(uintptr_t)attrib.offset;
            if (attrib.integer)
                glVertexAttribIPointer(attrib.index, attrib.components, attrib.type, buffer_impl.stride, offsetPtr);
            else
                glVertexAttribPointer(attrib.index, attrib.components, attrib.type, attrib.normalized, buffer_impl.stride, offsetPtr);
        }
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }
}

void Graphics::SetIndexBuffer(const GraphicsHandle buffer, i32 i)
{
    const GLuint handle = GetImpl(buffer, s_buffers).handle;
    if (s_currentPipeline)
    {
        if (s_currentPipeline->indexBuffer == handle)
            return;
        s_currentPipeline->indexBuffer = handle;
    }
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, handle);
}

void Graphics::Draw(const DrawAttribs& attribs)
{
    glDrawArrays(GL_TRIANGLES, 0, attribs.numVertices);
    s_stats.drawCalls++;
    s_stats.triangles += attribs.numVertices / 3;
}

void Graphics::DrawIndexed(const DrawIndexedAttribs& attribs)
{
    if (attribs.numInstances > 1)
    {
        glDrawElementsInstanced(GL_TRIANGLES, attribs.numIndices, GL_UNSIGNED_INT, 0, attribs.numInstances);
        s_stats.instances += attribs.numInstances;
    }
    else
        glDrawElements(GL_TRIANGLES, attribs.numIndices, GL_UNSIGNED_INT, 0);
    s_stats.drawCalls++;
    s_stats.triangles += (u64)(attribs.numIndices / 3) * attribs.numInstances;
}

const GraphicsStats& Graphics::GetStats()
{
    return s_stats;
}

const char* Graphics::GetDeviceName()
{
    const GLubyte* name = glGetString(GL_RENDERER);
    return name ? (const char*)name : "unknown";
}

void Graphics::DebugDraw(const Mat4& viewProj, const DebugDrawAttribs& attribs, const List<DebugVertex>& vertices)
{
    glBindBuffer(GL_ARRAY_BUFFER, g_debugVbo);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(DebugVertex), vertices.data(), GL_DYNAMIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    // Lines are depth tested against the scene (so walls hide what is behind them),
    // but don't write depth, and are alpha blended so dense wireframes stay readable.
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    glUseProgram(g_debugShader);
    glUniformMatrix4fv(glGetUniformLocation(g_debugShader, "ViewProjMtx"), 1, GL_FALSE, (GLfloat*)&viewProj);

    glBindVertexArray(g_debugVao);
    glDrawArrays(GL_LINES, 0, (GLsizei)vertices.size());

    glUseProgram(0);
    glBindVertexArray(0);

    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    InvalidateGlState();
}