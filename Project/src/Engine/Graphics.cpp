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

#include "Engine/Graphics.serial.hpp"
#include <cereal/archives/json.hpp>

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

#define GLSL_VERT_SHADER GLSL_VERSION"#define VERT_SHADER\n"
#define GLSL_FRAG_SHADER GLSL_VERSION"#define FRAG_SHADER\n"

#define GPU_MEMORY_INFO_DEDICATED_VIDMEM_NVX          0x9047
#define GPU_MEMORY_INFO_TOTAL_AVAILABLE_MEMORY_NVX    0x9048
#define GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NVX  0x9049
#define GPU_MEMORY_INFO_EVICTION_COUNT_NVX            0x904A
#define GPU_MEMORY_INFO_EVICTED_MEMORY_NVX            0x904B

#define VBO_FREE_MEMORY_ATI                     0x87FB
#define TEXTURE_FREE_MEMORY_ATI                 0x87FC
#define RENDERBUFFER_FREE_MEMORY_ATI            0x87FD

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

void Graphics::CreateShader(const ShaderInfo& info, ShaderHandle& shader)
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

void Graphics::CreatePipeline(const PipelineInfo& info, Pipeline& pipeline)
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

void Graphics::ClearRenderTarget(const TextureHandle& rt, const float clearColor[4])
{
    glClearColor(clearColor[0], clearColor[1], clearColor[2], clearColor[3]);
    glClear(GL_COLOR_BUFFER_BIT);
}

void Graphics::ClearDepthStencil(const TextureHandle& dt, ClearFlags flags, float depth, int stencil)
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

void Graphics::CreateBuffer(const BufferInfo& info, BufferHandle& buffer)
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

void Graphics::CreateBuffer(const BufferInfo& info, const BufferData& data, BufferHandle& buffer)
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

void Graphics::UpdateBuffer(const BufferHandle& buffer, const BufferData& data)
{
    const auto& buffer_impl = s_buffers[buffer.id];

    glBindBuffer(buffer_impl.target, buffer_impl.handle);
    glBufferData(buffer_impl.target, data.dataSize, data.pData, buffer_impl.usage);
    glBindBuffer(buffer_impl.target, 0);
}

void Graphics::SetVertexBuffers(i32 i, i32 count, const BufferHandle* pBuffs, const u64* offset)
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

void Graphics::SetIndexBuffer(BufferHandle buff, i32 i)
{
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, s_buffers[buff.id].handle);
}

void Graphics::SetStaticVariable(const Pipeline& pipeline, ShaderType shaderType, const char* name, const BufferHandle& buffer)
{
    const auto& pipeline_impl = s_pipelines[pipeline.id];
    const auto& buffer_impl = s_buffers[buffer.id];

    GLuint index = glGetUniformBlockIndex(pipeline_impl.program, name);
    glUniformBlockBinding(pipeline_impl.program, index, 0);

    glBindBufferRange(buffer_impl.target, 0, buffer_impl.handle, 0, buffer_impl.stride);
}

void Graphics::SetPipeline(const Pipeline& pipeline)
{
    const auto& pipeline_impl = s_pipelines[pipeline.id];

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
}

void Graphics::Shutdown()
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

template<>
bool ResourceData<Shader>::Load(const std::string& filename, Shader& data)
{
    std::ifstream is(File::GetPath(filename));
    if (is.fail())
        return false;

    std::stringstream ss;
    ss << is.rdbuf();

    data.SetSource(ss.str());

    return true;
}

template<>
bool ResourceData<Shader>::Save(const std::string& filename, const Shader& data)
{
    return false;
}

template<>
bool ResourceData<Texture>::Load(const std::string& filename, Texture& data)
{
    stbi_set_flip_vertically_on_load(true);
    auto pData = stbi_load(File::GetPath(filename).c_str(), &data.width, &data.height, &data.channels, 4);
    if (pData == nullptr)
        return false;

    data.channels = 4;
    data.depth = 1;

    data.pixels.resize((i64)data.width * (i64)data.height * 4);
    memcpy(data.pixels.data(), pData, data.pixels.size());
    stbi_image_free(pData);

    return true;
}

