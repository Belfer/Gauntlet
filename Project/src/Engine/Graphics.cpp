#include "Engine/Graphics.hpp"

#include "Engine/Log.hpp"
#include "Engine/Window.hpp"

#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <backends/imgui_impl_glfw.h>
#include <backends/imgui_impl_opengl3.h>

#include <unordered_map>

#if defined WIN32
#define GL_BACKEND
#elif defined __arm__
#define GLES_BACKEND
#endif

#if defined GL_BACKEND
#define GLSL_VERSION "#version 460 core\n"
#elif defined GLES_BACKEND
#define GLSL_VERSION "#version 310 es\n"
#endif

#define GLSL_HEADER "#define MAX_SAMPLERS 100\n"

#define GLSL_VERT_SHADER "#define VERT_SHADER\n"
#define GLSL_FRAG_SHADER "#define FRAG_SHADER\n"

#define MAX_SAMPLERS 100

namespace Gaun
{
    struct DrawElementsCommand
    {
        u32 primCount = 0;
        u32 instanceCount = 0;
        u32 firstIndex = 0;
        u32 baseVertex = 0;
        u32 baseInstance = 0;
    };

    struct MeshInfo
    {
        u32 primCount = 0;
        u32 firstIndex = 0;
        u32 baseVertex = 0;
    };

    static i32 g_drawCount = 20;// 1000;
    static std::vector<std::size_t> g_meshes;
    static std::vector<Model> g_models;

    static Buffer g_commandsBuffer = INVALID_BUFFER;
    static Buffer g_modelsBuffer = INVALID_BUFFER;

    static std::unordered_map<std::size_t, MeshInfo> g_meshInfoMap;
    static std::vector<DrawElementsCommand> g_commands;

    static Buffer g_linesBuffer = INVALID_BUFFER;
    static std::vector<glm::mat4> g_lines;

    Shader Graphics::LoadShader(const Resource<ShaderData>& resource)
    {
        resource.Load();

        const std::string src = resource.GetData().text;
        const std::string vertSrc = fmt::format("{}{}{}{}", GLSL_VERSION, GLSL_HEADER, GLSL_VERT_SHADER, src);
        const std::string fragSrc = fmt::format("{}{}{}{}", GLSL_VERSION, GLSL_HEADER, GLSL_FRAG_SHADER, src);

        // Compile vertex shader
        GLuint vertexShader = glCreateShader(GL_VERTEX_SHADER);
        const char* vertSrc_cstr = vertSrc.c_str();
        glShaderSource(vertexShader, 1, &vertSrc_cstr, NULL);
        glCompileShader(vertexShader);

        i32 success;
        char infoLog[1024];
        glGetShaderiv(vertexShader, GL_COMPILE_STATUS, &success);
        if (!success)
        {
            glGetShaderInfoLog(vertexShader, 1024, NULL, infoLog);
            Log::Error("SHADER_COMPILATION_ERROR of type: {}", infoLog);
        }

        // Compile fragment shader
        GLuint fragmentShader(glCreateShader(GL_FRAGMENT_SHADER));
        const char* fragSrc_cstr = fragSrc.c_str();
        glShaderSource(fragmentShader, 1, &fragSrc_cstr, NULL);
        glCompileShader(fragmentShader);

        glGetShaderiv(fragmentShader, GL_COMPILE_STATUS, &success);
        if (!success)
        {
            glGetShaderInfoLog(fragmentShader, 1024, NULL, infoLog);
            Log::Error("SHADER_COMPILATION_ERROR of type: {}", infoLog);
        }

        // Link vertex and fragment shader together
        GLuint program = glCreateProgram();
        glAttachShader(program, vertexShader);
        glAttachShader(program, fragmentShader);
        glLinkProgram(program);

        // Delete shaders objects
        glDeleteShader(vertexShader);
        glDeleteShader(fragmentShader);

        return program;
    }

