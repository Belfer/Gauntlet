#include "Engine/Modules/ImGui.hpp"

#include "Engine/Core/File.hpp"
#include "Engine/Core/Profiler.hpp"

#include "Engine/Modules/Window.hpp"
#include "Engine/Modules/Graphics.hpp"

//#define IMGUI_UNLIMITED_FRAME_RATE
#ifdef WINDOW_GLFW_BACKEND
#include <backends/imgui_impl_glfw.h>
#include <backends/imgui_impl_vulkan.h>
#endif

static void InitializeWindow()
{
    //    ImGuiIO& io = ImGui::GetIO();
    //    IM_ASSERT(io.BackendPlatformUserData == nullptr && "Already initialized a platform backend!");
    //
    //    // Setup backend capabilities flags
    //    ImGui_ImplGlfw_Data* bd = IM_NEW(ImGui_ImplGlfw_Data)();
    //    io.BackendPlatformUserData = (void*)bd;
    //    io.BackendPlatformName = "imgui_impl_glfw";
    //    io.BackendFlags |= ImGuiBackendFlags_HasMouseCursors;         // We can honor GetMouseCursor() values (optional)
    //    io.BackendFlags |= ImGuiBackendFlags_HasSetMousePos;          // We can honor io.WantSetMousePos requests (optional, rarely used)
    //    io.BackendFlags |= ImGuiBackendFlags_PlatformHasViewports;    // We can create multi-viewports on the Platform side (optional)
    //#if GLFW_HAS_MOUSE_PASSTHROUGH || (GLFW_HAS_WINDOW_HOVERED && defined(_WIN32))
    //    io.BackendFlags |= ImGuiBackendFlags_HasMouseHoveredViewport; // We can call io.AddMouseViewportEvent() with correct data (optional)
    //#endif
    //
    //    bd->Window = window;
    //    bd->Time = 0.0;
    //    bd->WantUpdateMonitors = true;
    //
    //    io.SetClipboardTextFn = ImGui_ImplGlfw_SetClipboardText;
    //    io.GetClipboardTextFn = ImGui_ImplGlfw_GetClipboardText;
    //    io.ClipboardUserData = bd->Window;
    //
    //    // Create mouse cursors
    //    // (By design, on X11 cursors are user configurable and some cursors may be missing. When a cursor doesn't exist,
    //    // GLFW will emit an error which will often be printed by the app, so we temporarily disable error reporting.
    //    // Missing cursors will return nullptr and our _UpdateMouseCursor() function will use the Arrow cursor instead.)
    //    GLFWerrorfun prev_error_callback = glfwSetErrorCallback(nullptr);
    //    bd->MouseCursors[ImGuiMouseCursor_Arrow] = glfwCreateStandardCursor(GLFW_ARROW_CURSOR);
    //    bd->MouseCursors[ImGuiMouseCursor_TextInput] = glfwCreateStandardCursor(GLFW_IBEAM_CURSOR);
    //    bd->MouseCursors[ImGuiMouseCursor_ResizeNS] = glfwCreateStandardCursor(GLFW_VRESIZE_CURSOR);
    //    bd->MouseCursors[ImGuiMouseCursor_ResizeEW] = glfwCreateStandardCursor(GLFW_HRESIZE_CURSOR);
    //    bd->MouseCursors[ImGuiMouseCursor_Hand] = glfwCreateStandardCursor(GLFW_HAND_CURSOR);
    //#if GLFW_HAS_NEW_CURSORS
    //    bd->MouseCursors[ImGuiMouseCursor_ResizeAll] = glfwCreateStandardCursor(GLFW_RESIZE_ALL_CURSOR);
    //    bd->MouseCursors[ImGuiMouseCursor_ResizeNESW] = glfwCreateStandardCursor(GLFW_RESIZE_NESW_CURSOR);
    //    bd->MouseCursors[ImGuiMouseCursor_ResizeNWSE] = glfwCreateStandardCursor(GLFW_RESIZE_NWSE_CURSOR);
    //    bd->MouseCursors[ImGuiMouseCursor_NotAllowed] = glfwCreateStandardCursor(GLFW_NOT_ALLOWED_CURSOR);
    //#else
    //    bd->MouseCursors[ImGuiMouseCursor_ResizeAll] = glfwCreateStandardCursor(GLFW_ARROW_CURSOR);
    //    bd->MouseCursors[ImGuiMouseCursor_ResizeNESW] = glfwCreateStandardCursor(GLFW_ARROW_CURSOR);
    //    bd->MouseCursors[ImGuiMouseCursor_ResizeNWSE] = glfwCreateStandardCursor(GLFW_ARROW_CURSOR);
    //    bd->MouseCursors[ImGuiMouseCursor_NotAllowed] = glfwCreateStandardCursor(GLFW_ARROW_CURSOR);
    //#endif
    //    glfwSetErrorCallback(prev_error_callback);
    //
    //    // Chain GLFW callbacks: our callbacks will call the user's previously installed callbacks, if any.
    //    if (install_callbacks)
    //        ImGui_ImplGlfw_InstallCallbacks(window);
    //
    //    // Update monitors the first time (note: monitor callback are broken in GLFW 3.2 and earlier, see github.com/glfw/glfw/issues/784)
    //    ImGui_ImplGlfw_UpdateMonitors();
    //    glfwSetMonitorCallback(ImGui_ImplGlfw_MonitorCallback);
    //
    //    // Our mouse update function expect PlatformHandle to be filled for the main viewport
    //    ImGuiViewport* main_viewport = ImGui::GetMainViewport();
    //    main_viewport->PlatformHandle = (void*)bd->Window;
    //#ifdef _WIN32
    //    main_viewport->PlatformHandleRaw = glfwGetWin32Window(bd->Window);
    //#elif defined(__APPLE__)
    //    main_viewport->PlatformHandleRaw = (void*)glfwGetCocoaWindow(bd->Window);
    //#endif
    //    if (io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable)
    //        ImGui_ImplGlfw_InitPlatformInterface();
    //
    //    bd->ClientApi = client_api;
    //    return true;
}

