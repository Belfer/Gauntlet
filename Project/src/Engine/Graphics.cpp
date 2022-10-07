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
        uint primCount = 0;
        uint instanceCount = 0;
        uint firstIndex = 0;
        uint baseVertex = 0;
        uint baseInstance = 0;
    };

    struct MeshInfo
    {
        uint primCount = 0;
        uint firstIndex = 0;
        uint baseVertex = 0;
    };

    struct Model
    {
        glm::mat4 matrix = glm::mat4(1.0f);
        uint material = 0;
        char pad[15 * 4];
    };

    static int g_drawCount = 20;// 1000;
    static std::vector<std::size_t> g_meshes;
    static std::vector<Model> g_models;

    //static Shader g_shaderProgram = INVALID_SHADER;
    //static Buffer g_vertexBuffer = INVALID_BUFFER;
    //static Buffer g_arrayBuffer = INVALID_BUFFER;
    //static Buffer g_elementBuffer = INVALID_BUFFER;
    static Buffer g_indirectBuffer = INVALID_BUFFER;
    static Buffer g_modelBuffer = INVALID_BUFFER;
    //static Texture g_arrayTexture = INVALID_TEXTURE;

    static std::vector<MeshData::Vertex> g_vertices;
    static std::vector<MeshData::Vertex> g_indices;

    static std::unordered_map<std::size_t, MeshInfo> g_meshInfoMap;
    static std::vector<DrawElementsCommand> g_commands;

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

        int success;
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

        g_vertices.resize(vertexCount);
        g_indices.resize(indexCount);

        // Copy mesh data into buffers
        uint vertexIdx = 0;
        uint indexIdx = 0;
        for (const auto& res : resources)
        {
            const auto& meshData = res.GetData();

            MeshInfo meshInfo;
            meshInfo.primCount = meshData.indices.size();
            meshInfo.firstIndex = indexIdx;
            meshInfo.baseVertex = vertexIdx;
            g_meshInfoMap.insert(std::make_pair(res.GetHash(), meshInfo));

            memcpy(&g_vertices[vertexIdx], meshData.vertices.data(), meshData.vertices.size() * sizeof(MeshData::Vertex));
            memcpy(&g_indices[indexIdx], meshData.indices.data(), meshData.indices.size() * sizeof(ushort));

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
        glBufferData(GL_ARRAY_BUFFER, g_vertices.size() * sizeof(MeshData::Vertex), g_vertices.data(), GL_STATIC_DRAW);

        // Specify vertex attributes for the shader
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(MeshData::Vertex), (GLvoid*)(0));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(MeshData::Vertex), (GLvoid*)(3 * sizeof(float)));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(MeshData::Vertex), (GLvoid*)(6 * sizeof(float)));
        glEnableVertexAttribArray(3);
        glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(MeshData::Vertex), (GLvoid*)(9 * sizeof(float)));

        // Create an element buffer and populate it
        GLuint ebo;
        glGenBuffers(1, &ebo);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, g_indices.size() * sizeof(ushort), g_indices.data(), GL_STATIC_DRAW);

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
        for (uint i = 0; i < MAX_SAMPLERS; ++i)
        {
            glm::uvec3 color = glm::linearRand(glm::uvec3(0), glm::uvec3(255));
            for (uint j = 0; j < textureSize * textureSize; ++j)
                for (uint k = 0; k < 3; ++k)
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

    static void GenerateDrawCommands(const std::vector<DrawCommand>& cmds)
    {
        // Update model matrices and material properties
        g_models.resize(cmds.size());
        for (uint i = 0; i < cmds.size(); ++i)
        {
            g_models[i].matrix = cmds[i].model;
            g_models[i].material = i % MAX_SAMPLERS;
        }

        if (g_modelBuffer == INVALID_BUFFER)
            glGenBuffers(1, &g_modelBuffer);

        glBindBuffer(GL_ARRAY_BUFFER, g_modelBuffer);
        glBufferData(GL_ARRAY_BUFFER, g_models.size() * sizeof(Model), g_models.data(), GL_DYNAMIC_DRAW);

        for (uint i = 0; i < 4; i++)
        {
            glEnableVertexAttribArray(4 + i);
            glVertexAttribPointer(4 + i, 4, GL_FLOAT, GL_FALSE, sizeof(Model), (GLvoid*)(i * sizeof(glm::vec4)));
            glVertexAttribDivisor(4 + i, 1);
        }

        glEnableVertexAttribArray(8);
        glVertexAttribPointer(8, 1, GL_UNSIGNED_INT, GL_FALSE, sizeof(Model), (GLvoid*)(4 * sizeof(glm::vec4)));
        glVertexAttribDivisor(8, 1);

        // Generate draw commands
#define DRAW_INSTANCED
#ifdef DRAW_INSTANCED
        g_commands.resize(5);
        for (uint i = 0; i < g_commands.size(); ++i)
        {
            DrawElementsCommand& cmd = g_commands[i];

            const auto& meshInfo = g_meshInfoMap.find(cmds[0].mesh.GetHash())->second;
            cmd.primCount = meshInfo.primCount;
            cmd.firstIndex = meshInfo.firstIndex;
            cmd.baseVertex = meshInfo.baseVertex;

            g_commands[i].instanceCount = g_drawCount / g_commands.size();
            g_commands[i].baseInstance = i;
        }
#else
        g_commands.resize(g_models.size());
        for (uint i = 0; i < g_models.size(); ++i)
        {
            auto it = g_meshInfoMap.find(cmds[i].mesh.GetHash());
            if (it == g_meshInfoMap.end())
            {
                Log::Error("Failed to set command buffer at {}. No valid mesh was set!", i);
                g_commands[i] = DrawElementsCommand();
                continue;
            }

            DrawElementsCommand& cmd = g_commands[i];

            const auto& meshInfo = it->second;
            cmd.primCount = meshInfo.primCount;
            cmd.firstIndex = meshInfo.firstIndex;
            cmd.baseVertex = meshInfo.baseVertex;

            g_commands[i].instanceCount = 1;
            g_commands[i].baseInstance = i;
        }
#endif

        if (g_indirectBuffer == INVALID_BUFFER)
            glGenBuffers(1, &g_indirectBuffer);

        glBindBuffer(GL_DRAW_INDIRECT_BUFFER, g_indirectBuffer);
        glBufferData(GL_DRAW_INDIRECT_BUFFER, g_commands.size() * sizeof(DrawElementsCommand), g_commands.data(), GL_DYNAMIC_DRAW);

        glBindBuffer(GL_ARRAY_BUFFER, g_indirectBuffer);
        glEnableVertexAttribArray(12);
        glVertexAttribIPointer(12, 1, GL_UNSIGNED_INT, sizeof(DrawElementsCommand), (void*)(4 * sizeof(uint)));
        glVertexAttribDivisor(12, 1);
    }

    void Graphics::Draw(const Pipeline& pipeline, const std::vector<DrawCommand>& cmds)
    {
        int width, height;
        Window::GetSize(&width, &height);

        glViewport(0, 0, width, height);
        glClearColor(0.2f, 0.3f, 0.3f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);

        glDisable(GL_CULL_FACE);
        glEnable(GL_DEPTH);
        glEnable(GL_DEPTH_TEST);

        glBindVertexArray(pipeline.buffer);
        GenerateDrawCommands(cmds);

        glUseProgram(pipeline.shader);

        glUniformMatrix4fv(0, 1, GL_FALSE, glm::value_ptr(pipeline.camera.view));
        glUniformMatrix4fv(1, 1, GL_FALSE, glm::value_ptr(pipeline.camera.projection));

        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D_ARRAY, pipeline.texture);
        glUniform1i(0, 0);

#if defined GL_BACKEND
        glMultiDrawElementsIndirect(GL_TRIANGLES, GL_UNSIGNED_SHORT, (void*)0, g_commands.size(), 0);

#elif defined GLES_BACKEND
        for (uint i = 0; i < g_commands.size(); i++)
            glDrawElementsIndirect(GL_TRIANGLES, GL_UNSIGNED_SHORT, (void*)(i * sizeof(DrawElementsCommand)));

#endif
        glUseProgram(0);
        glBindVertexArray(0);
    }

    static void APIENTRY glDebugOutput(GLenum source, GLenum type, uint id, GLenum severity, GLsizei length, const char* message, const void* userParam)
    {
        // Ignore non-significant error/warning codes
        if (id == 131169 || id == 131185 || id == 131218 || id == 131204)
            return;

        Log::Debug("GL message ({}):", id);

        switch (source)
        {
        case GL_DEBUG_SOURCE_API:             Log::Debug("Source: API"); break;
        case GL_DEBUG_SOURCE_WINDOW_SYSTEM:   Log::Debug("Source: Window System"); break;
        case GL_DEBUG_SOURCE_SHADER_COMPILER: Log::Debug("Source: Shader Compiler"); break;
        case GL_DEBUG_SOURCE_THIRD_PARTY:     Log::Debug("Source: Third Party"); break;
        case GL_DEBUG_SOURCE_APPLICATION:     Log::Debug("Source: Application"); break;
        case GL_DEBUG_SOURCE_OTHER:           Log::Debug("Source: Other"); break;
        }

        switch (type)
        {
        case GL_DEBUG_TYPE_ERROR:               Log::Debug("Type: Error"); break;
        case GL_DEBUG_TYPE_DEPRECATED_BEHAVIOR: Log::Debug("Type: Deprecated Behaviour"); break;
        case GL_DEBUG_TYPE_UNDEFINED_BEHAVIOR:  Log::Debug("Type: Undefined Behaviour"); break;
        case GL_DEBUG_TYPE_PORTABILITY:         Log::Debug("Type: Portability"); break;
        case GL_DEBUG_TYPE_PERFORMANCE:         Log::Debug("Type: Performance"); break;
        case GL_DEBUG_TYPE_MARKER:              Log::Debug("Type: Marker"); break;
        case GL_DEBUG_TYPE_PUSH_GROUP:          Log::Debug("Type: Push Group"); break;
        case GL_DEBUG_TYPE_POP_GROUP:           Log::Debug("Type: Pop Group"); break;
        case GL_DEBUG_TYPE_OTHER:               Log::Debug("Type: Other"); break;
        }

        switch (severity)
        {
        case GL_DEBUG_SEVERITY_HIGH:         Log::Debug("Severity: high"); break;
        case GL_DEBUG_SEVERITY_MEDIUM:       Log::Debug("Severity: medium"); break;
        case GL_DEBUG_SEVERITY_LOW:          Log::Debug("Severity: low"); break;
        case GL_DEBUG_SEVERITY_NOTIFICATION: Log::Debug("Severity: notification"); break;
        }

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

        int flags;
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

        int numOfExtensions;
        glGetIntegerv(GL_NUM_EXTENSIONS, &numOfExtensions);
        Log::Debug("GL Supported extensions ({}):", numOfExtensions);
        for (int i = 0; i < numOfExtensions; i++)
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

        glDeleteBuffers(1, &g_modelBuffer);
        glDeleteBuffers(1, &g_indirectBuffer);
        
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
        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    }
}