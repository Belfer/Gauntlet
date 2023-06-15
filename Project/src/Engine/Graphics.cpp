#include "Engine/Graphics.hpp"
#include "Engine/Log.hpp"
#include "Engine/Guard.hpp"
#include "Engine/Window.hpp"
#include "Engine/File.hpp"
#include "Engine/Profiler.hpp"

#include <glad/glad.h>
#include <GLFW/glfw3.h>

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_RESIZE_IMPLEMENTATION
#include <stb_image.h>
#include <stb_image_resize.h>
#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>
#include <cstring>
#include <fstream>
#include <sstream>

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

#if defined GLES_BACKEND || defined EMULATE_GL_ES
#define MAX_TEXTURE_SIZE 128
#define MAX_TEXTURE_COUNT 64
#endif

#include <backends/imgui_impl_glfw.h>
#include <backends/imgui_impl_opengl3.h>

#define GLSL_VERT_SHADER GLSL_VERSION"#define VERT_SHADER\n"
#define GLSL_FRAG_SHADER GLSL_VERSION"#define FRAG_SHADER\n"

#define ENGINE_GRAPHICS_TEXTURE_BLACK 0
#define ENGINE_GRAPHICS_TEXTURE_WHITE 1
#define ENGINE_GRAPHICS_TEXTURE_BLUE 2

using namespace Engine;

struct DrawCtx
{
    u32 vao = 0; // Vertex array object
    u32 vbo = 0; // Vertex buffer object
    u32 ebo = 0; // Element buffer object

    u32 tbo = 0; // Texture buffer object
    u32 lbo = 0; // Light buffer object

    std::vector<Model::Vertex> vertices;
    std::vector<Model::Triangle> triangles;

#if defined GL_BACKEND && !defined EMULATE_GL_ES
    std::vector<u64> textures;
#endif

    std::vector<Light> lights;
};

struct ScreenCtx
{
    u32 vao = 0;
    u32 vbo = 0;

    u32 fbo = 0;
    u32 rbo = 0;
};

struct CubemapCtx
{
    u32 vao = 0;
    u32 vbo = 0;

    u32 fbo = 0;
    u32 rbo = 0;
};

struct DebugCtx
{
    u32 vao = 0;
    u32 vbo = 0;
};

struct DrawCmd
{
    u32 prim_count = 0;
    u32 instance_count = 0;
    u32 first_index = 0;
    u32 base_vertex = 0;
    u32 base_instance = 0;
};

struct DrawBatch
{
    bool bound = false;
    i32 base_instance = 0;

    u32 dbo = 0;
    std::vector<u8> data;

    u32 cbo = 0;
    std::vector<DrawCmd> cmds;
};

struct DrawData
{
    Mat4 matrix = Mat4::Identity();

    Color diffuse = Color(1, 1, 1, 1);

    f32 metallic = 0.5f;
    f32 roughness = 0.5f;
    f32 ao = 0.5f;
    f32 animationFrames = 0;

    i32 albedoMap = -1;
    i32 normalMap = -1;
    i32 emmisionMap = -1;
    i32 animationIdx = -1;

    i32 metallicMap = -1;
    i32 roughnessMap = -1;
    i32 aoMap = -1;
    i32 animationTime = 0;
};

static DrawCtx ctx;
static CubemapCtx screen_ctx;
static CubemapCtx cubemap_ctx;
static DebugCtx debug_ctx;

static DrawBatch batch;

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

static void APIENTRY OglDebugOutput(GLenum source, GLenum type, u32 id, GLenum severity, GLsizei length, const char* message, const void* userParam)
{
    // Ignore non-significant error/warning codes
    if (id == 131169 || id == 131185 || id == 131218 || id == 131204)
        return;

    Log::Debug("GL message ID:({}) - Source:({}) - Type:({}) - Severity:({})\n{}", id, GetGlSource(source), GetGlType(type), GetGlSeverity(severity), message);
}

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

    //std::string fontpath = fileio::get_path("[games]/shared/fonts/FontAwesome5FreeSolid900.otf");
    //io.Fonts->AddFontFromFileTTF(fontpath.c_str(), iconSize * UIScale, &config, icons_ranges);

    const std::string iniPath = File::GetPath("[save]/imgui.ini");
    const char* constStr = iniPath.c_str();
    const std::size_t pathSize = iniPath.size() + 1;
    char* str = new char[pathSize];
    strcpy_s(str, pathSize, constStr);
    io.IniFilename = str;

    return true;
}