bool ImGuiImpl::Initialize()
{
    //#ifdef WINDOW_GLFW_BACKEND
    //    //GLFWwindow* glfwWindow = (GLFWwindow*)device;
    //
    //    // Setup Dear ImGui context
    //    IMGUI_CHECKVERSION();
    //    ImGui::CreateContext();
    //    ImGuiIO& io = ImGui::GetIO(); (void)io;
    //    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;       // Enable Keyboard Controls
    //    io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;        // Enable Gamepad Controls
    //    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;           // Enable Docking
    //    //io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;         // Enable Multi-Viewport / Platform Windows
    //    //io.ConfigViewportsNoAutoMerge = true;
    //    //io.ConfigViewportsNoTaskBarIcon = true;
    //
    //    // Setup Dear ImGui style
    //    ImGui::StyleColorsDark();
    //    //ImGui::StyleColorsLight();
    //
    //    // When viewports are enabled we tweak WindowRounding/WindowBg so platform windows can look identical to regular ones.
    //    ImGuiStyle& style = ImGui::GetStyle();
    //    if (io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable)
    //    {
    //        style.WindowRounding = 0.0f;
    //        style.Colors[ImGuiCol_WindowBg].w = 1.0f;
    //    }
    //
    //    if (!ImGui_ImplGlfw_InitForVulkan(glfwWindow, true))
    //    {
    //        Log::Error("Failed to initialize ImGui GLFW backend!");
    //        return false;
    //    }
    //
    //    ImGui_ImplVulkan_InitInfo init_info = {};
    //    init_info.Instance = g_ctx.instance;
    //    init_info.PhysicalDevice = g_ctx.physicalDevice;
    //    init_info.Device = g_ctx.device;
    //    init_info.QueueFamily = g_ctx.queueFamily;
    //    init_info.Queue = g_ctx.queue;
    //    init_info.PipelineCache = g_ctx.pipelineCache;
    //    init_info.DescriptorPool = g_ctx.descriptorPool;
    //    init_info.Subpass = 0;
    //    init_info.MinImageCount = g_MinImageCount;
    //    init_info.ImageCount = g_ctx.imageCount;
    //    init_info.MSAASamples = VK_SAMPLE_COUNT_1_BIT;
    //    init_info.Allocator = g_ctx.allocator;
    //    init_info.CheckVkResultFn = check_vk_result;
    //
    //    if (!ImGui_ImplVulkan_Init(&init_info, g_ctx.renderPass))
    //    {
    //        Log::Error("Failed to initialize ImGui Vulkan backend!");
    //        return false;
    //    }
    //#endif
    //
    //    //ImGui::CreateContext();
    //    //ImPlot::CreateContext();
    //    //ImGui_Impl_Init();
    //    //ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    //    //
    //    //float ys;
    //    //float xs;
    //    //glfwGetWindowContentScale(device::get_window(), &xs, &ys);
    //    //ui_scale = (xs + ys) / 2.0f;
    //    //
    //    //ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    //    //
    //    //ImGuiIO& io = ImGui::GetIO();
    //    //
    //    //const float UIScale = ui_scale;
    //    //const float fontSize = 14.0f;
    //    //const float iconSize = 12.0f;
    //
    //    //ImFontConfig config;
    //    //config.OversampleH = 8;
    //    //config.OversampleV = 8;
    //    //io.Fonts->AddFontFromFileTTF(fileio::get_path("[games]/shared/fonts/DroidSans.ttf").c_str(), fontSize * UIScale, &config);
    //    //static const ImWchar icons_ranges[] = { 0xf000, 0xf3ff, 0 }; // will not be copied by AddFont* so keep in scope.
    //    //config.MergeMode = true;
    //    //config.OversampleH = 8;
    //    //config.OversampleV = 8;
    //
    //    //String fontpath = fileio::get_path("[games]/shared/fonts/FontAwesome5FreeSolid900.otf");
    //    //io.Fonts->AddFontFromFileTTF(fontpath.c_str(), iconSize * UIScale, &config, icons_ranges);
    //
    //    // Load Fonts
    //    // - If no fonts are loaded, dear imgui will use the default font. You can also load multiple fonts and use ImGui::PushFont()/PopFont() to select them.
    //    // - AddFontFromFileTTF() will return the ImFont* so you can store it if you need to select the font among multiple.
    //    // - If the file cannot be loaded, the function will return NULL. Please handle those errors in your application (e.g. use an assertion, or display an error and quit).
    //    // - The fonts will be rasterized at a given size (w/ oversampling) and stored into a texture when calling ImFontAtlas::Build()/GetTexDataAsXXXX(), which ImGui_ImplXXXX_NewFrame below will call.
    //    // - Use '#define IMGUI_ENABLE_FREETYPE' in your imconfig file to use Freetype for higher quality font rendering.
    //    // - Read 'docs/FONTS.md' for more instructions and details.
    //    // - Remember that in C/C++ if you want to include a backslash \ in a string literal you need to write a double backslash \\ !
    //    //io.Fonts->AddFontDefault();
    //    //io.Fonts->AddFontFromFileTTF("c:\\Windows\\Fonts\\segoeui.ttf", 18.0f);
    //    //io.Fonts->AddFontFromFileTTF("../../misc/fonts/DroidSans.ttf", 16.0f);
    //    //io.Fonts->AddFontFromFileTTF("../../misc/fonts/Roboto-Medium.ttf", 16.0f);
    //    //io.Fonts->AddFontFromFileTTF("../../misc/fonts/Cousine-Regular.ttf", 15.0f);
    //    //ImFont* font = io.Fonts->AddFontFromFileTTF("c:\\Windows\\Fonts\\ArialUni.ttf", 18.0f, NULL, io.Fonts->GetGlyphRangesJapanese());
    //    //IM_ASSERT(font != NULL);
    //
    //    // Upload Fonts
    //    {
    //        // Use any command queue
    //        VkCommandPool command_pool = g_ctx.frames[g_ctx.frameIndex].commandPool;
    //        VkCommandBuffer command_buffer = g_ctx.frames[g_ctx.frameIndex].commandBuffer;
    //
    //        VkResult err = vkResetCommandPool(g_ctx.device, command_pool, 0);
    //        check_vk_result(err);
    //        VkCommandBufferBeginInfo begin_info = {};
    //        begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    //        begin_info.flags |= VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    //        err = vkBeginCommandBuffer(command_buffer, &begin_info);
    //        check_vk_result(err);
    //
    //        ImGui_ImplVulkan_CreateFontsTexture(command_buffer);
    //
    //        VkSubmitInfo end_info = {};
    //        end_info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    //        end_info.commandBufferCount = 1;
    //        end_info.pCommandBuffers = &command_buffer;
    //        err = vkEndCommandBuffer(command_buffer);
    //        check_vk_result(err);
    //        err = vkQueueSubmit(g_ctx.queue, 1, &end_info, VK_NULL_HANDLE);
    //        check_vk_result(err);
    //
    //        err = vkDeviceWaitIdle(g_ctx.device);
    //        check_vk_result(err);
    //        ImGui_ImplVulkan_DestroyFontUploadObjects();
    //    }
    //
    //    const String iniPath = File::GetPath("[save]/imgui.ini");
    //    const char* constStr = iniPath.c_str();
    //    const SizeType pathSize = iniPath.size() + 1;
    //    char* str = new char[pathSize];
    //    strcpy_s(str, pathSize, constStr);
    //    io.IniFilename = str;

    return true;
}

