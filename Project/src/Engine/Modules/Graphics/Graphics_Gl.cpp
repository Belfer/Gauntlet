#ifdef GRAPHICS_GL_BACKEND
#include "Engine/Modules/Graphics.hpp"

#include "Engine/Core/File.hpp"
#include "Engine/Core/Profiler.hpp"

#include "Engine/Modules/Window.hpp"

#include <glad/glad.h>
#include <GLFW/glfw3.h>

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

#include <backends/imgui_impl_glfw.h>
#include <backends/imgui_impl_opengl3.h>

#define GLSL_VERT_SHADER GLSL_VERSION"#define VERTEX\n"
#define GLSL_FRAG_SHADER GLSL_VERSION"#define PIXEL\n"

#define GPU_MEMORY_INFO_DEDICATED_VIDMEM_NVX          0x9047
#define GPU_MEMORY_INFO_TOTAL_AVAILABLE_MEMORY_NVX    0x9048
#define GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NVX  0x9049
#define GPU_MEMORY_INFO_EVICTION_COUNT_NVX            0x904A
#define GPU_MEMORY_INFO_EVICTED_MEMORY_NVX            0x904B

#define VBO_FREE_MEMORY_ATI                     0x87FB
#define TEXTURE_FREE_MEMORY_ATI                 0x87FC
#define RENDERBUFFER_FREE_MEMORY_ATI            0x87FD

#define MAX_BOUND_VERTEX_BUFFERS 16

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

static HashMap<GraphicsHandle, ShaderImpl> s_shaders;
static HashMap<GraphicsHandle, BufferImpl> s_buffers;
static HashMap<GraphicsHandle, PipelineImpl> s_pipelines;

static bool InitializeImGui(GLFWwindow* glfwWindow)
{
    // Setup Dear ImGui context
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO(); (void)io;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;       // Enable Keyboard Controls
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;        // Enable Gamepad Controls
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;           // Enable Docking
    //io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;         // Enable Multi-Viewport / Platform Windows
    //io.ConfigViewportsNoAutoMerge = true;
    //io.ConfigViewportsNoTaskBarIcon = true;

    // Setup Dear ImGui style
    ImGui::StyleColorsDark();
    //ImGui::StyleColorsLight();

    // When viewports are enabled we tweak WindowRounding/WindowBg so platform windows can look identical to regular ones.
    ImGuiStyle& style = ImGui::GetStyle();
    if (io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable)
    {
        style.WindowRounding = 0.0f;
        style.Colors[ImGuiCol_WindowBg].w = 1.0f;
    }

    if (!ImGui_ImplGlfw_InitForOpenGL(glfwWindow, true))
    {
        Log::Error("Failed to initialize ImGui GLFW backend!");
        return false;
    }

#if defined GL_BACKEND
    if (!ImGui_ImplOpenGL3_Init("#version 330 core\n"))
#elif defined GLES_BACKEND
    if (!ImGui_ImplOpenGL3_Init("#version 300 es\n"))
#endif
    {
        Log::Error("Failed to initialize ImGui OpenGL backend!");
        return false;
    }

    //ImGui::CreateContext();
    //ImPlot::CreateContext();
    //ImGui_Impl_Init();
    //ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    //
    //float ys;
    //float xs;
    //glfwGetWindowContentScale(device::get_window(), &xs, &ys);
    //ui_scale = (xs + ys) / 2.0f;
    //
    //ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    //
    //ImGuiIO& io = ImGui::GetIO();
    //
    //const float UIScale = ui_scale;
    //const float fontSize = 14.0f;
    //const float iconSize = 12.0f;

    //ImFontConfig config;
    //config.OversampleH = 8;
    //config.OversampleV = 8;
    //io.Fonts->AddFontFromFileTTF(fileio::get_path("[games]/shared/fonts/DroidSans.ttf").c_str(), fontSize * UIScale, &config);
    //static const ImWchar icons_ranges[] = { 0xf000, 0xf3ff, 0 }; // will not be copied by AddFont* so keep in scope.
    //config.MergeMode = true;
    //config.OversampleH = 8;
    //config.OversampleV = 8;

    //String fontpath = fileio::get_path("[games]/shared/fonts/FontAwesome5FreeSolid900.otf");
    //io.Fonts->AddFontFromFileTTF(fontpath.c_str(), iconSize * UIScale, &config, icons_ranges);

    const String iniPath = File::GetPath("[save]/imgui.ini");
    const char* constStr = iniPath.c_str();
    const SizeType pathSize = iniPath.size() + 1;
    char* str = new char[pathSize];
    strcpy_s(str, pathSize, constStr);
    io.IniFilename = str;

    return true;
}