static bool InitializeOglDebug()
{
#if defined GL_BACKEND
    i32 flags;
    glGetIntegerv(GL_CONTEXT_FLAGS, &flags);
    if (flags & GL_CONTEXT_FLAG_DEBUG_BIT)
    {
        // Initialize debug output
        glEnable(GL_DEBUG_OUTPUT);
        glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
        glDebugMessageCallback(OglDebugOutput, nullptr);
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

static void PrintOglInfo()
{
    i32 numOfExtensions;
    glGetIntegerv(GL_NUM_EXTENSIONS, &numOfExtensions);
    Log::Debug("GL Supported extensions ({}):", numOfExtensions);
    for (i32 i = 0; i < numOfExtensions; i++)
    {
        Log::Debug((const char*)glGetStringi(GL_EXTENSIONS, i));
    }
}

static void InitializeCtxBuffers()
{
    glGenVertexArrays(1, &ctx.vao);
    glGenBuffers(1, &ctx.vbo);
    glGenBuffers(1, &ctx.ebo);

#if defined GL_BACKEND && !defined EMULATE_GL_ES
    glGenBuffers(1, &ctx.tbo);
#endif
    glGenBuffers(1, &ctx.lbo);

    glGenBuffers(1, &batch.dbo);
    glGenBuffers(1, &batch.cbo);

    glBindVertexArray(ctx.vao);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ctx.ebo);

    glBindBuffer(GL_ARRAY_BUFFER, ctx.vbo);
    for (i32 i = 0; i < 8; i++)
    {
        glEnableVertexAttribArray(i);
        glVertexAttribPointer(i, 4, GL_FLOAT, GL_FALSE, sizeof(Model::Vertex), (GLvoid*)(i * sizeof(Vec4)));
    }
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    glBindBuffer(GL_ARRAY_BUFFER, batch.dbo);
    for (i32 i = 0; i < 6; i++)
    {
        glEnableVertexAttribArray(8 + i);
        glVertexAttribPointer(8 + i, 4, GL_FLOAT, GL_FALSE, 32 * sizeof(f32), (GLvoid*)(i * sizeof(Vec4)));
        glVertexAttribDivisor(8 + i, 1);
    }
    for (i32 i = 5; i < 8; i++)
    {
        glEnableVertexAttribArray(8 + i);
        glVertexAttribIPointer(8 + i, 4, GL_INT, 32 * sizeof(i32), (GLvoid*)(i * sizeof(Vec4i)));
        glVertexAttribDivisor(8 + i, 1);
    }
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    glBindVertexArray(0);

#if defined GL_BACKEND && !defined EMULATE_GL_ES
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, ctx.tbo);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, ctx.tbo);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
#endif

    glBindBuffer(GL_SHADER_STORAGE_BUFFER, ctx.lbo);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, ctx.lbo);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);

    //glBindBuffer(GL_SHADER_STORAGE_BUFFER, BufferName[buffer::ATOMIC_COUNTER]);
    //glBufferStorage(GL_SHADER_STORAGE_BUFFER, sizeof(GLuint), nullptr, GL_MAP_WRITE_BIT);
    //glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);

    // Setup screen context
    glGenVertexArrays(1, &screen_ctx.vao);
    glGenBuffers(1, &screen_ctx.vbo);
    glBindVertexArray(screen_ctx.vao);
    glBindBuffer(GL_ARRAY_BUFFER, screen_ctx.vbo);
    static f32 screen_verts[] =
    {
        -1.0f,  1.0f, 0.0f, 0.0f, 1.0f, -1.0f, -1.0f, 0.0f, 0.0f, 0.0f, 1.0f,  1.0f, 0.0f, 1.0f, 1.0f, 1.0f, -1.0f, 0.0f, 1.0f, 0.0f,
    };
    glBufferData(GL_ARRAY_BUFFER, sizeof(screen_verts), &screen_verts, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(f32), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(f32), (void*)(3 * sizeof(f32)));
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindVertexArray(0);

    glGenFramebuffers(1, &screen_ctx.fbo);
    glGenRenderbuffers(1, &screen_ctx.rbo);

    // Setup cubemap context
    glGenVertexArrays(1, &cubemap_ctx.vao);
    glGenBuffers(1, &cubemap_ctx.vbo);
    glBindVertexArray(cubemap_ctx.vao);
    glBindBuffer(GL_ARRAY_BUFFER, cubemap_ctx.vbo);
    static f32 cubemap_verts[] =
    {
        -1.0f,  1.0f, -1.0f, -1.0f, -1.0f, -1.0f, 1.0f, -1.0f, -1.0f, 1.0f, -1.0f, -1.0f, 1.0f,  1.0f, -1.0f, -1.0f,  1.0f, -1.0f,
        -1.0f, -1.0f,  1.0f, -1.0f, -1.0f, -1.0f, -1.0f,  1.0f, -1.0f, -1.0f,  1.0f, -1.0f, -1.0f,  1.0f,  1.0f, -1.0f, -1.0f,  1.0f,
         1.0f, -1.0f, -1.0f, 1.0f, -1.0f,  1.0f, 1.0f,  1.0f,  1.0f, 1.0f,  1.0f,  1.0f, 1.0f,  1.0f, -1.0f, 1.0f, -1.0f, -1.0f,
        -1.0f, -1.0f,  1.0f, -1.0f,  1.0f,  1.0f, 1.0f,  1.0f,  1.0f, 1.0f,  1.0f,  1.0f, 1.0f, -1.0f,  1.0f, -1.0f, -1.0f,  1.0f,
        -1.0f,  1.0f, -1.0f, 1.0f,  1.0f, -1.0f, 1.0f,  1.0f,  1.0f, 1.0f,  1.0f,  1.0f, -1.0f,  1.0f,  1.0f, -1.0f,  1.0f, -1.0f,
        -1.0f, -1.0f, -1.0f, -1.0f, -1.0f,  1.0f, 1.0f, -1.0f, -1.0f, 1.0f, -1.0f, -1.0f, -1.0f, -1.0f,  1.0f, 1.0f, -1.0f,  1.0f
    };
    glBufferData(GL_ARRAY_BUFFER, sizeof(cubemap_verts), &cubemap_verts, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(f32), (void*)0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindVertexArray(0);

    glGenFramebuffers(1, &cubemap_ctx.fbo);
    glGenRenderbuffers(1, &cubemap_ctx.rbo);


}

static void UpdateCtxBufferData()
{
    glBindBuffer(GL_ARRAY_BUFFER, ctx.vbo);
    glBufferData(GL_ARRAY_BUFFER, ctx.vertices.size() * sizeof(Model::Vertex), ctx.vertices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ctx.ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, ctx.triangles.size() * sizeof(Model::Triangle), ctx.triangles.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
}

static void UpdateBatchBufferData()
{
    glBindBuffer(GL_ARRAY_BUFFER, batch.dbo);
    glBufferData(GL_ARRAY_BUFFER, batch.data.size() * sizeof(u8), batch.data.data(), GL_DYNAMIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    glBindBuffer(GL_DRAW_INDIRECT_BUFFER, batch.cbo);
    glBufferData(GL_DRAW_INDIRECT_BUFFER, batch.cmds.size() * sizeof(DrawCmd), batch.cmds.data(), GL_DYNAMIC_DRAW);
    glBindBuffer(GL_DRAW_INDIRECT_BUFFER, 0);

#if defined GL_BACKEND && !defined EMULATE_GL_ES
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, ctx.tbo);
    glBufferData(GL_SHADER_STORAGE_BUFFER, ctx.textures.size() * sizeof(u64), ctx.textures.data(), GL_DYNAMIC_DRAW);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
#endif

    glBindBuffer(GL_SHADER_STORAGE_BUFFER, ctx.lbo);
    glBufferData(GL_SHADER_STORAGE_BUFFER, ctx.lights.size() * sizeof(Light), ctx.lights.data(), GL_DYNAMIC_DRAW);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
}

GraphicsSettings& Graphics::GetSettings()
{
    static GraphicsSettings settings;
    return settings;
}

bool Graphics::Initialize(void* device)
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

    if (!InitializeOglDebug())
        Log::Warning("GL debug output not supported.");

    // Initialize ImGui
    if (!InitializeImGui(glfwWindow))
    {
        Log::Error("Failed to initialize ImGui!");
        return false;
    }

    PrintOglInfo();

    InitializeCtxBuffers();
    //InitializeDebugDraw();

    return true;
}

void Graphics::Reload()
{
    ctx.vertices.clear();
    ctx.triangles.clear();
    UpdateCtxBufferData();

    batch.data.clear();
    batch.cmds.clear();
    UpdateBatchBufferData();
}

void Graphics::Shutdown()
{
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();

    //ShutdownDebugDraw();
}

#define GPU_MEMORY_INFO_DEDICATED_VIDMEM_NVX          0x9047
#define GPU_MEMORY_INFO_TOTAL_AVAILABLE_MEMORY_NVX    0x9048
#define GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NVX  0x9049
#define GPU_MEMORY_INFO_EVICTION_COUNT_NVX            0x904A
#define GPU_MEMORY_INFO_EVICTED_MEMORY_NVX            0x904B

#define VBO_FREE_MEMORY_ATI                     0x87FB
#define TEXTURE_FREE_MEMORY_ATI                 0x87FC
#define RENDERBUFFER_FREE_MEMORY_ATI            0x87FD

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