void ImGuiImpl::Shutdown()
{
    //    ImGui_ImplVulkan_Shutdown();
    //    ImGui_ImplGlfw_Shutdown();
    //    ImGui::DestroyContext();
}

void ImGuiImpl::NewFrame()
{
    //    // Resize swap chain?
    //    if (g_SwapChainRebuild)
    //    {
    //        int width, height;
    //        Window::GetSize(&width, &height);
    //        if (width > 0 && height > 0)
    //        {
    //            ImGui_ImplVulkan_SetMinImageCount(g_MinImageCount);
    //            ImGui_ImplVulkanH_CreateOrResizeWindow(g_ctx.instance, g_ctx.physicalDevice, g_ctx.device, &g_MainWindowData, g_ctx.queueFamily, g_ctx.allocator, width, height, g_MinImageCount);
    //            g_MainWindowData.FrameIndex = 0;
    //            g_SwapChainRebuild = false;
    //        }
    //    }
    //
    //    // Start the Dear ImGui frame
    //    ImGui_ImplVulkan_NewFrame();
    //    ImGui_ImplGlfw_NewFrame();
    //    ImGui::NewFrame();
}

void ImGuiImpl::EndFrame()
{
    //    int w, h;
    //    Window::GetSize(&w, &h);
    //
    //    ImGui::Render();
    //    ImDrawData* mainDrawData = ImGui::GetDrawData();
    //    const bool mainIsMinimized = (mainDrawData->DisplaySize.x <= 0.0f || mainDrawData->DisplaySize.y <= 0.0f);
    //    //wd->ClearValue.color.float32[0] = clear_color.x * clear_color.w;
    //    //wd->ClearValue.color.float32[1] = clear_color.y * clear_color.w;
    //    //wd->ClearValue.color.float32[2] = clear_color.z * clear_color.w;
    //    //wd->ClearValue.color.float32[3] = clear_color.w;
    //    if (!mainIsMinimized)
    //        FrameRender(w, h, mainDrawData);
    //
    //    // Update and Render additional Platform Windows
    //    ImGuiIO& io = ImGui::GetIO();
    //    if (io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable)
    //    {
    //        ImGui::UpdatePlatformWindows();
    //        ImGui::RenderPlatformWindowsDefault();
    //    }
    //
    //    // Present Main Platform Window
    //    if (!mainIsMinimized)
    //        FramePresent();
}