static const char* GetGlSource(GLenum source)
{
    switch (source)
    {
    case GL_DEBUG_SOURCE_API:               return "API";
    case GL_DEBUG_SOURCE_WINDOW_SYSTEM:     return "Window System";
    case GL_DEBUG_SOURCE_SHADER_COMPILER:   return "Shader Compiler";
    case GL_DEBUG_SOURCE_THIRD_PARTY:       return "Third Party";
    case GL_DEBUG_SOURCE_APPLICATION:       return "Application";
    case GL_DEBUG_SOURCE_OTHER:             return "Other";
    }

    return "Unknown";
}

static const char* GetGlType(GLenum type)
{
    switch (type)
    {
    case GL_DEBUG_TYPE_ERROR:               return "Error";
    case GL_DEBUG_TYPE_DEPRECATED_BEHAVIOR: return "Deprecated Behaviour";
    case GL_DEBUG_TYPE_UNDEFINED_BEHAVIOR:  return "Undefined Behaviour";
    case GL_DEBUG_TYPE_PORTABILITY:         return "Portability";
    case GL_DEBUG_TYPE_PERFORMANCE:         return "Performance";
    case GL_DEBUG_TYPE_MARKER:              return "Marker";
    case GL_DEBUG_TYPE_PUSH_GROUP:          return "Push Group";
    case GL_DEBUG_TYPE_POP_GROUP:           return "Pop Group";
    case GL_DEBUG_TYPE_OTHER:               return "Other";
    }

    return "Unknown";
}

static const char* GetGlSeverity(GLenum severity)
{
    switch (severity)
    {
    case GL_DEBUG_SEVERITY_HIGH:            return "High";
    case GL_DEBUG_SEVERITY_MEDIUM:          return "Medium";
    case GL_DEBUG_SEVERITY_LOW:             return "Low";
    case GL_DEBUG_SEVERITY_NOTIFICATION:    return "Notification";
    }

    return "Unknown";
}

static void APIENTRY DebugCallback(GLenum source, GLenum type, u32 id, GLenum severity, GLsizei length, const char* message, const void* userParam)
{
    // Ignore non-significant error/warning codes
    if (id == 131169 || id == 131185 || id == 131218 || id == 131204)
        return;

    Log::Debug("GL message ID:({}) - Source:({}) - Type:({}) - Severity:({})\n{}", id, GetGlSource(source), GetGlType(type), GetGlSeverity(severity), message);
}

static bool InitializeGlDebug()
{
#if defined GL_BACKEND
    i32 flags;
    glGetIntegerv(GL_CONTEXT_FLAGS, &flags);
    if (flags & GL_CONTEXT_FLAG_DEBUG_BIT)
    {
        // Initialize debug output
        glEnable(GL_DEBUG_OUTPUT);
        glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
        glDebugMessageCallback(DebugCallback, nullptr);
        glDebugMessageControl(GL_DONT_CARE, GL_DONT_CARE, GL_DONT_CARE, 0, nullptr, GL_TRUE);

        return true;
    }
#elif defined GLES_BACKEND
    //i32 flags;
    //glGetIntegerv(GL_CONTEXT_FLAGS, &flags);
    //if (flags & GL_CONTEXT_FLAG_DEBUG_BIT)
    {
        // Initialize debug output
        //glEnable(GL_DEBUG_OUTPUT);
        //glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
        //glDebugMessageCallback(glDebugOutput, nullptr);
        //glDebugMessageControl(GL_DONT_CARE, GL_DONT_CARE, GL_DONT_CARE, 0, nullptr, GL_TRUE);

        return true;
    }
#endif

    return false;
}

static void PrintGlInfo()
{
    i32 numOfExtensions;
    glGetIntegerv(GL_NUM_EXTENSIONS, &numOfExtensions);
    Log::Debug("GL Supported extensions ({}):", numOfExtensions);
    for (i32 i = 0; i < numOfExtensions; i++)
    {
        Log::Debug((const char*)glGetStringi(GL_EXTENSIONS, i));
    }
}

