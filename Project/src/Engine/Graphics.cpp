#include "Engine/Graphics.hpp"

#include "Engine/Log.hpp"
#include "Engine/Window.hpp"

#include <glad/glad.h>

#include <backends/imgui_impl_glfw.h>
#include <backends/imgui_impl_opengl3.h>

#include <fstream>
#include <sstream>
#include <vector>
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

#define DRAW_COUNT 10000
#define INSTANCE_COUNT 1
#define MAX_SAMPLERS 100

namespace Gaun
{
    struct ShaderData
    {
        GLuint program = 0;
    };

    struct BufferData
    {
        GLuint id = 0;
    };

    struct TextureData
    {
        GLuint id = 0;
    };

    static std::hash<std::string> g_hashFh;
    static std::unordered_map<Shader, ShaderData> g_shaders;
    static std::unordered_map<Buffer, BufferData> g_buffers;
    static std::unordered_map<Texture, TextureData> g_textures;

    static ShaderData CreateShader(const std::string& vertSrc, const std::string& fragSrc);

    Shader Graphics::LoadShader(const std::string& filename)
    {
        const std::string filepath = ASSETS_PATH + filename;
        Shader shader = g_hashFh(filename);

        std::ifstream is(filepath);
        std::stringstream ss;
        ss << is.rdbuf();

        const std::string vertSrc = fmt::format("{}{}{}{}", GLSL_VERSION, GLSL_HEADER, GLSL_VERT_SHADER, ss.str());
        const std::string fragSrc = fmt::format("{}{}{}{}", GLSL_VERSION, GLSL_HEADER, GLSL_FRAG_SHADER, ss.str());

        ShaderData shaderData = CreateShader(vertSrc, fragSrc);
        g_shaders.insert(std::make_pair(shader, shaderData));
        
        return shader;
    }

    Buffer Graphics::LoadBuffer(const std::string& filename)
    {
        const std::string filepath = ASSETS_PATH + filename;
        Shader shader = g_hashFh(filename);

        return INVALID_BUFFER;
    }

    Texture Graphics::LoadTexture(const std::string& filename)
    {
        const std::string filepath = ASSETS_PATH + filename;
        Shader shader = g_hashFh(filename);

        return INVALID_TEXTURE;
    }

    void Graphics::SetPipeline(const Pipeline& pipeline)
    {
    }

    static ShaderData CreateShader(const std::string& vertSrc, const std::string& fragSrc)
    {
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

        ShaderData shaderData;
        shaderData.program = program;

        return shaderData;
    }

    struct DrawElementsCommand
    {
        uint primCount;
        uint instanceCount;
        uint firstIndex;
        uint baseVertex;
        uint baseInstance;
    };

    struct Vertex
    {
        glm::vec3 position;
        glm::vec3 normal;
        glm::vec2 texcoord;
    };

    static const std::vector<Vertex> g_Quad =
    {
        { { 0.5f,  0.5f, 0.0f}, {0.0f, 0.0f, 1.0f},	{1.0f, 1.0f} },
        { { 0.5f, -0.5f, 0.0f}, {0.0f, 0.0f, 1.0f},	{1.0f, 0.0f} },
        { {-0.5f, -0.5f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f} },
        { {-0.5f,  0.5f, 0.0f}, {0.0f, 0.0f, 1.0f},	{0.0f, 1.0f} }
    };

    static const std::vector<Vertex> g_Triangle =
    {
        { {-0.5f, -0.5f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f} },
        { { 0.5f, -0.5f, 0.0f}, {0.0f, 0.0f, 1.0f}, {1.0f, 0.0f} },
        { { 0.0f,  0.5f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.5f, 1.0f} }
    };

    static const std::vector<ushort> g_QuadIndex =
    {
        0, 1, 3,
        1, 3, 2
    };

    static const std::vector<ushort> g_TriangleIndex =
    {
        0, 1, 2
    };

    static Shader g_shaderProgram = INVALID_SHADER;