static bool CompileShader(GLuint* shader, GLenum type, const GLchar* source)
{
    GLint status;

    if (!source)
    {
        Log::Error("Failed to compile empty shader");
        return false;
    }

    *shader = glCreateShader(type);
    glShaderSource(*shader, 1, &source, nullptr);

    glCompileShader(*shader);

//#if defined(DEBUG)
    GLint log_length = 0;
    glGetShaderiv(*shader, GL_INFO_LOG_LENGTH, &log_length);
    if (log_length > 1)
    {
        GLchar* log = static_cast<GLchar*>(malloc(log_length));
        glGetShaderInfoLog(*shader, log_length, &log_length, log);
        if (log) Log::Error("Program compile log: {}", log);
        free(log);
    }
//#endif

    glGetShaderiv(*shader, GL_COMPILE_STATUS, &status);
    if (status == 0)
    {
        glDeleteShader(*shader);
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

bool Graphics::CreateShader(Shader& shader)
{
    auto vsStr = std::string(GLSL_VERT_SHADER) + shader.GetSource();
    auto fsStr = std::string(GLSL_FRAG_SHADER) + shader.GetSource();

    const char* const vsSrc = vsStr.c_str();
    const char* const fsSrc = fsStr.c_str();

    GLuint vert_shader = 0;
    GLuint frag_shader = 0;

    u32 program = glCreateProgram();

    GLboolean ret = CompileShader(&vert_shader, GL_VERTEX_SHADER, vsSrc);
    if (!ret)
    {
        Log::Error("Renderer failed to compile vertex shader");
        return false;
    }

    ret = CompileShader(&frag_shader, GL_FRAGMENT_SHADER, fsSrc);
    if (!ret)
    {
        Log::Error("Renderer failed to compile fragment shader");
        return false;
    }

    glAttachShader(program, vert_shader);
    glAttachShader(program, frag_shader);

    if (!LinkProgram(program))
    {
        glDeleteShader(vert_shader);
        glDeleteShader(frag_shader);
        glDeleteProgram(program);
        Log::Error("Renderer failed to link shader program");
        return false;
    }

    glDeleteShader(vert_shader);
    glDeleteShader(frag_shader);

    shader.id = program;
    return true;
}

template<>
bool Resource<Shader>::Load(const Resource<Shader>& res, Shader& data)
{
    if (res.GetStorageType() == ResourceStorage::DISK)
    {
        std::ifstream is(File::GetPath(res.GetFilename()));
        if (is.fail())
            return false;

        std::stringstream ss;
        ss << is.rdbuf();
        data.SetSource(ss.str());

        // TODO: Parse from file
        std::vector<ShaderParamInfo> params
        {
            ShaderParamInfo { "Albedo", ShaderParamType::COLOR },
            ShaderParamInfo { "Metallic", ShaderParamType::FLOAT },
            ShaderParamInfo { "Roughness", ShaderParamType::FLOAT },
            ShaderParamInfo { "Ao", ShaderParamType::FLOAT },
            ShaderParamInfo { "AlbedoMap", ShaderParamType::TEXTURE_2D },
            ShaderParamInfo { "NormalMap", ShaderParamType::TEXTURE_2D },
            ShaderParamInfo { "EmissionMap", ShaderParamType::TEXTURE_2D },
            ShaderParamInfo { "MetallicMap", ShaderParamType::TEXTURE_2D },
            ShaderParamInfo { "RoughnessMap", ShaderParamType::TEXTURE_2D },
            ShaderParamInfo { "AoMap", ShaderParamType::TEXTURE_2D },
        };
        data.SetParams(params);
    }

    return true;
}

template<>
bool Resource<Shader>::Unload(const Resource<Shader>& res, Shader& data)
{
    return true;
}

template<>
bool Resource<Shader>::Save(const std::string& filename, const Resource<Shader>& res, const Shader& data)
{
    return false;
}

static void GetFormats(i32 channels, GLint& internalFormat, GLenum& format)
{
    switch (channels)
    {
    case 1:
        internalFormat = GL_R8; format = GL_RED;
        break;
    case 3:
        internalFormat = GL_RGB; format = GL_RGBA;
        break;
    case 4:
        internalFormat = GL_RGBA; format = GL_RGBA;
        break;
    default:
        ASSERT(false, "Invalid texture format!");
    }
}

bool Graphics::CreateTexture2D(Texture2D& texture)
{
#if defined GL_BACKEND && !defined EMULATE_GL_ES
    GLint internalFormat = GL_INVALID_VALUE;
    GLenum format = GL_INVALID_VALUE;
    GetFormats(texture.channels, internalFormat, format);

    glGenTextures(1, &texture.id);
    glBindTexture(GL_TEXTURE_2D, texture.id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);

    glTexImage2D(GL_TEXTURE_2D, 0, internalFormat, texture.width, texture.height, 0, format, GL_UNSIGNED_BYTE, texture.pixels.data());
    glGenerateMipmap(GL_TEXTURE_2D);

    glBindTexture(GL_TEXTURE_2D, 0);
    return true;

#elif defined GLES_BACKEND || defined EMULATE_GL_ES
    // TODO: Use bindless textures if supported, otherwise texture array
    //#if defined GL_BACKEND
    //#elif defined GLES_BACKEND
    //#endif

    // Generate an array texture
    const i32 textureWidth = MAX_TEXTURE_SIZE;
    const i32 textureHeight = MAX_TEXTURE_SIZE;
    const i32 textureCount = MAX_TEXTURE_COUNT;

    if (ctx.tbo == 0)
    {
        glGenTextures(1, &ctx.tbo);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D_ARRAY, ctx.tbo);

        // Create storage for the texture
        glTexStorage3D(GL_TEXTURE_2D_ARRAY, 1, GL_RGBA8, textureWidth, textureHeight, textureCount);

        // This is required to generate mipmaps, the entire texture array needs to be filled
        // TODO: Check if mipmap works after changing texture data after zeroing.
        long long size = (long long)4 * textureWidth * textureHeight * textureCount;
        auto pData = new u8[size];
        memset(pData, 0, size);
        glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, 0, textureWidth, textureHeight, textureCount, GL_RGBA, GL_UNSIGNED_BYTE, pData);
        delete[] pData;

        glGenerateMipmap(GL_TEXTURE_2D_ARRAY);

        // TODO: Research compression
        ////glClearTexSubImage();
        ////glCompressedTexSubImage3D(,)
    }
    else
    {
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D_ARRAY, ctx.tbo);
    }

    Texture texture;
    texture.data = res;

    if (!res.IsLoaded() && !res.Load())
    {
        Log::Error("Failed to load texture: {}", res.GetFilename());
        return -1;
    }

    const auto& data = res.GetData();
    ASSERT(data.channels == 4, "Only RGBA textures can be loaded!");

    int currentTexture = textures.size();
    ASSERT(currentTexture < textureCount, "Max number of texture slots reached!");

    auto pData = new u8[(long long)4 * textureWidth * textureHeight];
    stbir_resize_uint8(data.pixels.data(), data.width, data.height, 0, pData, textureWidth, textureHeight, 0, 4);
    //glPixelStorei(GL_UNPACK_ALIGNMENT, 1); // See: https://www.khronos.org/opengl/wiki/Pixel_Transfer#Pixel_layout
    glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, currentTexture, textureWidth, textureHeight, 1, GL_RGBA, GL_UNSIGNED_BYTE, pData);
    delete[] pData;

    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR); //GL_LINEAR_MIPMAP_LINEAR
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    res.Unload();

    texture.id = currentTexture;
    textures.emplace_back(texture);
    return textures.size() - 1;
#endif
}