bool Graphics::InitializeBackend(void* device)
{
    GLFWwindow* glfwWindow = (GLFWwindow*)device;

    // Setup GL load proc
#if defined GL_BACKEND
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress))
#elif defined GLES_BACKEND
    if (!gladLoadGLES2Loader((GLADloadproc)glfwGetProcAddress))
#endif
    {
        Log::Error("Failed to initialize GLAD!");
        return false;
    }

    if (!InitializeGlDebug())
        Log::Warning("GL debug output not supported.");

    // Initialize ImGui
    if (!InitializeImGui(glfwWindow))
    {
        Log::Error("Failed to initialize ImGui!");
        return false;
    }

    PrintGlInfo();

    return true;
}

void Graphics::Reload()
{
    for (const auto& it : s_shaders)
    {
        glDeleteShader(it.value.handle);
    }

    for (const auto& it : s_buffers)
    {
        glDeleteBuffers(1, &it.value.handle);
    }

    for (const auto& it : s_pipelines)
    {
        glDeleteProgram(it.value.program);
        glDeleteVertexArrays(1, &it.value.vao);
    }

    s_shaders.Clear();
    s_buffers.Clear();
    s_pipelines.Clear();
}

void Graphics::ShutdownBackend()
{
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();

    //ShutdownDebugDraw();
}

void Graphics::Render()
{
    PROFILE_FUNCTION();

    i32 width, height;
    Window::GetSize(&width, &height);

    glViewport(0, 0, width, height);
    glClearColor(0.1f, 0.1f, 0.1f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);

    // TODO: Find way to track GPU memory on Rpi
    //int values[4] = { -1, -1, -1, -1 };
    //glGetIntegerv(GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NVX, values);
    //if (values[0] > -1) Log::Info("GPU memory: {}", values[0]);
    //glGetIntegerv(TEXTURE_FREE_MEMORY_ATI, values);
    //if (values[0] > -1) Log::Info("GPU memory: {}", values[0]);
}

void Graphics::NewFrame()
{
    PROFILE_FUNCTION();

    ImGui_ImplGlfw_NewFrame();
    ImGui_ImplOpenGL3_NewFrame();
    ImGui::NewFrame();
}

void Graphics::EndFrame()
{
    PROFILE_FUNCTION();

    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

    // Update and Render additional Platform Windows
    // (Platform functions may change the current OpenGL context, so we save/restore it to make it easier to paste this code elsewhere.
    //  For this specific demo app we could also call glfwMakeContextCurrent(window) directly)
    ImGuiIO& io = ImGui::GetIO();
    if (io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable)
    {
        GLFWwindow* backup_current_context = glfwGetCurrentContext();
        ImGui::UpdatePlatformWindows();
        ImGui::RenderPlatformWindowsDefault();
        glfwMakeContextCurrent(backup_current_context);
    }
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
        Log::Error("Shader type not supported!");
        return INVALID_GRAPHICS_HANDLE;
    }

    auto src = header + info.source;
    const char* const psrc = src.c_str();

    GLuint shader_handle = 0;
    GLboolean ret = CompileShader(shader_handle, shader_type, psrc);
    if (!ret)
    {
        Log::Error("Renderer failed to compile shader!");
        return INVALID_GRAPHICS_HANDLE;
    }

    ShaderImpl shader_impl;
    shader_impl.handle = shader_handle;
    s_shaders.Insert(shader_handle, shader_impl);

    return shader_handle;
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

static u32 GetValueSize(ValueType vt)
{
    switch (vt)
    {
    case ValueType::FLOAT32: return sizeof(f32);
        break;

    default:
        Log::Error("Value type not supported!");
        return 0;
    }
}