    Buffer Graphics::LoadBuffer(const std::vector<Resource<MeshData>>& resources)
    {
        // Allocate memory
        std::size_t vertexCount = 0;
        std::size_t indexCount = 0;

        for (const auto& res : resources)
        {
            assert(res.Load() && "Mesh resource not loaded!");
            const auto& meshData = res.GetData();

            vertexCount += meshData.vertices.size();
            indexCount += meshData.indices.size();
        }

        std::vector<MeshData::Vertex> vertices(vertexCount);
        std::vector<u16> indices(indexCount);

        // Copy mesh data into buffers
        std::size_t vertexIdx = 0;
        std::size_t indexIdx = 0;
        for (const auto& res : resources)
        {
            const auto& meshData = res.GetData();

            MeshInfo meshInfo;
            meshInfo.primCount = (u32)meshData.indices.size();
            meshInfo.firstIndex = (u32)indexIdx;
            meshInfo.baseVertex = (u32)vertexIdx;
            g_meshInfoMap.insert(std::make_pair(res.GetHash(), meshInfo));

            memcpy(&vertices[vertexIdx], meshData.vertices.data(), meshData.vertices.size() * sizeof(MeshData::Vertex));
            memcpy(&indices[indexIdx], meshData.indices.data(), meshData.indices.size() * sizeof(u16));

            vertexIdx += meshData.vertices.size();
            indexIdx += meshData.indices.size();
        }

        GLuint vao;
        glGenVertexArrays(1, &vao);
        glBindVertexArray(vao);

        // Create a vertex buffer object
        GLuint vbo;
        glGenBuffers(1, &vbo);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(MeshData::Vertex), vertices.data(), GL_STATIC_DRAW);

        // Specify vertex attributes for the shader
        for (i32 i = 0; i < 4; i++)
        {
            glEnableVertexAttribArray(i);
            glVertexAttribPointer(i, 4, GL_FLOAT, GL_FALSE, sizeof(MeshData::Vertex), (GLvoid*)(i * sizeof(glm::vec4)));
        }

