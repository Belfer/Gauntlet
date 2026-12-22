#include "gauntlet/engine/modules/imgui.hpp"

#include "gauntlet/engine/core/macros.hpp"
#include "gauntlet/engine/core/file.hpp"
#include "gauntlet/engine/core/profiler.hpp"
#include "gauntlet/engine/modules/graphics.hpp"

#define IMGUI_DEFINE_MATH_OPERATORS
#include <imgui.h>


#include <SDL.h>
#include <backends/imgui_impl_sdl2.h>
#include <backends/imgui_impl_opengl3.h>

static float s_dpiScale = 1.0f;

float ImGuiImpl::GetDpiScale()
{
    return s_dpiScale;
}

void ImGuiImpl::ApplyDpiScale()
{
    ImGuiStyle& style = ImGui::GetStyle();
    style.ScaleAllSizes(s_dpiScale);
    style.FontScaleDpi = s_dpiScale; // fonts are rasterized at the scaled size, so they stay sharp
}

bool ImGuiImpl::Initialize(void* device)
{
    SDL_Window* sdlWindow = (SDL_Window*)device;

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

    if (!ImGui_ImplSDL2_InitForOpenGL(sdlWindow, SDL_GL_GetCurrentContext()))
    {
        GAUNTLET_LOGE("Failed to initialize ImGui SDL2 backend!");
        return false;
    }

    s_dpiScale = ImGui_ImplSDL2_GetContentScaleForWindow(sdlWindow);
    GAUNTLET_LOGI("UI scale for the monitor's DPI: {}", s_dpiScale);
    ApplyDpiScale();

    // GLSL ES 3.00 runs on every context the window can make (ES 3.0 and newer).
    if (!ImGui_ImplOpenGL3_Init("#version 300 es\n"))
    {
        GAUNTLET_LOGE("Failed to initialize ImGui OpenGL backend!");
        return false;
    }

#ifdef GAUNTLET_EDITOR_BUILD
    // The panel layout is per user (editor/user, git-ignored). Without one the editor
    // builds its default layout (View > Reset layout builds it again).
    static String s_iniPath;
    s_iniPath = File::GetPath("[save]/imgui.ini");
    io.IniFilename = s_iniPath.c_str();

#else
    io.IniFilename = NULL;
#endif

    return true;
}

void ImGuiImpl::Shutdown()
{
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();
}

void ImGuiImpl::NewFrame()
{
	PROFILE_FUNCTION_IN(ProfileCategory::UI);
    ImGui_ImplSDL2_NewFrame();
    ImGui_ImplOpenGL3_NewFrame();
    ImGui::NewFrame();
}

void ImGuiImpl::EndFrame()
{
	PROFILE_FUNCTION_IN(ProfileCategory::UI);
    GraphicsHandle renderTarget = Graphics::GetCurrentBackBufferRT();
    GraphicsHandle depthStencil = Graphics::GetDepthBuffer();
    Graphics::SetRenderTarget(renderTarget, depthStencil);

    ImGui::Render();
    // Nothing to draw (the game, most frames): skip the backend, which reads back and restores
    // the whole GL state; on virtualised drivers every read waits for the GPU.
    ImDrawData* drawData = ImGui::GetDrawData();
    if (!drawData || drawData->TotalVtxCount == 0)
        return;
    ImGui_ImplOpenGL3_RenderDrawData(drawData);
    Graphics::InvalidateState(); // it changed GL state behind the backend's back
}