GraphicsHandle Graphics::CreatePipeline(const PipelineInfo& info)
{
    const auto& vert_shader = s_shaders[info.vs];
    const auto& pixel_shader = s_shaders[info.ps];

    GLuint program_handle = glCreateProgram();

    glAttachShader(program_handle, vert_shader.handle);
    glAttachShader(program_handle, pixel_shader.handle);

    if (!LinkProgram(program_handle))
    {
        glDeleteProgram(program_handle);

        Log::Error("Renderer failed to link shader program!");
        return INVALID_GRAPHICS_HANDLE;
    }

    GLuint vao_handle;

    glGenVertexArrays(1, &vao_handle);
    glBindVertexArray(vao_handle);

    u32 relativeOffset = 0;
    for (u32 i = 0; i < info.numElements; i++)
    {
        const auto& elem = info.layoutElements[i];

        if (elem.relativeOffset > 0)
        {
            relativeOffset = elem.relativeOffset;
        }

        glEnableVertexAttribArray(elem.inputIndex);
        glVertexAttribFormat(elem.inputIndex, elem.numComponents, GetValueType(elem.valueType), elem.isNormalized, relativeOffset);
        glVertexAttribBinding(elem.inputIndex, elem.bufferSlot);

        relativeOffset += elem.numComponents * GetValueSize(elem.valueType);
    }

    glBindVertexArray(0);

    PipelineImpl pipeline_impl;
    pipeline_impl.program = program_handle;
    pipeline_impl.vao = vao_handle;
    s_pipelines.Insert(program_handle, pipeline_impl);

    return program_handle;
}

void Graphics::ClearRenderTarget(const GraphicsHandle rt, const float clearColor[4])
{
    glClearColor(clearColor[0], clearColor[1], clearColor[2], clearColor[3]);
    glClear(GL_COLOR_BUFFER_BIT);
}

void Graphics::ClearDepthStencil(const GraphicsHandle dt, ClearFlags flags, float depth, int stencil)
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
    s_buffers.Insert(buffer_handle, buffer_impl);
    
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

    glBindBuffer(target, buffer_handle);
    glBufferData(target, data.dataSize, data.pData, usage);
    glBindBuffer(target, 0);

    BufferImpl buffer_impl;
    buffer_impl.handle = buffer_handle;
    buffer_impl.target = target;
    buffer_impl.usage = usage;
    buffer_impl.stride = info.strideBytes;

    s_buffers.Insert(buffer_handle, buffer_impl);

    return buffer_handle;
}

void Graphics::UpdateBuffer(const GraphicsHandle buffer, const BufferData& data)
{
    const auto& buffer_impl = s_buffers[buffer];

    glBindBuffer(buffer_impl.target, buffer_impl.handle);
    glBufferData(buffer_impl.target, data.dataSize, data.pData, buffer_impl.usage);
    glBindBuffer(buffer_impl.target, 0);
}

void Graphics::SetVertexBuffers(i32 i, i32 count, const GraphicsHandle* pBuffers, const u64* offset)
{
    static GLuint s_tmp_buffers[MAX_BOUND_VERTEX_BUFFERS];
    static GLintptr s_tmp_offset[MAX_BOUND_VERTEX_BUFFERS];
    static GLsizei s_tmp_strides[MAX_BOUND_VERTEX_BUFFERS];
    for (i32 i = 0; i < count; i++)
    {
        const auto& buffer_impl = s_buffers[pBuffers[i]];
        s_tmp_buffers[i] = buffer_impl.handle;
        s_tmp_offset[i] = 0;
        s_tmp_strides[i] = buffer_impl.stride;
    }
    glBindVertexBuffers(i, count, s_tmp_buffers, s_tmp_offset, s_tmp_strides);
}

void Graphics::SetIndexBuffer(const GraphicsHandle buffer, i32 i)
{
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, s_buffers[buffer].handle);
}

void Graphics::SetStaticVariable(const GraphicsHandle pipeline, ShaderType shaderType, const char* name, const GraphicsHandle buffer)
{
    const auto& pipeline_impl = s_pipelines[pipeline];
    const auto& buffer_impl = s_buffers[buffer];

    GLuint index = glGetUniformBlockIndex(pipeline_impl.program, name);
    glUniformBlockBinding(pipeline_impl.program, index, 0);

    glBindBufferRange(buffer_impl.target, 0, buffer_impl.handle, 0, buffer_impl.stride);
}

void Graphics::SetPipeline(const GraphicsHandle pipeline)
{
    const auto& pipeline_impl = s_pipelines[pipeline];

    glUseProgram(pipeline_impl.program);
    glBindVertexArray(pipeline_impl.vao);
}

void Graphics::Draw(const DrawAttribs& attribs)
{
}

void Graphics::DrawIndexed(const DrawIndexedAttribs& attribs)
{
    glDisable(GL_CULL_FACE);
    //glFrontFace(GL_CW);
    glEnable(GL_DEPTH_TEST);

    glDrawElements(GL_TRIANGLES, attribs.numIndices, GL_UNSIGNED_INT, 0);
}

#endif // GRAPHICS_GL_BACKEND