        // Create an element buffer and populate it
        GLuint ebo;
        glGenBuffers(1, &ebo);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(u16), indices.data(), GL_STATIC_DRAW);

        glBindVertexArray(0);

        return vao;
    }

    Texture Graphics::LoadTexture(const std::vector<Resource<TextureData>>& resources)
    {
        // Generate an array texture
        GLuint tex;
        glGenTextures(1, &tex);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D_ARRAY, tex);

        // Create storage for the texture
        GLsizei textureSize = 128;
        glTexStorage3D(GL_TEXTURE_2D_ARRAY, 1, GL_RGB8, textureSize, textureSize, MAX_SAMPLERS);

        char* pData = new char[(long long)3 * textureSize * textureSize];
        for (u32 i = 0; i < MAX_SAMPLERS; ++i)
        {
            glm::uvec3 color = glm::linearRand(glm::uvec3(0), glm::uvec3(255));
            for (GLsizei j = 0; j < textureSize * textureSize; ++j)
                for (GLsizei k = 0; k < 3; ++k)
                    pData[j * 3 + k] = (((j % 16) + (j % 16) / 4) % 2) == 0 ? color[k] : 0;

            glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, i, textureSize, textureSize, 1, GL_RGB, GL_UNSIGNED_BYTE, pData);
        }
        delete[] pData;

        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

        glBindTexture(GL_TEXTURE_2D_ARRAY, 0);

        return tex;
    }

    static void GenerateDrawCommands()
    {
        // Update model matrices and material properties
        if (g_modelsBuffer == INVALID_BUFFER)
            glGenBuffers(1, &g_modelsBuffer);

        glBindBuffer(GL_ARRAY_BUFFER, g_modelsBuffer);
        glBufferData(GL_ARRAY_BUFFER, g_models.size() * sizeof(Model), g_models.data(), GL_DYNAMIC_DRAW);

        for (u32 i = 0; i < 8; i++)
        {
            glEnableVertexAttribArray(4 + i);
            glVertexAttribPointer(4 + i, 4, GL_FLOAT, GL_FALSE, sizeof(Model), (GLvoid*)(i * sizeof(glm::vec4)));
            glVertexAttribDivisor(4 + i, 1);
        }

        // Generate draw commands
        if (g_commandsBuffer == INVALID_BUFFER)
            glGenBuffers(1, &g_commandsBuffer);

        glBindBuffer(GL_DRAW_INDIRECT_BUFFER, g_commandsBuffer);
        glBufferData(GL_DRAW_INDIRECT_BUFFER, g_commands.size() * sizeof(DrawElementsCommand), g_commands.data(), GL_DYNAMIC_DRAW);

        glBindBuffer(GL_ARRAY_BUFFER, g_commandsBuffer);
        glEnableVertexAttribArray(12);
        glVertexAttribIPointer(12, 1, GL_UNSIGNED_INT, sizeof(DrawElementsCommand), (void*)(4 * sizeof(u32)));
        glVertexAttribDivisor(12, 1);
    }

    void Graphics::Queue(const DrawCommand& cmd)
    {
        u32 instanceCount = (u32)g_models.size();

        for (const auto& model : cmd.models)
            g_models.emplace_back(model);

        DrawElementsCommand cmd2;
        auto it = g_meshInfoMap.find(cmd.mesh.GetHash());
        if (it != g_meshInfoMap.end())
        {
            const auto& meshInfo = it->second;
            cmd2.primCount = meshInfo.primCount;
            cmd2.firstIndex = meshInfo.firstIndex;
            cmd2.baseVertex = meshInfo.baseVertex;
        }
        cmd2.instanceCount = cmd.models.size();
        cmd2.baseInstance = instanceCount;
        g_commands.emplace_back(cmd2);
    }

    void Graphics::Draw(const Pipeline& pipeline)
    {
        i32 width, height;
        Window::GetSize(&width, &height);

        glViewport(0, 0, width, height);
        glClearColor(0.2f, 0.3f, 0.3f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);

        glDisable(GL_CULL_FACE);
        glEnable(GL_DEPTH);
        glEnable(GL_DEPTH_TEST);

        glBindVertexArray(pipeline.buffer);
        GenerateDrawCommands();

        glUseProgram(pipeline.shader);

        glUniformMatrix4fv(0, 1, GL_FALSE, glm::value_ptr(pipeline.camera.view));
        glUniformMatrix4fv(1, 1, GL_FALSE, glm::value_ptr(pipeline.camera.projection));

        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D_ARRAY, pipeline.texture);
        glUniform1i(0, 0);

#if defined GL_BACKEND
        glMultiDrawElementsIndirect(GL_TRIANGLES, GL_UNSIGNED_SHORT, (void*)0, (GLsizei)g_commands.size(), 0);

#elif defined GLES_BACKEND
        for (u32 i = 0; i < g_commands.size(); i++)
            glDrawElementsIndirect(GL_TRIANGLES, GL_UNSIGNED_SHORT, (void*)(i * sizeof(DrawElementsCommand)));