template<>
bool Resource<Texture2D>::Load(const Resource<Texture2D>& res, Texture2D& data)
{
    if (res.GetStorageType() == ResourceStorage::DISK)
    {
        stbi_set_flip_vertically_on_load(true);
        auto pData = stbi_load(File::GetPath(res.GetFilename()).c_str(), &data.width, &data.height, &data.channels, 4);
        if (pData == nullptr)
            return false;

        data.channels = 4;

        data.pixels.resize((i64)data.width * (i64)data.height * 4);
        memcpy(data.pixels.data(), pData, data.pixels.size());
        stbi_image_free(pData);
    }

    return true;
}

template<>
bool Resource<Texture2D>::Unload(const Resource<Texture2D>& res, Texture2D& data)
{
    return true;
}

template<>
bool Resource<Texture2D>::Save(const std::string& filename, const Resource<Texture2D>& res, const Texture2D& data)
{
    return false;
}

bool Graphics::CreateCubemap(Cubemap& cubemap)
{
    glGenTextures(1, &cubemap.id);
    glBindTexture(GL_TEXTURE_CUBE_MAP, cubemap.id);

    std::array<Resource<Texture2D>, 6> textures
    {
        cubemap.rightPx, cubemap.leftNx,
        cubemap.topPy, cubemap.bottomNy,
        cubemap.frontPz, cubemap.backNz
    };

    int i = 0;
    for (const auto& texture : textures)
    {
        GLint internalFormat = GL_INVALID_VALUE;
        GLenum format = GL_INVALID_ENUM;
        GetFormats(cubemap.channels, internalFormat, format);

        const auto& data = texture.GetData();
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + (i++), 0, internalFormat, cubemap.width, cubemap.height, 0, format, GL_UNSIGNED_BYTE, data.pixels.data());

        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    }

    return true;
}

template<>
bool Resource<Cubemap>::Load(const Resource<Cubemap>& res, Cubemap& data)
{
    if (res.GetStorageType() == ResourceStorage::DISK)
    {
        if (data.mode == CubemapMode::SIX_SIDED)
        {
            data.rightPx.Load();
            data.leftNx.Load();
            data.topPy.Load();
            data.bottomNy.Load();
            data.frontPz.Load();
            data.backNz.Load();
        }
    }

    return true;
}

template<>
bool Resource<Cubemap>::Unload(const Resource<Cubemap>& res, Cubemap& data)
{
    return true;
}

template<>
bool Resource<Cubemap>::Save(const std::string& filename, const Resource<Cubemap>& res, const Cubemap& data)
{
    return false;
}

bool Graphics::CreateMesh(Model& model)
{
    model.parts.reserve(model.meshes.size());

    for (const auto& mesh : model.meshes)
    {
        std::size_t vidx = ctx.vertices.size();
        ctx.vertices.resize(ctx.vertices.size() + mesh.vertices.size());
        memcpy(&ctx.vertices[vidx], mesh.vertices.data(), mesh.vertices.size() * sizeof(Model::Vertex));

        std::size_t tidx = ctx.triangles.size();
        ctx.triangles.resize(ctx.triangles.size() + mesh.triangles.size());
        memcpy(&ctx.triangles[tidx], mesh.triangles.data(), mesh.triangles.size() * sizeof(Model::Triangle));

        Model::Part part;
        part.primCount = (u32)mesh.triangles.size() * 3;
        part.firstIndex = (u32)tidx * 3;
        part.baseVertex = (u32)vidx;
        model.parts.emplace_back(part);

        //const auto& material = data.materials[mesh.materialIdx];
        //if (material.albedoMap.IsValid()) LoadTextureRes(material.albedoMap);
        //if (material.normalMap.IsValid()) LoadTextureRes(material.normalMap);
        //if (material.emmisionMap.IsValid()) LoadTextureRes(material.emmisionMap);
        //if (material.metallicMap.IsValid()) LoadTextureRes(material.metallicMap);
        //if (material.roughnessMap.IsValid()) LoadTextureRes(material.roughnessMap);
        //if (material.aoMap.IsValid()) LoadTextureRes(material.aoMap);
    }

    UpdateCtxBufferData();
    return true;
}

static Mat4 AssimpMat4(const aiMatrix4x4& m)
{
    Mat4 mm = Mat4::Identity();
    for (u32 i = 0; i < 4; ++i)
        for (u32 j = 0; j < 4; ++j)
            mm[i][j] = m[i][j];
    return mm;
}

static void AssimpLoadNode(const aiScene* pScene, const aiNode* pNode, Model& data)
{
    for (std::size_t i = 0; i < pNode->mNumChildren; ++i)
    {
        auto pChild = pNode->mChildren[i];
        AssimpLoadNode(pScene, pChild, data);
    }

    if (pNode->mNumMeshes == 0)
        return;

    for (std::size_t m = 0; m < pNode->mNumMeshes; ++m)
    {
        auto pMesh = pScene->mMeshes[pNode->mMeshes[m]];
        Model::Mesh mesh;

        if (pScene->HasMaterials())
        {
            mesh.materialIdx = pMesh->mMaterialIndex;
        }

        // Extract vertex data
        mesh.vertices.resize(pMesh->mNumVertices);
        for (std::size_t v = 0; v < pMesh->mNumVertices; ++v)
        {
            auto& vert = mesh.vertices[v];

            const auto& p = pMesh->mVertices[v];
            vert.position = Vec4(p.x, p.y, p.z, 1.0f);

            if (pMesh->HasNormals())
            {
                const auto& n = pMesh->mNormals[v];
                vert.normal = Vec4(n.x, n.y, n.z, 1.0f);
            }

            if (pMesh->HasTangentsAndBitangents())
            {
                const auto& t = pMesh->mTangents[v];
                const auto& bt = pMesh->mBitangents[v];
                vert.tangent = Vec4(t.x, t.y, t.z, 1.0f);
                vert.bitangent = Vec4(bt.x, bt.y, bt.z, 0.0f);
            }

            if (pMesh->HasTextureCoords(0))
            {
                const auto& tc = pMesh->mTextureCoords[0][v];
                vert.texcoord0 = Vec2(tc.x, tc.y);
            }

            if (pMesh->HasVertexColors(0))
            {
                const auto& c = pMesh->mColors[0][v];
                vert.position.w = c.r;
                vert.normal.w = c.g;
                vert.tangent.w = c.b;
                vert.bitangent.w = c.a;
            }
        }

        // Extract bone data
        if (pMesh->HasBones())
        {
            for (u32 b = 0; b < pMesh->mNumBones; ++b)
            {
                const auto pBone = pMesh->mBones[b];

                Model::Bone bone;
                bone.idx = b;
                bone.offset = AssimpMat4(pBone->mOffsetMatrix);
                mesh.armature.bones.insert(std::make_pair(pBone->mName.C_Str(), bone));

                for (u32 w = 0; w < pBone->mNumWeights; w++)
                {
                    const auto& weight = pBone->mWeights[w];
                    auto& vert = mesh.vertices[weight.mVertexId];

                    for (u32 i = 0; i < 4; ++i)
                    {
                        if (vert.bones[i] != -1 && vert.weights[i] > weight.mWeight)
                            continue;

                        vert.bones[i] = (f32)b;
                        vert.weights[i] = weight.mWeight;
                        break;
                    }
                }
            }
        }

        mesh.triangles.resize(pMesh->mNumFaces);
        for (std::size_t f = 0; f < pMesh->mNumFaces; ++f)
        {
            const auto& face = pMesh->mFaces[f];
            assert(face.mNumIndices == 3 && "Only triangles are supported!");

            mesh.triangles[f].a = face.mIndices[0];
            mesh.triangles[f].b = face.mIndices[1];
            mesh.triangles[f].c = face.mIndices[2];
            //for (std::size_t i = 0; i < face.mNumIndices; ++i)
        }

        data.meshes.emplace_back(mesh);
    }
}