    static Buffer g_vertexBuffer = INVALID_BUFFER;
    static Buffer g_arrayBuffer = INVALID_BUFFER;
    static Buffer g_elementBuffer = INVALID_BUFFER;
    static Buffer g_indirectBuffer = INVALID_BUFFER;
    static Buffer g_MatrixBuffer = INVALID_BUFFER;
    
    static Texture g_arrayTexture = INVALID_TEXTURE;

    static std::vector<Vertex> g_vertices;
    static std::vector<glm::mat4> g_matrices;
    static std::vector<DrawElementsCommand> g_commands;

    static void GenerateGeometry()
    {
        g_vertices.resize(g_Quad.size() + g_Triangle.size());
        uint vertexIdx = 0;

        memcpy(&g_vertices[vertexIdx], &g_Quad[0], g_Quad.size() * sizeof(Vertex));
        vertexIdx += g_Quad.size();

        memcpy(&g_vertices[vertexIdx], &g_Triangle[0], g_Triangle.size() * sizeof(Vertex));
        vertexIdx += g_Triangle.size();

        glGenVertexArrays(1, &g_vertexBuffer);
        glBindVertexArray(g_vertexBuffer);

        // Create a vertex buffer object
        glGenBuffers(1, &g_arrayBuffer);
        glBindBuffer(GL_ARRAY_BUFFER, g_arrayBuffer);
        glBufferData(GL_ARRAY_BUFFER, g_vertices.size() * sizeof(Vertex), g_vertices.data(), GL_STATIC_DRAW);

        // Specify vertex attributes for the shader
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (GLvoid*)(0));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (GLvoid*)(3 * sizeof(float)));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (GLvoid*)(6 * sizeof(float)));

        // Create an element buffer and populate it
        GLsizeiptr quadBytes = sizeof(ushort) * g_QuadIndex.size();
        GLsizeiptr triangleBytes = sizeof(ushort) * g_TriangleIndex.size();
        glGenBuffers(1, &g_elementBuffer);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g_elementBuffer);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, triangleBytes + quadBytes, NULL, GL_STATIC_DRAW);

        glBufferSubData(GL_ELEMENT_ARRAY_BUFFER, 0, quadBytes, g_QuadIndex.data());
        glBufferSubData(GL_ELEMENT_ARRAY_BUFFER, quadBytes, triangleBytes, g_TriangleIndex.data());

        // matrix
        g_matrices.resize(DRAW_COUNT * INSTANCE_COUNT);
        for (uint i = 0; i < DRAW_COUNT * INSTANCE_COUNT; ++i)
        {
            g_matrices[i] = glm::scale(glm::translate(glm::mat4(1.0f), glm::linearRand(glm::vec3(-1.0f, -1.0f, 0.0f), glm::vec3(1.0f, 1.0f, 0.0f))), glm::vec3(0.05f));
        }

        // Setup per instance matrices using Vertex attributes and the vertex attrib divisor
        if (g_MatrixBuffer == INVALID_BUFFER)
            glGenBuffers(1, &g_MatrixBuffer);

        glBindBuffer(GL_ARRAY_BUFFER, g_MatrixBuffer);
        glBufferData(GL_ARRAY_BUFFER, g_matrices.size() * sizeof(glm::mat4), g_matrices.data(), GL_STATIC_DRAW);

        // A matrix is 4 vec4s
        for (uint i = 0; i < 4; i++)
        {
            glEnableVertexAttribArray(4 + i);
            glVertexAttribPointer(4 + i, 4, GL_FLOAT, GL_FALSE, sizeof(glm::mat4), (GLvoid*)(i * sizeof(glm::vec4)));
            // Only apply one per instance
            glVertexAttribDivisor(4 + i, 1);
        }

        glBindVertexArray(0);
    }

    static void GenerateArrayTexture()
    {
        // Generate an array texture
        glGenTextures(1, &g_arrayTexture);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D_ARRAY, g_arrayTexture);

        // Create storage for the texture
        glTexStorage3D(GL_TEXTURE_2D_ARRAY, 1, GL_RGB8, 4, 4, MAX_SAMPLERS);

        for (uint i = 0; i < MAX_SAMPLERS; ++i)
        {
            GLubyte data[3 * 16];
            glm::uvec3 color = glm::linearRand(glm::uvec3(0), glm::uvec3(255));
            for (uint j = 0; j != 16; ++j)
                for (uint k = 0; k < 3; ++k)
                    data[j * 3 + k] = ((j + j / 4) % 2) == 0 ? color[k] : 0;

            glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, i, 4, 4, 1, GL_RGB, GL_UNSIGNED_BYTE, data);
        }

        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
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

    static void BindShader(Shader shader)
    {
        auto it = g_shaders.find(shader);
        assert(it != g_shaders.end() && "Shader doesn't exist!");
        const ShaderData& shaderData = it->second;

        glUseProgram(shaderData.program);
    }

    static bool Init_Buffers()
    {
        // Create and bind the shader program
        g_shaderProgram = Graphics::LoadShader("/Shaders/Debug.shader");
        BindShader(g_shaderProgram);

        GenerateGeometry();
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

    static void GenerateDrawCommands()
    {
        // Generate draw commands
        g_commands.resize(DRAW_COUNT / INSTANCE_COUNT);
        for (uint i = 0; i < DRAW_COUNT / INSTANCE_COUNT; ++i)
        {
            // Quad
            if (i % 2 == 1)
            {
                g_commands[i].primCount = 6;
                g_commands[i].instanceCount = INSTANCE_COUNT;
                g_commands[i].firstIndex = 0;
                g_commands[i].baseVertex = 0;
                g_commands[i].baseInstance = i;
            }
            // Triangle
            else
            {
                g_commands[i].primCount = 3;
                g_commands[i].instanceCount = INSTANCE_COUNT;
                g_commands[i].firstIndex = 6;
                g_commands[i].baseVertex = 4;
                g_commands[i].baseInstance = i;
            }
        }

        if (g_indirectBuffer == INVALID_BUFFER)
            glGenBuffers(1, &g_indirectBuffer);

        // feed the draw command data to the gpu
        glBindBuffer(GL_DRAW_INDIRECT_BUFFER, g_indirectBuffer);
        glBufferData(GL_DRAW_INDIRECT_BUFFER, g_commands.size() * sizeof(DrawElementsCommand), g_commands.data(), GL_DYNAMIC_DRAW);

        // feed the instance id to the shader.
        glBindBuffer(GL_ARRAY_BUFFER, g_indirectBuffer);
        glEnableVertexAttribArray(3);
        glVertexAttribIPointer(3, 1, GL_UNSIGNED_INT, sizeof(DrawElementsCommand), (void*)(4 * sizeof(uint)));
        // only once per instance
        glVertexAttribDivisor(3, 1);
    }

	void Graphics::Render()
	{
        int width, height;
        Window::GetSize(&width, &height);

        glViewport(0, 0, width, height);
        glClearColor(0.2f, 0.3f, 0.3f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        BindShader(g_shaderProgram);
        glBindVertexArray(g_vertexBuffer);

        // Set the sampler for the texture.
        // Hacky but we know that the arraysampler is at bindingpoint 0.
        glUniform1i(0, 0);

        GenerateDrawCommands();

#if defined GL_BACKEND
        glMultiDrawElementsIndirect(GL_TRIANGLES, GL_UNSIGNED_SHORT, (void*)0, DRAW_COUNT / INSTANCE_COUNT, 0);
        
#elif defined GLES_BACKEND
        for (uint i = 0; i < DRAW_COUNT; i++)
            glDrawElementsIndirect(GL_TRIANGLES, GL_UNSIGNED_SHORT, (void*)(i * sizeof(DrawElementsCommand)));

#endif
        glBindVertexArray(0);

        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
	}
}