#endif
        glUseProgram(0);
        glBindVertexArray(0);

        g_models.clear();
        g_commands.clear();
    }

    void Graphics::DebugLine(const glm::vec3& p1, const glm::vec3& p2, const glm::vec4& color)
    {
        glm::mat4 m;
        m[0] = glm::vec4(p1, 0.0f);
        m[1] = color;
        m[2] = glm::vec4(p2, 0.0f);
        m[3] = color;
        g_lines.emplace_back(m);
    }

    void Graphics::DebugShape(const std::vector<glm::mat4>& lines)
    {
        g_lines.reserve(std::max(g_lines.capacity(), g_lines.size() + lines.size()));
        g_lines.insert(g_lines.end(), lines.begin(), lines.end());
    }

    static void DrawDebug()
    {
        if (g_linesBuffer == INVALID_BUFFER)
            glGenBuffers(1, &g_linesBuffer);
        glBindBuffer(GL_ARRAY_BUFFER, g_linesBuffer);
        glBufferData(GL_ARRAY_BUFFER, g_lines.size() * sizeof(glm::mat4), g_lines.data(), GL_DYNAMIC_DRAW);
        glDrawArrays(GL_LINES, 0, (GLsizei)g_lines.size() * 2);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }

    static cchar GetGlSource(GLenum source)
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

    static cchar GetGlType(GLenum type)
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

    static cchar GetGlSeverity(GLenum severity)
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

    static void APIENTRY glDebugOutput(GLenum source, GLenum type, u32 id, GLenum severity, GLsizei length, const char* message, const void* userParam)
    {
        // Ignore non-significant error/warning codes
        if (id == 131169 || id == 131185 || id == 131218 || id == 131204)
            return;

        Log::Debug("GL message ID:({}) - Source:({}) - Type:({}) - Severity:({})", id, GetGlSource(source), GetGlType(type), GetGlSeverity(severity));
        Log::Debug(message);
    }

    static bool Init_ImGui(void* pWindow)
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

        if (!ImGui_ImplGlfw_InitForOpenGL((GLFWwindow*)pWindow, true))
        {
            Log::Error("Failed to initialize ImGui GLFW backend!");
            return false;
        }

#if defined WIN32
        if (!ImGui_ImplOpenGL3_Init("#version 330 core\n"))
#elif defined __arm__
        if (!ImGui_ImplOpenGL3_Init("#version 300 es\n"))
#endif
        {
            Log::Error("Failed to initialize ImGui OpenGL backend!");
            return false;
        }

        return true;
    }

    bool Graphics::Initialize()
    {
        // Setup GL load proc
#if defined GL_BACKEND
        if (!gladLoadGLLoader((GLADloadproc)Window::GetLoadProc()))
#elif defined GLES_BACKEND
        if (!gladLoadGLES2Loader((GLADloadproc)Window::GetLoadProc()))
#endif
        {
            Log::Error("Failed to initialize GLAD!");
            return false;
        }

        i32 flags;
        glGetIntegerv(GL_CONTEXT_FLAGS, &flags);
        if (flags & GL_CONTEXT_FLAG_DEBUG_BIT)
        {
            // Initialize debug output
            glEnable(GL_DEBUG_OUTPUT);
            glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
            glDebugMessageCallback(glDebugOutput, nullptr);
            glDebugMessageControl(GL_DONT_CARE, GL_DONT_CARE, GL_DONT_CARE, 0, nullptr, GL_TRUE);
        }
        else
        {
            Log::Warning("GL debug output not supported.");
        }

        i32 numOfExtensions;
        glGetIntegerv(GL_NUM_EXTENSIONS, &numOfExtensions);
        Log::Debug("GL Supported extensions ({}):", numOfExtensions);
        for (i32 i = 0; i < numOfExtensions; i++)
        {
            Log::Debug((const char*)glGetStringi(GL_EXTENSIONS, i));
        }

        // Initialize ImGui
        if (!Init_ImGui(Window::GetWindowPtr()))
        {
            Log::Error("Failed to initialize ImGui!");
            return false;
        }

        return true;
    }

    void Graphics::Shutdown()
    {
        //glDeleteProgram(g_shaderProgram);
        //glDeleteVertexArrays(1, &g_vertexBuffer);
        //glDeleteBuffers(1, &g_arrayBuffer);
        //glDeleteBuffers(1, &g_elementBuffer);
        //glDeleteTextures(1, &g_arrayTexture);

        glDeleteBuffers(1, &g_modelsBuffer);
        glDeleteBuffers(1, &g_commandsBuffer);
        
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplGlfw_Shutdown();
        ImGui::DestroyContext();
    }

    void Graphics::NewFrame()
    {
        ImGui_ImplGlfw_NewFrame();
        ImGui_ImplOpenGL3_NewFrame();
        ImGui::NewFrame();
    }

    void Graphics::Render()
    {
        //DrawDebug();

        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    }
}