static void AssimpCalcHierarchy(const aiScene* pScene, std::unordered_map<std::string, Mat4>& matrices, f32 animTime, aiNode* pNode, const aiMatrix4x4& parent)
{
    /*std::string name = pNode->mName.C_Str();

    const aiAnimation* pAnimation = pScene->mAnimations[0];

    aiMatrix4x4 transform = pNode->mTransformation;

    const aiNodeAnim* pNodeAnim = FindNodeAnim(pAnimation, name);

    if (pNodeAnim)
    {
        // Interpolate scaling and generate scaling transformation matrix
        aiVector3D scale;
        //CalcInterpolatedScaling(Scaling, AnimationTime, pNodeAnim);
        //Matrix4f ScalingM;
        //ScalingM.InitScaleTransform(Scaling.x, Scaling.y, Scaling.z);

        // Interpolate rotation and generate rotation transformation matrix
        aiQuaternion rotation;
        //CalcInterpolatedRotation(RotationQ, AnimationTime, pNodeAnim);
        //Matrix4f RotationM = Matrix4f(RotationQ.GetMatrix());

        // Interpolate translation and generate translation transformation matrix
        aiVector3D translation;
        //CalcInterpolatedPosition(Translation, AnimationTime, pNodeAnim);
        //Matrix4f TranslationM;
        //TranslationM.InitTranslationTransform(Translation.x, Translation.y, Translation.z);

        // Combine the above transformations
        //transform = TranslationM * RotationM * ScalingM;
    }

    aiMatrix4x4 global = parent * transform;

    matrices[name] = m_GlobalInverseTransform * GlobalTransformation * m_BoneInfo[BoneIndex].BoneOffset;

    for (std::size_t i = 0; i < pNode->mNumChildren; i++) {
        Assimp_CalcHierarchy(pScene, matrices, animTime, pNode->mChildren[i], global);
    }*/
}

static bool AssimpLoadTextureResource(const std::string& filename, const aiScene* pScene, const aiMaterial* pMaterial, aiTextureType type, Resource<Texture2D>& resource)
{
    int numTextures = pMaterial->GetTextureCount(type);
    if (numTextures == 0)
        return false;

    aiString textureName;
    if (pMaterial->Get(AI_MATKEY_TEXTURE(type, 0), textureName) != aiReturn_SUCCESS)
        return false;

    if (auto texture = pScene->GetEmbeddedTexture(textureName.C_Str()))
    {
        resource = Resource<Texture2D>(filename + "/" + textureName.C_Str(), ResourceStorage::MEMORY);
        Texture2D data;

        stbi_set_flip_vertically_on_load(true);
        auto pData = stbi_load_from_memory((stbi_uc*)texture->pcData, texture->mWidth * sizeof(aiTexel), &data.width, &data.height, &data.channels, 4);
        if (pData == nullptr)
            return false;

        data.channels = 4;
        data.pixels.resize((i64)data.width * (i64)data.height * 4);
        memcpy(data.pixels.data(), pData, data.pixels.size());
        stbi_image_free(pData);

        return resource.Load(&data);
    }

    resource = Resource<Texture2D>(textureName.C_Str(), ResourceStorage::DISK);
    return true;
}

template<>
bool Resource<Model>::Load(const Resource<Model>& res, Model& data)
{
    if (res.GetStorageType() == ResourceStorage::DISK)
    {
        // Create an instance of the Importer class
        Assimp::Importer importer;
        importer.SetPropertyInteger(AI_CONFIG_PP_SLM_VERTEX_LIMIT, 65536);

        // And have it read the given file with some example postprocessing
        // Usually - if speed is not the most important aspect for you - you'll
        // probably to request more postprocessing than we do in this example.
        const aiScene* pScene = importer.ReadFile(File::GetPath(res.GetFilename()),
            aiProcess_CalcTangentSpace |
            aiProcess_Triangulate |
            aiProcess_JoinIdenticalVertices |
            aiProcess_GenSmoothNormals |
            aiProcess_SplitLargeMeshes |
            //aiProcess_ValidateDataStructure |
            aiProcess_ImproveCacheLocality |
            aiProcess_RemoveRedundantMaterials |
            aiProcess_OptimizeMeshes |
            //aiProcess_OptimizeGraph |
            aiProcess_SortByPType);

        // If the import failed, report it
        if (pScene == nullptr)
        {
            Log::Error(importer.GetErrorString());
            return false;
        }

        // Extract material data
        if (pScene->HasMaterials())
        {
            data.materials.resize(pScene->mNumMaterials);
            for (std::size_t i = 0; i < pScene->mNumMaterials; ++i)
            {
                const auto pMaterial = pScene->mMaterials[i];
                auto& material = data.materials[i];

                aiColor3D c(1.f, 1.f, 1.f);
                if (pMaterial->Get(AI_MATKEY_COLOR_DIFFUSE, c) == aiReturn_SUCCESS)
                    material.diffuse = Vec4(c.r, c.g, c.b, 1.0f);

                // Load textures
                //if (!AssimpLoadTextureResource(filename, pScene, pMaterial, aiTextureType_DIFFUSE, material.albedoMap))
                //    Log::Warning("Failed to load albedo texture from model: {}", filename);
                //
                //if (!AssimpLoadTextureResource(filename, pScene, pMaterial, aiTextureType_NORMALS, material.normalMap))
                //    Log::Warning("Failed to load normal texture from model: {}", filename);
                //
                //if (!AssimpLoadTextureResource(filename, pScene, pMaterial, aiTextureType_METALNESS, material.metallicMap))
                //    Log::Warning("Failed to load metallic texture from model: {}", filename);
                //
                // TODO: texture name is the same as aiTextureType_METALNESS
                //if (!AssimpLoadTextureResource(filename, pScene, pMaterial, aiTextureType_DIFFUSE_ROUGHNESS, material.roughnessMap))
                //    Log::Warning("Failed to load roughness texture from model: {}", filename);
                //
                //if (!AssimpLoadTextureResource(filename, pScene, pMaterial, aiTextureType_AMBIENT_OCCLUSION, material.aoMap))
                //    Log::Warning("Failed to load AO texture from model: {}", filename);
            }
        }

        if (pScene->HasAnimations())
        {
            aiMatrix4x4 rootInvMatrix = pScene->mRootNode->mTransformation;
            rootInvMatrix = rootInvMatrix.Inverse();

            data.animations.resize(pScene->mNumAnimations);
            for (std::size_t i = 0; i < pScene->mNumAnimations; ++i)
            {
                const auto pAnim = pScene->mAnimations[i];
                auto& anim = data.animations[i];

                for (std::size_t j = 0; j < pAnim->mNumChannels; ++j)
                {
                    const auto pChannel = pAnim->mChannels[j];
                    std::vector<Mat4> keyframes;
                    anim.keyframes.insert(std::make_pair(pChannel->mNodeName.C_Str(), keyframes));
                }

                /*f32 time = 0.f;
                bool baking = true;
                while (baking)
                {
                    f32 tps = pAnim->mTicksPerSecond != 0 ? pAnim->mTicksPerSecond : 25.0f;
                    f32 ticks = time * tps;
                    f32 animTime = glm::mod(ticks, (f32)pAnim->mDuration);

                    std::unordered_map<std::string, glm::mat4> matrices;
                    Assimp_CalcHierarchy(pScene, matrices, animTime, pScene->mRootNode, pScene->mRootNode->mTransformation);

                    for (const auto& it : matrices)
                    {
                        auto it2 = anim.keyframes.find(it.first);
                        assert(it2 != anim.keyframes.end() && "");
                        it2->second.emplace_back(it.second);
                    }
                }*/
            }
        }

        // Now we can access the file's contents.
        auto pNode = pScene->mRootNode;
        AssimpLoadNode(pScene, pNode, data);
    }

    // We're done. Everything will be cleaned up by the importer destructor
    return true;
}

