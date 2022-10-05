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

    Buffer Graphics::LoadBuffer(const std::string& filename)
    {
        return INVALID_BUFFER;
    }

    Texture Graphics::LoadTexture(const std::string& filename)
    {
        return INVALID_TEXTURE;
    }

    void Graphics::SetPipeline(const Pipeline& pipeline)
    {
    }

    struct DrawElementsCommand
    {
        uint primCount = 0;
        uint instanceCount = 0;
        uint firstIndex = 0;
        uint baseVertex = 0;
        uint baseInstance = 0;
    };

    static Shader g_shaderProgram = INVALID_SHADER;

    static Buffer g_vertexBuffer = INVALID_BUFFER;
    static Buffer g_arrayBuffer = INVALID_BUFFER;
    static Buffer g_elementBuffer = INVALID_BUFFER;
    static Buffer g_indirectBuffer = INVALID_BUFFER;
    static Buffer g_MatrixBuffer = INVALID_BUFFER;

    static Texture g_arrayTexture = INVALID_TEXTURE;

    static std::vector<MeshData::Vertex> g_vertices;
    static std::vector<MeshData::Vertex> g_indices;

    static std::unordered_map<std::size_t, DrawElementsCommand> g_commandMap;

    static std::vector<glm::mat4> g_matrices;
    static std::vector<DrawElementsCommand> g_commands;

    static void GenerateGeometry(const std::vector<Resource<MeshData>>& meshes)
    {
        // Allocate memory
        std::size_t vertexCount = 0;
        std::size_t indexCount = 0;

        for (const auto& meshRes : meshes)
        {
            meshRes.Load();
            const auto& mesh = meshRes.GetData();

            vertexCount += mesh.vertices.size();
            indexCount += mesh.indices.size();
        }

        g_vertices.resize(vertexCount);
        g_indices.resize(indexCount);

        // Copy mesh data into buffers
        uint vertexIdx = 0;
        uint indexIdx = 0;
        for (const auto& meshRes : meshes)
        {
            const auto& mesh = meshRes.GetData();

            DrawElementsCommand cmd;
            cmd.primCount = mesh.indices.size();
            cmd.firstIndex = indexIdx;
            cmd.baseVertex = vertexIdx;
            g_commandMap.insert(std::make_pair(meshRes.GetHash(), cmd));

            memcpy(&g_vertices[vertexIdx], mesh.vertices.data(), mesh.vertices.size() * sizeof(MeshData::Vertex));
            memcpy(&g_indices[indexIdx], mesh.indices.data(), mesh.indices.size() * sizeof(ushort));

            vertexIdx += mesh.vertices.size();
            indexIdx += mesh.indices.size();
        }
        
        glGenVertexArrays(1, &g_vertexBuffer);
        glBindVertexArray(g_vertexBuffer);

        // Create a vertex buffer object
        glGenBuffers(1, &g_arrayBuffer);
        glBindBuffer(GL_ARRAY_BUFFER, g_arrayBuffer);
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
        glGenBuffers(1, &g_elementBuffer);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g_elementBuffer);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, g_indices.size() * sizeof(ushort), g_indices.data(), GL_STATIC_DRAW);

        glBindVertexArray(0);
    }