template<>
bool ResourceData<Texture>::Save(const std::string& filename, const Texture& data)
{
    return false;
}

template<>
bool ResourceData<Material>::Load(const std::string& filename, Material& data)
{
    return true;
}

template<>
bool ResourceData<Material>::Save(const std::string& filename, const Material& data)
{
    return false;
}

static Mat4 AssimpMat4(const aiMatrix4x4& m)
{
    Mat4 mm = Mat4::Identity();
    for (u32 i = 0; i < 4; ++i)
        for (u32 j = 0; j < 4; ++j)
            mm[i][j] = m[i][j];
    return mm;
}

static void AssimpLoadNode(const aiScene* pScene, const aiNode* pNode, Mesh& data)
{
    for (std::size_t i = 0; i < pNode->mNumChildren; ++i)
    {
        auto pChild = pNode->mChildren[i];
        AssimpLoadNode(pScene, pChild, data);
    }

    if (pNode->mNumMeshes == 0)
        return;

    ASSERT(pNode->mNumMeshes == 1 && "Only single meshes supported!");

    std::vector<Vec3> vertices;
    std::vector<Vec4> colors;
    std::vector<Vec3> normals;
    std::vector<Vec3> tangents;
    std::vector<Vec2> uvs;

    std::vector<i32> triangles;

    for (std::size_t m = 0; m < pNode->mNumMeshes; ++m)
    {
        auto pMesh = pScene->mMeshes[pNode->mMeshes[m]];

        //if (pScene->HasMaterials())
        //{
        //    mesh.materialIdx = pMesh->mMaterialIndex;
        //}

        // Extract vertex data
        
        
        vertices.resize(pMesh->mNumVertices);
        colors.resize(pMesh->mNumVertices);
        normals.resize(pMesh->mNumVertices);
        tangents.resize(pMesh->mNumVertices);
        uvs.resize(pMesh->mNumVertices);

        for (std::size_t v = 0; v < pMesh->mNumVertices; ++v)
        {
            auto& vert = vertices[v];

            const auto& p = pMesh->mVertices[v];
            vert = Vec3(p.x, p.y, p.z);

            if (pMesh->HasNormals())
            {
                auto& norm = normals[v];

                const auto& n = pMesh->mNormals[v];
                norm = Vec3(n.x, n.y, n.z);
            }

            if (pMesh->HasTangentsAndBitangents())
            {
                auto& tang = tangents[v];

                const auto& t = pMesh->mTangents[v];
                tang = Vec3(t.x, t.y, t.z);

                //const auto& bt = pMesh->mBitangents[v];
                //bitn = Vec4(bt.x, bt.y, bt.z, 0.0f);
            }

            if (pMesh->HasTextureCoords(0))
            {
                auto& uv = uvs[v];

                const auto& tc = pMesh->mTextureCoords[0][v];
                uv = Vec2(tc.x, tc.y);
            }

            if (pMesh->HasVertexColors(0))
            {
                auto& color = colors[v];

                const auto& c = pMesh->mColors[0][v];
                color = Vec4(c.r, c.g, c.b, c.a);
            }
        }

        // Extract bone data
        //if (pMesh->HasBones())
        //{
        //    for (u32 b = 0; b < pMesh->mNumBones; ++b)
        //    {
        //        const auto pBone = pMesh->mBones[b];
        //
        //        ModelData::Bone bone;
        //        bone.idx = b;
        //        bone.offset = AssimpMat4(pBone->mOffsetMatrix);
        //        mesh.armature.bones.insert(std::make_pair(pBone->mName.C_Str(), bone));
        //
        //        for (u32 w = 0; w < pBone->mNumWeights; w++)
        //        {
        //            const auto& weight = pBone->mWeights[w];
        //            auto& vert = mesh.vertices[weight.mVertexId];
        //
        //            for (u32 i = 0; i < 4; ++i)
        //            {
        //                if (vert.bones[i] != -1 && vert.weights[i] > weight.mWeight)
        //                    continue;
        //
        //                vert.bones[i] = (f32)b;
        //                vert.weights[i] = weight.mWeight;
        //                break;
        //            }
        //        }
        //    }
        //}

        triangles.resize(pMesh->mNumFaces * 3);

        for (std::size_t f = 0; f < pMesh->mNumFaces; ++f)
        {
            const auto& face = pMesh->mFaces[f];
            ASSERT(face.mNumIndices == 3 && "Only triangles are supported!");

            std::size_t idx = f * 3;
            triangles[idx + 0] = face.mIndices[0];
            triangles[idx + 1] = face.mIndices[1];
            triangles[idx + 2] = face.mIndices[2];
        }

        //data.meshes.emplace_back(mesh);
        data = Mesh(vertices, colors, normals, tangents, uvs, triangles);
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

//static bool AssimpLoadTextureResource(const std::string& filename, const aiScene* pScene, const aiMaterial* pMaterial, aiTextureType type, Resource<TextureData>& resource)
//{
//    int numTextures = pMaterial->GetTextureCount(type);
//    if (numTextures == 0)
//        return false;
//
//    aiString textureName;
//    if (pMaterial->Get(AI_MATKEY_TEXTURE(type, 0), textureName) != aiReturn_SUCCESS)
//        return false;
//
//    if (auto texture = pScene->GetEmbeddedTexture(textureName.C_Str()))
//    {
//        resource = Resource<TextureData>(filename + "/" + textureName.C_Str(), ResourceStorage::MEMORY);
//        TextureData data;
//
//        stbi_set_flip_vertically_on_load(true);
//        auto pData = stbi_load_from_memory((stbi_uc*)texture->pcData, texture->mWidth * sizeof(aiTexel), &data.width, &data.height, &data.channels, 4);
//        if (pData == nullptr)
//            return false;
//
//        data.channels = 4;
//        data.pixels.resize((i64)data.width * (i64)data.height * 4);
//        memcpy(data.pixels.data(), pData, data.pixels.size());
//        stbi_image_free(pData);
//
//        return resource.Load(&data);
//    }
//
//    resource = Resource<TextureData>(textureName.C_Str(), ResourceStorage::DISK);
//    return true;
//}

template<>
bool ResourceData<Mesh>::Load(const std::string& filename, Mesh& data)
{
    // Create an instance of the Importer class
    Assimp::Importer importer;
    importer.SetPropertyInteger(AI_CONFIG_PP_SLM_VERTEX_LIMIT, 65536);

    // And have it read the given file with some example postprocessing
    // Usually - if speed is not the most important aspect for you - you'll
    // probably to request more postprocessing than we do in this example.
    const aiScene* pScene = importer.ReadFile(File::GetPath(filename),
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
    //if (pScene->HasMaterials())
    //{
    //    data.materials.resize(pScene->mNumMaterials);
    //    for (std::size_t i = 0; i < pScene->mNumMaterials; ++i)
    //    {
    //        const auto pMaterial = pScene->mMaterials[i];
    //        auto& material = data.materials[i];
    //
    //        aiColor3D c(1.f, 1.f, 1.f);
    //        if (pMaterial->Get(AI_MATKEY_COLOR_DIFFUSE, c) == aiReturn_SUCCESS)
    //            material.diffuse = Vec4(c.r, c.g, c.b, 1.0f);
    //
    //        // Load textures
    //        //if (!AssimpLoadTextureResource(filename, pScene, pMaterial, aiTextureType_DIFFUSE, material.albedoMap))
    //        //    Log::Warning("Failed to load albedo texture from model: {}", filename);
    //        //
    //        //if (!AssimpLoadTextureResource(filename, pScene, pMaterial, aiTextureType_NORMALS, material.normalMap))
    //        //    Log::Warning("Failed to load normal texture from model: {}", filename);
    //        //
    //        //if (!AssimpLoadTextureResource(filename, pScene, pMaterial, aiTextureType_METALNESS, material.metallicMap))
    //        //    Log::Warning("Failed to load metallic texture from model: {}", filename);
    //        //
    //        // TODO: texture name is the same as aiTextureType_METALNESS
    //        //if (!AssimpLoadTextureResource(filename, pScene, pMaterial, aiTextureType_DIFFUSE_ROUGHNESS, material.roughnessMap))
    //        //    Log::Warning("Failed to load roughness texture from model: {}", filename);
    //        //
    //        //if (!AssimpLoadTextureResource(filename, pScene, pMaterial, aiTextureType_AMBIENT_OCCLUSION, material.aoMap))
    //        //    Log::Warning("Failed to load AO texture from model: {}", filename);
    //    }
    //}

    //if (pScene->HasAnimations())
    //{
    //    aiMatrix4x4 rootInvMatrix = pScene->mRootNode->mTransformation;
    //    rootInvMatrix = rootInvMatrix.Inverse();
    //
    //    data.animations.resize(pScene->mNumAnimations);
    //    for (std::size_t i = 0; i < pScene->mNumAnimations; ++i)
    //    {
    //        const auto pAnim = pScene->mAnimations[i];
    //        auto& anim = data.animations[i];
    //
    //        for (std::size_t j = 0; j < pAnim->mNumChannels; ++j)
    //        {
    //            const auto pChannel = pAnim->mChannels[j];
    //            std::vector<Mat4> keyframes;
    //            anim.keyframes.insert(std::make_pair(pChannel->mNodeName.C_Str(), keyframes));
    //        }
    //
    //        /*f32 time = 0.f;
    //        bool baking = true;
    //        while (baking)
    //        {
    //            f32 tps = pAnim->mTicksPerSecond != 0 ? pAnim->mTicksPerSecond : 25.0f;
    //            f32 ticks = time * tps;
    //            f32 animTime = glm::mod(ticks, (f32)pAnim->mDuration);
    //
    //            std::unordered_map<std::string, glm::mat4> matrices;
    //            Assimp_CalcHierarchy(pScene, matrices, animTime, pScene->mRootNode, pScene->mRootNode->mTransformation);
    //
    //            for (const auto& it : matrices)
    //            {
    //                auto it2 = anim.keyframes.find(it.first);
    //                assert(it2 != anim.keyframes.end() && "");
    //                it2->second.emplace_back(it.second);
    //            }
    //        }*/
    //    }
    //}

    // Now we can access the file's contents.
    auto pNode = pScene->mRootNode;
    AssimpLoadNode(pScene, pNode, data);

    // Create buffers

    struct Vertex { Vec3 pos; Vec4 col; };
    std::vector<Vertex> vertices;
    vertices.resize(data.GetVertices().size());

    for (std::size_t i = 0; i < vertices.size(); i++)
    {
        auto& v = vertices[i];
        v.pos = data.GetVertices()[i];
        v.col = data.GetColors()[i];
    }

    BufferInfo vbInfo;
    vbInfo.strideBytes = sizeof(Vertex);
    vbInfo.usage = UsageFlags::IMMUTABLE;
    vbInfo.bindFlags = BindFlags::VERTEX_BUFFER;

    BufferData vbData;
    vbData.pData = vertices.data();
    vbData.dataSize = vertices.size() * sizeof(Vertex);

    Graphics::CreateBuffer(vbInfo, vbData, data.vbuffers);

    auto indices = data.GetTriangles();

    BufferInfo ibInfo;
    ibInfo.usage = UsageFlags::IMMUTABLE;
    ibInfo.bindFlags = BindFlags::INDEX_BUFFER;

    BufferData ibData;
    ibData.pData = indices.data();
    ibData.dataSize = indices.size() * sizeof(i32);

    Graphics::CreateBuffer(ibInfo, ibData, data.ibuffer);

    // We're done. Everything will be cleaned up by the importer destructor
    return true;
}

template<>
bool ResourceData<Mesh>::Save(const std::string& filename, const Mesh& data)
{
    return false;
}