template<>
bool Resource<Model>::Unload(const Resource<Model>& res, Model& data)
{
    return true;
}

template<>
bool Resource<Model>::Save(const std::string& filename, const Resource<Model>& res, const Model& data)
{
    return false;
}

#include "Engine/Serialize/Graphics.serial.hpp"
#include <cereal/archives/json.hpp>

template<>
bool Resource<Material>::Load(const Resource<Material>& res, Material& data)
{
    if (res.GetStorageType() == ResourceStorage::DISK)
    {
        std::ifstream file(File::GetPath(res.GetFilename()));
        cereal::JSONInputArchive archive(file);
        archive(cereal::make_nvp("material", data));

        return true;
    }

    return true;
}

template<>
bool Resource<Material>::Unload(const Resource<Material>& res, Material& data)
{
    return true;
}

template<>
bool Resource<Material>::Save(const std::string& filename, const Resource<Material>& res, const Material& data)
{
    std::ofstream file(File::GetPath(filename));
    cereal::JSONOutputArchive archive(file);
    archive(cereal::make_nvp("material", data));
    return true;
}

void Graphics::BatchBegin()
{
    batch.bound = true;
    batch.base_instance = 0;

    batch.data.clear();
    batch.cmds.clear();

    ctx.lights.clear();
    
    // TODO: Remove (DEBUGGING)
    Light light;
    light.position = Vec4(0.5f, -2.0f, 1.0f, 0.0f);
    light.color = Vec4(1.0f, 1.0f, 1.0f, 2.0f);
    ctx.lights.emplace_back(light);
}

#if defined GL_BACKEND && !defined EMULATE_GL_ES
static i32 GetTextureIdx(u32 id)
{
    GLuint64 handle = glGetTextureHandleARB(id);
    if (!glIsTextureHandleResidentARB(handle))
    {
        glMakeTextureHandleResidentARB(handle);
        ctx.textures.emplace_back(handle);
    }

    auto it = std::find(ctx.textures.begin(), ctx.textures.end(), handle);
    ASSERT(it != ctx.textures.end());
    return static_cast<i32>(it - ctx.textures.begin());
}
#endif

void Graphics::BatchInstance(const Mat4& matrix, Material& material)
{
    std::size_t idx = batch.data.size();
    batch.data.resize(batch.data.size() + sizeof(DrawData));

    DrawData data;

#if defined GL_BACKEND && !defined EMULATE_GL_ES
    data.matrix = matrix;
    data.diffuse = material.GetColor("Albedo");
    data.metallic = material.GetFloat("Metallic");
    data.roughness = material.GetFloat("Roughness");
    data.ao = material.GetFloat("Ao");
    data.animationFrames = 0;
    data.albedoMap = GetTextureIdx(material.GetTexture2D("AlbedoMap").GetData().id);
    data.normalMap = GetTextureIdx(material.GetTexture2D("NormalMap").GetData().id);
    data.emmisionMap = GetTextureIdx(material.GetTexture2D("EmissionMap").GetData().id);
    data.animationIdx = 0;// GetTextureIdx(maps.w);
    data.metallicMap = GetTextureIdx(material.GetTexture2D("MetallicMap").GetData().id);
    data.roughnessMap = GetTextureIdx(material.GetTexture2D("RoughnessMap").GetData().id);
    data.aoMap = GetTextureIdx(material.GetTexture2D("AoMap").GetData().id);
    data.animationTime = 0;//GetTextureIdx(mapsPbr.w);

#elif defined GLES_BACKEND || defined EMULATE_GL_ES
    data.matrix = glm::make_mat4(matrix.data);
    data.diffuse = glm::make_vec4(diffuse.data);
    data.metallic = pbr.x;
    data.roughness = pbr.y;
    data.ao = pbr.z;
    data.animationFrames = pbr.w;
    data.albedoMap = maps.x;
    data.normalMap = maps.y;
    data.emmisionMap = maps.z;
    data.animationIdx = maps.w;
    data.metallicMap = mapsPbr.x;
    data.roughnessMap = mapsPbr.y;
    data.aoMap = mapsPbr.z;
    data.animationTime = mapsPbr.w;
#endif

    memcpy(&batch.data[idx], &data, sizeof(DrawData));
}

void Graphics::BatchDraw(const Model& model, int count)
{
    for (const auto& part : model.parts)
    {
        DrawCmd cmd;
        cmd.prim_count = part.primCount;
        cmd.first_index = part.firstIndex;
        cmd.base_vertex = part.baseVertex;
        cmd.instance_count = (u32)count;
        cmd.base_instance = batch.base_instance;

        batch.base_instance += cmd.instance_count;
        batch.cmds.emplace_back(cmd);
    }
}

void Graphics::BatchEnd()
{
    UpdateBatchBufferData();
}

void Graphics::DrawBegin(const Shader& shader)
{
    glEnable(GL_CULL_FACE);
    glCullFace(GL_FRONT);
    glFrontFace(GL_CW);
    
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LEQUAL);

    ASSERT(shader.id != -1, "Shader ID not found!");
    glUseProgram(shader.id);
}

void Graphics::DrawSetFloat(int loc, float v)
{
    glUniform1f(loc, v);
}

void Graphics::DrawSetVec2(int loc, const Vec2& v)
{
    glUniform2fv(loc, 1, v.data);
}

void Graphics::DrawSetVec3(int loc, const Vec3& v)
{
    glUniform3fv(loc, 1, v.data);
}

void Graphics::DrawSetVec4(int loc, const Vec4& v)
{
    glUniform4fv(loc, 1, v.data);
}

void Graphics::DrawSetMat4(int loc, const Mat4& v)
{
    glUniformMatrix4fv(loc, 1, GL_FALSE, v.data);
}

void Graphics::DrawBindTexture2D(int loc, int i, const Texture2D& texture)
{
    ASSERT(texture.id != -1, "Texture ID not found!");

    // TODO: Research
    //glBindTextureUnit(loc, cubemap.id);

    glUniform1i(loc, i);
    glActiveTexture(GL_TEXTURE0 + i);
    glBindTexture(GL_TEXTURE_2D, texture.id);
}