#define TEXTURE_SIZE 128

    static void GenerateArrayTexture()
    {
        // Generate an array texture
        glGenTextures(1, &g_arrayTexture);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D_ARRAY, g_arrayTexture);

        // Create storage for the texture
        glTexStorage3D(GL_TEXTURE_2D_ARRAY, 1, GL_RGB8, TEXTURE_SIZE, TEXTURE_SIZE, MAX_SAMPLERS);

        char* pData = new char[3 * TEXTURE_SIZE * TEXTURE_SIZE];
        for (uint i = 0; i < MAX_SAMPLERS; ++i)
        {
            glm::uvec3 color = glm::linearRand(glm::uvec3(0), glm::uvec3(255));
            for (uint j = 0; j < TEXTURE_SIZE * TEXTURE_SIZE; ++j)
                for (uint k = 0; k < 3; ++k)
                    pData[j * 3 + k] = (((j % 16) + (j % 16) / 4) % 2) == 0 ? color[k] : 0;

            glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, i, TEXTURE_SIZE, TEXTURE_SIZE, 1, GL_RGB, GL_UNSIGNED_BYTE, pData);
        }
        delete[] pData;
        
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

        //glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    }

    static GLuint CompileShaders(const GLchar** vertexShaderSource, const GLchar** fragmentShaderSource)
    {
        // Compile vertex shader
        GLuint vertexShader(glCreateShader(GL_VERTEX_SHADER));
        glShaderSource(vertexShader, 1, vertexShaderSource, NULL);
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
        glShaderSource(fragmentShader, 1, fragmentShaderSource, NULL);
        glCompileShader(fragmentShader);

        glGetShaderiv(fragmentShader, GL_COMPILE_STATUS, &success);
        if (!success)
        {
            glGetShaderInfoLog(fragmentShader, 1024, NULL, infoLog);
            Log::Error("SHADER_COMPILATION_ERROR of type: {}", infoLog);
        }

        // Link vertex and fragment shader together
        GLuint program(glCreateProgram());
        glAttachShader(program, vertexShader);
        glAttachShader(program, fragmentShader);
        glLinkProgram(program);

        // Delete shaders objects
        glDeleteShader(vertexShader);
        glDeleteShader(fragmentShader);

        return program;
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

    static std::vector<Resource<MeshData>> g_meshes;

    static bool Init_Buffers()
    {
        // Create and bind the shader program
        g_shaderProgram = Graphics::LoadShader(Resource<ShaderData>("/Shaders/Debug.shader"));
        glUseProgram(g_shaderProgram);

        g_meshes.emplace_back(Resource<MeshData>("/Models/VertexFrog - Free Stylised Fantasy Weapons/Meshes/Shield00_mesh.obj"));
        g_meshes.emplace_back(Resource<MeshData>("/Models/VertexFrog - Free Stylised Fantasy Weapons/Meshes/Sword00_mesh.obj"));
        
        GenerateGeometry(g_meshes);
        GenerateArrayTexture();

        return true;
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

        // Initialize graphics memory buffers
        if (!Init_Buffers())
        {
            Log::Error("Failed to initialize graphics memory buffers!");
            return false;
        }

        return true;
    }

    void Graphics::Shutdown()
    {
        //glDeleteProgram(g_shaderProgram);
        glDeleteVertexArrays(1, &g_vertexBuffer);
        glDeleteBuffers(1, &g_arrayBuffer);
        glDeleteBuffers(1, &g_elementBuffer);
        glDeleteBuffers(1, &g_MatrixBuffer);
        glDeleteBuffers(1, &g_indirectBuffer);
        glDeleteTextures(1, &g_arrayTexture);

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

    struct Model
    {
        std::size_t mesh = 0;
        glm::mat4 matrix = glm::mat4(1.0f);
    };

    static float g_fps = 0.0f;
    static float g_timer = 0.0f;
    static int g_frames = 0;

    static int g_drawCount = 1000;
    static std::vector<Model> g_models;

    static glm::vec3 g_cameraPos = glm::vec3(0);
    static glm::vec3 g_cameraRot = glm::vec3(0);

    static glm::mat4 g_cameraView = glm::mat4(1);
    static glm::mat4 g_cameraProj = glm::mat4(1);

    static glm::mat4 GetMatrix()
    {
        glm::mat4 model = glm::mat4(1.0f);
        model = glm::translate(model, glm::ballRand(2.0f) + glm::vec3(glm::circularRand(5.0f), 0.0f));
        model = glm::rotate(model, glm::linearRand(0.0f, glm::radians(360.0f)), glm::sphericalRand(1.0f));
        model = glm::scale(model, glm::vec3(0.5f));
        return model;
    }

    void Graphics::Update(float dt)
    {
        g_frames++;
        g_timer += dt;
        if (g_timer >= 1.0f)
        {
            g_fps = g_frames / g_timer;
            g_frames = 0;
            g_timer -= 1.0f;
        }

        ImGui::Begin("Debug");
        ImGui::Text(fmt::format("Average FPS: {:.2f}", g_fps).c_str());
        ImGui::SliderInt("Draw count1", &g_drawCount, 0, 20000);
        ImGui::InputInt("Draw count2", &g_drawCount);
        ImGui::End();

        if (g_drawCount != g_models.size())
        {
            g_models.resize(g_drawCount);
            for (auto& model : g_models)
            {
                model.matrix = GetMatrix();
                //model.mesh = g_meshes[glm::linearRand(0, (int)g_meshes.size() - 1)].GetHash();
                model.mesh = g_meshes[0].GetHash();
            }
        }

        const auto& io = ImGui::GetIO();

        glm::vec3 turn = glm::vec3(0);
        turn.x += io.MouseDelta.y;
        turn.y -= io.MouseDelta.x;
        if (io.MouseDown[1]) g_cameraRot += turn * 0.01f;
        g_cameraRot.x = glm::clamp(g_cameraRot.x, glm::radians(-89.0f), glm::radians(89.0f));
        glm::quat rot = glm::quat(g_cameraRot);

        glm::vec3 move = glm::vec3(0);
        if (io.KeysDown[GLFW_KEY_W])
            move.z += 1;
        if (io.KeysDown[GLFW_KEY_S])
            move.z -= 1;
        if (io.KeysDown[GLFW_KEY_Q])
            move.y += 1;
        if (io.KeysDown[GLFW_KEY_E])
            move.y -= 1;
        if (io.KeysDown[GLFW_KEY_A])
            move.x += 1;
        if (io.KeysDown[GLFW_KEY_D])
            move.x -= 1;
        g_cameraPos += rot * move * dt;

        g_cameraView = glm::lookAt(g_cameraPos, g_cameraPos + rot * glm::vec3(0, 0, 1), glm::vec3(0, 1, 0));
        g_cameraProj = glm::perspective(70.0f, io.DisplaySize.x / io.DisplaySize.y, 0.1f, 1000.0f);

        //Log::Info("Pos: {}", glm::to_string(g_cameraPos));
        //Log::Info("Rot: {}", glm::to_string(g_cameraRot));
    }

    static void GenerateDrawCommands(const std::vector<Model>& models);

    void Graphics::Render()
    {
        int width, height;
        Window::GetSize(&width, &height);

        glViewport(0, 0, width, height);
        glClearColor(0.2f, 0.3f, 0.3f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);

        glDisable(GL_CULL_FACE);
        glEnable(GL_DEPTH);
        glEnable(GL_DEPTH_TEST);

        glUseProgram(g_shaderProgram);

        glUniformMatrix4fv(0, 1, GL_FALSE, glm::value_ptr(g_cameraView));
        glUniformMatrix4fv(1, 1, GL_FALSE, glm::value_ptr(g_cameraProj));

        // Set the sampler for the texture.
        // Hacky but we know that the array sampler is at bindingpoint 0.
        glUniform1i(0, 0);

        glBindVertexArray(g_vertexBuffer);
        GenerateDrawCommands(g_models);

#if defined GL_BACKEND
        glMultiDrawElementsIndirect(GL_TRIANGLES, GL_UNSIGNED_SHORT, (void*)0, g_models.size(), 0);

#elif defined GLES_BACKEND
        for (uint i = 0; i < g_models.size(); i++)
            glDrawElementsIndirect(GL_TRIANGLES, GL_UNSIGNED_SHORT, (void*)(i * sizeof(DrawElementsCommand)));

#endif
        glBindVertexArray(0);

        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    }

    static void GenerateDrawCommands(const std::vector<Model>& models)
    {
        // Update model matrices
        g_matrices.resize(models.size());

        // Update 10 matrices (aka 10 moving objects) every frame
        for (uint i = 0; i < models.size(); ++i)
            g_matrices[i] = models[i].matrix;

        // Setup per instance matrices using Vertex attributes and the vertex attrib divisor
        if (g_MatrixBuffer == INVALID_BUFFER)
            glGenBuffers(1, &g_MatrixBuffer);

        glBindBuffer(GL_ARRAY_BUFFER, g_MatrixBuffer);
        glBufferData(GL_ARRAY_BUFFER, g_matrices.size() * sizeof(glm::mat4), g_matrices.data(), GL_STATIC_DRAW);

        for (uint i = 0; i < 4; i++)
        {
            glEnableVertexAttribArray(4 + i);
            glVertexAttribPointer(4 + i, 4, GL_FLOAT, GL_FALSE, sizeof(glm::mat4), (GLvoid*)(i * sizeof(glm::vec4)));
            glVertexAttribDivisor(4 + i, 1);
        }

        // Generate draw commands
        g_commands.resize(models.size());
        for (uint i = 0; i < models.size(); ++i)
        {
            auto it = g_commandMap.find(models[i].mesh);
            if (it == g_commandMap.end())
            {
                Log::Error("Failed to set command buffer at {}. No valid mesh was set!", i);
                g_commands[i] = DrawElementsCommand();
                continue;
            }

            const auto& cmd = it->second;
            g_commands[i] = cmd;
            g_commands[i].instanceCount = 1;
            g_commands[i].baseInstance = i;
        }

        if (g_indirectBuffer == INVALID_BUFFER)
            glGenBuffers(1, &g_indirectBuffer);

        glBindBuffer(GL_DRAW_INDIRECT_BUFFER, g_indirectBuffer);
        glBufferData(GL_DRAW_INDIRECT_BUFFER, g_commands.size() * sizeof(DrawElementsCommand), g_commands.data(), GL_DYNAMIC_DRAW);

        glBindBuffer(GL_ARRAY_BUFFER, g_indirectBuffer);
        glEnableVertexAttribArray(12);
        glVertexAttribIPointer(12, 1, GL_UNSIGNED_INT, sizeof(DrawElementsCommand), (void*)(4 * sizeof(uint)));
        glVertexAttribDivisor(12, 1);
    }

}