static void FrameRender(int w, int h, ImDrawData* draw_data)
{
    //    ImGui_ImplVulkanH_Window
    //    VkResult err;
    //
    //    VkSemaphore image_acquired_semaphore = g_ctx.frameSemaphores[g_ctx.semaphoreIndex].imageAcquiredSemaphore;
    //    VkSemaphore render_complete_semaphore = g_ctx.frameSemaphores[g_ctx.semaphoreIndex].renderCompleteSemaphore;
    //    err = vkAcquireNextImageKHR(g_ctx.device, g_ctx.swapchain, UINT64_MAX, image_acquired_semaphore, VK_NULL_HANDLE, &g_ctx.frameIndex);
    //    if (err == VK_ERROR_OUT_OF_DATE_KHR || err == VK_SUBOPTIMAL_KHR)
    //    {
    //        g_SwapChainRebuild = true;
    //        return;
    //    }
    //    check_vk_result(err);
    //
    //    VkFrame* fd = &g_ctx.frames[g_ctx.frameIndex];
    //    {
    //        err = vkWaitForFences(g_ctx.device, 1, &fd->fence, VK_TRUE, UINT64_MAX);    // wait indefinitely instead of periodically checking
    //        check_vk_result(err);
    //
    //        err = vkResetFences(g_ctx.device, 1, &fd->fence);
    //        check_vk_result(err);
    //    }
    //    {
    //        err = vkResetCommandPool(g_ctx.device, fd->commandPool, 0);
    //        check_vk_result(err);
    //        VkCommandBufferBeginInfo info = {};
    //        info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    //        info.flags |= VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    //        err = vkBeginCommandBuffer(fd->commandBuffer, &info);
    //        check_vk_result(err);
    //    }
    //    {
    //        VkRenderPassBeginInfo info = {};
    //        info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    //        info.renderPass = g_ctx.renderPass;
    //        info.framebuffer = fd->framebuffer;
    //        info.renderArea.extent.width = w;
    //        info.renderArea.extent.height = h;
    //        info.clearValueCount = 1;
    //        info.pClearValues = &g_ctx.clearValue;
    //        vkCmdBeginRenderPass(fd->commandBuffer, &info, VK_SUBPASS_CONTENTS_INLINE);
    //    }
    //
    //    // Record dear imgui primitives into command buffer
    //    ImGui_ImplVulkan_RenderDrawData(draw_data, fd->commandBuffer);
    //
    //    // Submit command buffer
    //    vkCmdEndRenderPass(fd->commandBuffer);
    //    {
    //        VkPipelineStageFlags wait_stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    //        VkSubmitInfo info = {};
    //        info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    //        info.waitSemaphoreCount = 1;
    //        info.pWaitSemaphores = &image_acquired_semaphore;
    //        info.pWaitDstStageMask = &wait_stage;
    //        info.commandBufferCount = 1;
    //        info.pCommandBuffers = &fd->commandBuffer;
    //        info.signalSemaphoreCount = 1;
    //        info.pSignalSemaphores = &render_complete_semaphore;
    //
    //        err = vkEndCommandBuffer(fd->commandBuffer);
    //        check_vk_result(err);
    //        err = vkQueueSubmit(g_ctx.queue, 1, &info, fd->fence);
    //        check_vk_result(err);
    //    }
}