void Graphics::DrawBindCubemap(int loc, int i, const Cubemap& cubemap)
{
    ASSERT(cubemap.id != -1, "Cubemap ID not found!");

    // TODO: Research
    //glBindTextureUnit(loc, cubemap.id);

    glUniform1i(loc, i);
    glActiveTexture(GL_TEXTURE0 + i);
    glBindTexture(GL_TEXTURE_CUBE_MAP, cubemap.id);
}

static GLenum GetMode(Primitive p)
{
    switch (p)
    {
    case Primitive::POINTS: return GL_POINTS;
    case Primitive::LINES: return GL_LINES;
    case Primitive::TRIANGLES: return GL_TRIANGLES;
    default: ASSERT(false, "Mode not supported!"); return 0;
    }
}

void Graphics::DrawEnd(Primitive p)
{
    glBindBuffer(GL_DRAW_INDIRECT_BUFFER, batch.cbo);
    glBindVertexArray(ctx.vao);

#if defined GL_BACKEND && !defined EMULATE_GL_ES
    glMultiDrawElementsIndirect(GetMode(p), GL_UNSIGNED_SHORT, (void*)0, (GLsizei)batch.cmds.size(), 0);

#elif defined GLES_BACKEND || defined EMULATE_GL_ES
    glUniform1i(1, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, ctx.tbo);

    for (std::size_t i = 0; i < batch.cmds.size(); i++)
        glDrawElementsIndirect(GetMode(p), GL_UNSIGNED_SHORT, (void*)(i * sizeof(DrawCmd)));
#endif

    glBindVertexArray(0);
    glBindBuffer(GL_DRAW_INDIRECT_BUFFER, 0);

    glUseProgram(0);
}

Cubemap Graphics::ConvoluteEnvMap(const Shader& shader, const Cubemap& cubemap, int resolution)
{
    Cubemap irradianceMap;
    //irradianceMap.data = INVALID; // TODO: We don't set data to a resource

    glGenTextures(1, &irradianceMap.id);
    glBindTexture(GL_TEXTURE_CUBE_MAP, irradianceMap.id);
    for (u32 i = 0; i < 6; ++i)
    {
#if defined GL_BACKEND && !defined EMULATE_GL_ES
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, 0, GL_RGB16F, resolution, resolution, 0, GL_RGB, GL_FLOAT, nullptr);
#elif defined GLES_BACKEND || defined EMULATE_GL_ES
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, 0, GL_RGB, resolution, resolution, 0, GL_RGB, GL_UNSIGNED_BYTE, nullptr);
#endif
    }

    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);

    glBindFramebuffer(GL_FRAMEBUFFER, cubemap_ctx.fbo);
    glBindRenderbuffer(GL_RENDERBUFFER, cubemap_ctx.rbo);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, resolution, resolution);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, cubemap_ctx.rbo);
    
    Mat4 proj = Mat4::Perspective(90.0f, 1.0f, 0.1f, 10.0f);
    Mat4 views[] =
    {
        Mat4::LookAt(Vec3(0.0f, 0.0f, 0.0f), Vec3(1.0f,  0.0f,  0.0f), Vec3(0.0f, -1.0f,  0.0f)),
        Mat4::LookAt(Vec3(0.0f, 0.0f, 0.0f), Vec3(-1.0f,  0.0f,  0.0f), Vec3(0.0f, -1.0f,  0.0f)),
        Mat4::LookAt(Vec3(0.0f, 0.0f, 0.0f), Vec3(0.0f,  1.0f,  0.0f), Vec3(0.0f,  0.0f,  1.0f)),
        Mat4::LookAt(Vec3(0.0f, 0.0f, 0.0f), Vec3(0.0f, -1.0f,  0.0f), Vec3(0.0f,  0.0f, -1.0f)),
        Mat4::LookAt(Vec3(0.0f, 0.0f, 0.0f), Vec3(0.0f,  0.0f,  1.0f), Vec3(0.0f, -1.0f,  0.0f)),
        Mat4::LookAt(Vec3(0.0f, 0.0f, 0.0f), Vec3(0.0f,  0.0f, -1.0f), Vec3(0.0f, -1.0f,  0.0f))
    };

    glViewport(0, 0, resolution, resolution); // don't forget to configure the viewport to the capture dimensions.
    for (unsigned int i = 0; i < 6; ++i)
    {
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, irradianceMap.id, 0);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        DrawSkybox(shader, cubemap, views[i], proj);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    return irradianceMap;
}

Cubemap Graphics::PrefilterEnvMap(const Shader& shader, const Cubemap& cubemap, int resolution)
{
    Cubemap prefilterMap;

    glGenTextures(1, &prefilterMap.id);
    glBindTexture(GL_TEXTURE_CUBE_MAP, prefilterMap.id);
    for (unsigned int i = 0; i < 6; ++i)
    {
#if defined GL_BACKEND && !defined EMULATE_GL_ES
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, 0, GL_RGB16F, resolution, resolution, 0, GL_RGB, GL_FLOAT, nullptr);
#elif defined GLES_BACKEND || defined EMULATE_GL_ES
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, 0, GL_RGB, resolution, resolution, 0, GL_RGB, GL_UNSIGNED_BYTE, nullptr);
#endif
    }
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); // be sure to set minification filter to mip_linear 
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    // generate mipmaps for the cubemap so OpenGL automatically allocates the required memory.
    glGenerateMipmap(GL_TEXTURE_CUBE_MAP);

    glBindFramebuffer(GL_FRAMEBUFFER, cubemap_ctx.fbo);
    glBindRenderbuffer(GL_RENDERBUFFER, cubemap_ctx.fbo);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, resolution, resolution);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, cubemap_ctx.rbo);

    Mat4 proj = Mat4::Perspective(90.0f, 1.0f, 0.1f, 10.0f);
    Mat4 views[] =
    {
        Mat4::LookAt(Vec3(0.0f, 0.0f, 0.0f), Vec3(1.0f,  0.0f,  0.0f), Vec3(0.0f, -1.0f,  0.0f)),
        Mat4::LookAt(Vec3(0.0f, 0.0f, 0.0f), Vec3(-1.0f,  0.0f,  0.0f), Vec3(0.0f, -1.0f,  0.0f)),
        Mat4::LookAt(Vec3(0.0f, 0.0f, 0.0f), Vec3(0.0f,  1.0f,  0.0f), Vec3(0.0f,  0.0f,  1.0f)),
        Mat4::LookAt(Vec3(0.0f, 0.0f, 0.0f), Vec3(0.0f, -1.0f,  0.0f), Vec3(0.0f,  0.0f, -1.0f)),
        Mat4::LookAt(Vec3(0.0f, 0.0f, 0.0f), Vec3(0.0f,  0.0f,  1.0f), Vec3(0.0f, -1.0f,  0.0f)),
        Mat4::LookAt(Vec3(0.0f, 0.0f, 0.0f), Vec3(0.0f,  0.0f, -1.0f), Vec3(0.0f, -1.0f,  0.0f))
    };

    // pbr: run a quasi monte-carlo simulation on the environment lighting to create a prefilter (cube)map.
    // ----------------------------------------------------------------------------------------------------
    glBindFramebuffer(GL_FRAMEBUFFER, cubemap_ctx.fbo);
    unsigned int maxMipLevels = 5;
    for (unsigned int mip = 0; mip < maxMipLevels; ++mip)
    {
        // reisze framebuffer according to mip-level size.
        unsigned int mipWidth = static_cast<unsigned int>(resolution * std::pow(0.5, mip));
        unsigned int mipHeight = static_cast<unsigned int>(resolution * std::pow(0.5, mip));
        glBindRenderbuffer(GL_RENDERBUFFER, cubemap_ctx.rbo);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, mipWidth, mipHeight);
        glViewport(0, 0, mipWidth, mipHeight);

        float roughness = (float)mip / (float)(maxMipLevels - 1);
        for (unsigned int i = 0; i < 6; ++i)
        {
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, prefilterMap.id, mip);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            
            glUseProgram(shader.id);
            glUniform1f(3, roughness);
            DrawSkybox(shader, cubemap, views[i], proj);
        }
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    return prefilterMap;
}

Texture2D Graphics::GenBrdfLut(const Shader& shader, int resolution)
{
    Texture2D brdfLUTTexture;
    glGenTextures(1, &brdfLUTTexture.id);

    // pre-allocate enough memory for the LUT texture.
    glBindTexture(GL_TEXTURE_2D, brdfLUTTexture.id);
#if defined GL_BACKEND && !defined EMULATE_GL_ES
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RG16F, resolution, resolution, 0, GL_RG, GL_FLOAT, 0);
#elif defined GLES_BACKEND || defined EMULATE_GL_ES
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RG16F, resolution, resolution, 0, GL_RG, GL_FLOAT, 0);
#endif
    
    // be sure to set wrapping mode to GL_CLAMP_TO_EDGE
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    // then re-configure capture framebuffer object and render screen-space quad with BRDF shader.
    glBindFramebuffer(GL_FRAMEBUFFER, screen_ctx.fbo);
    glBindRenderbuffer(GL_RENDERBUFFER, screen_ctx.rbo);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, resolution, resolution);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, brdfLUTTexture.id, 0);

    glViewport(0, 0, resolution, resolution);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    DrawScreen(shader, Texture2D());
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    return brdfLUTTexture;
}

void Graphics::DrawScreen(const Shader& shader, const Texture2D& texture)
{
    ASSERT(shader.id != -1, "Shader ID not found!");

    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);

    glUseProgram(shader.id);
    glBindVertexArray(screen_ctx.vao);

    if (texture.id != -1)
    {
        glUniform1i(0, 0);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, texture.id);
    }

    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);

    glBindVertexArray(0);
    glUseProgram(0);
}

void Graphics::DrawSkybox(const Shader& shader, const Cubemap& cubemap, const Mat4& view, const Mat4& proj)
{
    ASSERT(shader.id != -1, "Shader ID not found!");
    ASSERT(cubemap.id != -1, "Cubemap ID not found!");

    glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);

    glUseProgram(shader.id);
    glBindVertexArray(cubemap_ctx.vao);

    glUniformMatrix4fv(0, 1, GL_FALSE, view.data);
    glUniformMatrix4fv(1, 1, GL_FALSE, proj.data);
    
    glUniform1i(2, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_CUBE_MAP, cubemap.id);
    
    glDrawArrays(GL_TRIANGLES, 0, 36);

    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);

    glBindVertexArray(0);
    glUseProgram(0);
}

//static Shader s_debugShader = INVALID_SHADER;
//static Buffer s_debugBuffer = INVALID_BUFFER;
//static Buffer s_debugBufferObj = INVALID_BUFFER;
//static std::vector<glm::mat4> s_debugLines;
//
//static void Init_DebugDraw()
//{
//    static const char* src =
//        "#ifdef VERT_SHADER\n"
//        "layout (location = 0) in vec4 iPosition;\n"
//        "layout (location = 1) in vec4 iColor;\n"
//        "layout (location = 0) out vec4 ioColor;\n"
//        "layout (location = 0) uniform mat4 uVP;\n"
//        "void main() { ioColor = iColor; gl_Position = uVP * vec4(iPosition.xyz, 1.0); }\n"
//        "#endif\n"
//        "#ifdef FRAG_SHADER\n"
//        "precision mediump float;\n"
//        "layout (location = 0) in vec4 ioColor;\n"
//        "layout (location = 0) out vec4 oFragColor;\n"
//        "void main() { oFragColor = ioColor; }\n"
//        "#endif\n";
//
//    const std::string vertSrc = fmt::format("{}{}{}{}", GLSL_VERSION, GLSL_HEADER, GLSL_VERT_SHADER, src);
//    const std::string fragSrc = fmt::format("{}{}{}{}", GLSL_VERSION, GLSL_HEADER, GLSL_FRAG_SHADER, src);
//    s_debugShader = Load_GlShader(vertSrc, fragSrc, "");
//
//    GLuint vao;
//    glGenVertexArrays(1, &vao);
//    glBindVertexArray(vao);
//
//    GLuint vbo;
//    glGenBuffers(1, &vbo);
//    glBindBuffer(GL_ARRAY_BUFFER, vbo);
//    for (i32 i = 0; i < 2; i++)
//    {
//        glEnableVertexAttribArray(i);
//        glVertexAttribPointer(i, 4, GL_FLOAT, GL_FALSE, 2 * sizeof(glm::vec4), (GLvoid*)(i * sizeof(glm::vec4)));
//    }
//
//    glBindVertexArray(0);
//    s_debugBufferObj = vbo;
//    s_debugBuffer = vao;
//}
//
//static void Dispose_DebugDraw()
//{
//    glDeleteProgram(s_debugShader);
//    glDeleteBuffers(1, &s_debugBuffer);
//}
//
//void Graphics::DrawDebugLine(const glm::vec3& p1, const glm::vec3& p2, const glm::vec4& color)
//{
//    glm::mat4 m;
//    m[0] = glm::vec4(p1, 0.0f); m[1] = color;
//    m[2] = glm::vec4(p2, 0.0f); m[3] = color;
//    s_debugLines.emplace_back(m);
//}
//
//void Graphics::DrawDebugShape(const std::vector<glm::mat4>& lines)
//{
//    s_debugLines.reserve(std::max(s_debugLines.capacity(), s_debugLines.size() + lines.size()));
//    s_debugLines.insert(s_debugLines.end(), lines.begin(), lines.end());
//}
//
//void Graphics::DrawDebugCommands(const Scene& scene)
//{
//    glBindBuffer(GL_ARRAY_BUFFER, s_debugBufferObj);
//    glBufferData(GL_ARRAY_BUFFER, s_debugLines.size() * sizeof(glm::mat4), s_debugLines.data(), GL_DYNAMIC_DRAW);
//    glBindBuffer(GL_ARRAY_BUFFER, 0);
//
//    glBindVertexArray(s_debugBuffer);
//        
//    glUseProgram(s_debugShader);
//    glm::mat4 vp = scene.camera.projection * scene.camera.view;
//    glUniformMatrix4fv(0, 1, GL_FALSE, glm::value_ptr(vp));
//    glDrawArrays(GL_LINES, 0, 2 * (GLsizei)s_debugLines.size());
//
//    glUseProgram(0);
//    glBindVertexArray(0);
//}
//
//void Graphics::ClearDebugCommands()
//{
//    s_debugLines.clear();
//}