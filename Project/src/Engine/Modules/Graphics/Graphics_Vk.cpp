#include "Engine/Modules/Graphics.hpp"

#include "Engine/Core/File.hpp"
#include "Engine/Core/Profiler.hpp"
#include "Engine/Core/Memory.hpp"

#include "Engine/Modules/Window.hpp"

#ifdef GRAPHICS_VK_BACKEND

#ifdef WINDOW_GLFW_BACKEND
#define GLFW_INCLUDE_NONE
#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <vulkan/vulkan.h>
#endif

#ifdef _DEBUG
#define GRAPHICS_VK_DEBUG_REPORT
#endif

#define ARRAYSIZE(_ARR)          ((uint32_t)(sizeof(_ARR) / sizeof(*(_ARR))))

struct Frame
{
    VkDevice                    device = VK_NULL_HANDLE;
    VkFence                     queueSubmitFence = VK_NULL_HANDLE;
    VkCommandPool               primaryCommandPool = VK_NULL_HANDLE;
    VkCommandBuffer             primaryCommandBuffer = VK_NULL_HANDLE;
    VkSemaphore                 swapchainAcquireSemaphore = VK_NULL_HANDLE;
    VkSemaphore                 swapchainReleaseSemaphore = VK_NULL_HANDLE;
    int32_t                     queueIndex;
};

struct Context
{
    VkInstance                  instance = VK_NULL_HANDLE;
    VkPhysicalDevice            physicalDevice = VK_NULL_HANDLE;
    VkDevice                    device = VK_NULL_HANDLE;
    VkQueue                     queue = VK_NULL_HANDLE;
    VkSurfaceKHR                surface = VK_NULL_HANDLE;

    VkSwapchainKHR              swapchain = VK_NULL_HANDLE;
    uint32_t                    width = 0;
    uint32_t                    height = 0;
    VkFormat                    format = VK_FORMAT_UNDEFINED;

    std::vector<VkImageView>    imageViews;
    std::vector<VkFramebuffer>  framebuffers;

    int32_t                     graphicsQueueIndex = -1;

    VkRenderPass                renderPass = VK_NULL_HANDLE;
    VkPipeline                  pipeline = VK_NULL_HANDLE;
    VkPipelineLayout            pipelineLayout = VK_NULL_HANDLE;

    std::vector<VkSemaphore>    recycledSemaphores;
    std::vector<Frame>          frames;

    VkDebugReportCallbackEXT    debugCallback = VK_NULL_HANDLE;
};

static Context g_ctx;

#if defined(GRAPHICS_VK_DEBUG_REPORT) || defined(GRAPHICS_VK_VALIDATION_LAYERS)
static VKAPI_ATTR VkBool32 VKAPI_CALL DebugCallback(VkDebugReportFlagsEXT flags, VkDebugReportObjectTypeEXT type,
    uint64_t object, size_t location, int32_t message_code,
    const char* layerPrefix, const char* message, void* userData)
{
    if (flags & VK_DEBUG_REPORT_ERROR_BIT_EXT)
    {
        Log::Error("Validation Layer: Error: {}: {}", layerPrefix, message);
    }
    else if (flags & VK_DEBUG_REPORT_WARNING_BIT_EXT)
    {
        Log::Error("Validation Layer: Warning: {}: {}", layerPrefix, message);
    }
    else if (flags & VK_DEBUG_REPORT_PERFORMANCE_WARNING_BIT_EXT)
    {
        Log::Warning("Validation Layer: Performance warning: {}: {}", layerPrefix, message);
    }
    else
    {
        Log::Info("Validation Layer: Information: {}: {}", layerPrefix, message);
    }
    return VK_FALSE;
}
#endif

static void InitializeInstance(uint32_t extensionsCount, const char** extensions)
{
    // Create Vulkan Instance
    {
        VkInstanceCreateInfo create_info{ VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO };
        create_info.enabledExtensionCount = extensionsCount;
        create_info.ppEnabledExtensionNames = extensions;

#if defined(GRAPHICS_VK_DEBUG_REPORT) || defined(GRAPHICS_VK_VALIDATION_LAYERS)
        // Enabling validation layers
        const char* layers[] = { "VK_LAYER_KHRONOS_validation" };
        create_info.enabledLayerCount = 1;
        create_info.ppEnabledLayerNames = layers;

        // Enable debug report extension (we need additional storage, so we duplicate the user array to add our new extension to it)
        const char** extensions_ext = (const char**)malloc(sizeof(const char*) * (extensionsCount + 1));
        memcpy(extensions_ext, extensions, extensionsCount * sizeof(const char*));
        extensions_ext[extensionsCount] = "VK_EXT_debug_report";
        create_info.enabledExtensionCount = extensionsCount + 1;
        create_info.ppEnabledExtensionNames = extensions_ext;

        // Create Vulkan Instance
        VkResult err = vkCreateInstance(&create_info, nullptr /*g_ctx.allocator*/, &g_ctx.instance);
        //check_vk_result(err);
        free(extensions_ext);

        // Get the function pointer (required for any extensions)
        auto vkCreateDebugReportCallbackEXT = (PFN_vkCreateDebugReportCallbackEXT)vkGetInstanceProcAddr(g_ctx.instance, "vkCreateDebugReportCallbackEXT");
        ENGINE_ASSERT(vkCreateDebugReportCallbackEXT != NULL);

        // Setup the debug report callback
        VkDebugReportCallbackCreateInfoEXT debug_report_ci{ VK_STRUCTURE_TYPE_DEBUG_REPORT_CALLBACK_CREATE_INFO_EXT };
        debug_report_ci.flags = VK_DEBUG_REPORT_ERROR_BIT_EXT | VK_DEBUG_REPORT_WARNING_BIT_EXT | VK_DEBUG_REPORT_PERFORMANCE_WARNING_BIT_EXT;
        debug_report_ci.pfnCallback = DebugCallback;
        debug_report_ci.pUserData = NULL;
        err = vkCreateDebugReportCallbackEXT(g_ctx.instance, &debug_report_ci, nullptr /*g_ctx.allocator*/, &g_ctx.debugCallback);
        //check_vk_result(err);
#else

        // Create Vulkan Instance without any debug feature
        VkResult err = vkCreateInstance(&create_info, g_Allocator, &g_Instance);
        //check_vk_result(err);
        //IM_UNUSED(g_DebugReport);
#endif
    }
}

static void InitializeDevice()
{
    // Select GPU
    {
        uint32_t gpuCount;
        VkResult err = vkEnumeratePhysicalDevices(g_ctx.instance, &gpuCount, NULL);
        //check_vk_result(err);
        ENGINE_ASSERT(gpuCount > 0);

        VkPhysicalDevice* gpus = (VkPhysicalDevice*)malloc(sizeof(VkPhysicalDevice) * gpuCount);
        err = vkEnumeratePhysicalDevices(g_ctx.instance, &gpuCount, gpus);
        //check_vk_result(err);

        // If a number >1 of GPUs got reported, find discrete GPU if present, or use first one available.
        // This covers most common cases (multi-gpu/integrated+dedicated graphics).
        // TODO: Handling more complicated setups (multiple dedicated GPUs) is not implemented.
        uint32_t gpuIndex = 0;
        for (int i = 0; i < gpuCount; i++)
        {
            VkPhysicalDeviceProperties properties;
            vkGetPhysicalDeviceProperties(gpus[i], &properties);
            if (properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU)
            {
                gpuIndex = i;
                break;
            }
        }

        g_ctx.physicalDevice = gpus[gpuIndex];
        free(gpus);
    }

    // Select graphics queue family
    {
        uint32_t count;
        vkGetPhysicalDeviceQueueFamilyProperties(g_ctx.physicalDevice, &count, NULL);
        VkQueueFamilyProperties* queues = (VkQueueFamilyProperties*)malloc(sizeof(VkQueueFamilyProperties) * count);
        vkGetPhysicalDeviceQueueFamilyProperties(g_ctx.physicalDevice, &count, queues);
        for (uint32_t i = 0; i < count; i++)
        {
            if (queues[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)
            {
                g_ctx.graphicsQueueIndex = i;
                break;
            }
        }

        free(queues);
        ENGINE_ASSERT(g_ctx.graphicsQueueIndex != -1);
    }

    // Create Logical Device (with 1 queue)
    {
        uint32_t deviceExtensionCount = 1;
        const char* deviceExtensions[] = { "VK_KHR_swapchain" };

        // TODO: Should probably validate these
        //VK_CHECK(vkEnumerateDeviceExtensionProperties(context.gpu, nullptr, &device_extension_count, nullptr));
        //std::vector<VkExtensionProperties> device_extensions(device_extension_count);
        //VK_CHECK(vkEnumerateDeviceExtensionProperties(context.gpu, nullptr, &device_extension_count, device_extensions.data()));
        //
        //if (!validate_extensions(required_device_extensions, device_extensions))
        //{
        //    throw std::runtime_error("Required device extensions are missing, will try without.");
        //}

        const float queuePriority[] = { 1.0f };

        VkDeviceQueueCreateInfo queueInfo{ VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO };
        queueInfo.queueFamilyIndex = g_ctx.graphicsQueueIndex;
        queueInfo.queueCount = 1;
        queueInfo.pQueuePriorities = queuePriority;
        VkDeviceCreateInfo create_info{ VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO };
        create_info.queueCreateInfoCount = 1;
        create_info.pQueueCreateInfos = &queueInfo;
        create_info.enabledExtensionCount = deviceExtensionCount;
        create_info.ppEnabledExtensionNames = deviceExtensions;
        VkResult err = vkCreateDevice(g_ctx.physicalDevice, &create_info, nullptr /*g_ctx.allocator*/, &g_ctx.device);
        //check_vk_result(err);
        vkGetDeviceQueue(g_ctx.device, g_ctx.graphicsQueueIndex, 0, &g_ctx.queue);
    }

    // Create Descriptor Pool
    //{
    //    VkDescriptorPoolSize pool_sizes[] =
    //    {
    //        { VK_DESCRIPTOR_TYPE_SAMPLER, 1000 },
    //        { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1000 },
    //        { VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1000 },
    //        { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1000 },
    //        { VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, 1000 },
    //        { VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER, 1000 },
    //        { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1000 },
    //        { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1000 },
    //        { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1000 },
    //        { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC, 1000 },
    //        { VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT, 1000 }
    //    };
    //    VkDescriptorPoolCreateInfo pool_info = {};
    //    pool_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    //    pool_info.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    //    pool_info.maxSets = 1000 * ARRAYSIZE(pool_sizes);
    //    pool_info.poolSizeCount = (uint32_t)ARRAYSIZE(pool_sizes);
    //    pool_info.pPoolSizes = pool_sizes;
    //    VkResult err = vkCreateDescriptorPool(g_ctx.device, &pool_info, g_ctx.allocator, &g_ctx.descriptorPool);
    //    //check_vk_result(err);
    //}
}

static void InitializeFrame(Frame& frame)
{
    VkFenceCreateInfo fenceInfo{ VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
    fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    VkResult err = vkCreateFence(g_ctx.device, &fenceInfo, nullptr, &frame.queueSubmitFence);

    VkCommandPoolCreateInfo cmdPoolInfo{ VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO };
    cmdPoolInfo.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
    cmdPoolInfo.queueFamilyIndex = g_ctx.graphicsQueueIndex;
    err = vkCreateCommandPool(g_ctx.device, &cmdPoolInfo, nullptr, &frame.primaryCommandPool);

    VkCommandBufferAllocateInfo cmdBuffInfo{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO };
    cmdBuffInfo.commandPool = frame.primaryCommandPool;
    cmdBuffInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cmdBuffInfo.commandBufferCount = 1;
    err = vkAllocateCommandBuffers(g_ctx.device, &cmdBuffInfo, &frame.primaryCommandBuffer);

    frame.device = g_ctx.device;
    frame.queueIndex = g_ctx.graphicsQueueIndex;
}

static VkSurfaceFormatKHR SelectSurfaceFormat()
{
    const VkFormat requestFormats[] = { VK_FORMAT_B8G8R8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_B8G8R8_UNORM, VK_FORMAT_R8G8B8_UNORM };
    const uint32_t requestFormatsCount = ARRAYSIZE(requestFormats);
    
    const VkColorSpaceKHR requestColorSpace = VK_COLORSPACE_SRGB_NONLINEAR_KHR;

    // Per Spec Format and View Format are expected to be the same unless VK_IMAGE_CREATE_MUTABLE_BIT was set at image creation
    // Assuming that the default behavior is without setting this bit, there is no need for separate Swapchain image and image view format
    // Additionally several new color spaces were introduced with Vulkan Spec v1.0.40,
    // hence we must make sure that a format with the mostly available color space, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR, is found and used.
    uint32_t availCount;
    vkGetPhysicalDeviceSurfaceFormatsKHR(g_ctx.physicalDevice, g_ctx.surface, &availCount, nullptr);
    std::vector<VkSurfaceFormatKHR> availFormat;
    availFormat.resize(availCount);
    vkGetPhysicalDeviceSurfaceFormatsKHR(g_ctx.physicalDevice, g_ctx.surface, &availCount, availFormat.data());

    // First check if only one format, VK_FORMAT_UNDEFINED, is available, which would imply that any format is available
    if (availCount == 1)
    {
        if (availFormat[0].format == VK_FORMAT_UNDEFINED)
        {
            VkSurfaceFormatKHR ret;
            ret.format = requestFormats[0];
            ret.colorSpace = requestColorSpace;
            return ret;
        }
        else
        {
            // No point in searching another format
            return availFormat[0];
        }
    }
    else
    {
        // Request several formats, the first found will be used
        for (uint32_t request_i = 0; request_i < requestFormatsCount; request_i++)
            for (uint32_t avail_i = 0; avail_i < availCount; avail_i++)
                if (availFormat[avail_i].format == requestFormats[request_i] && availFormat[avail_i].colorSpace == requestColorSpace)
                    return availFormat[avail_i];

        // If none of the requested image formats could be found, use the first available
        return availFormat[0];
    }
}

static VkPresentModeKHR SelectPresentMode()
{
    VkPresentModeKHR presentModes[] = { VK_PRESENT_MODE_MAILBOX_KHR, VK_PRESENT_MODE_IMMEDIATE_KHR, VK_PRESENT_MODE_FIFO_KHR };
    uint32_t requestModesCount = ARRAYSIZE(presentModes);

    // Request a certain mode and confirm that it is available. If not use VK_PRESENT_MODE_FIFO_KHR which is mandatory
    uint32_t availCount = 0;
    vkGetPhysicalDeviceSurfacePresentModesKHR(g_ctx.physicalDevice, g_ctx.surface, &availCount, nullptr);
    std::vector<VkPresentModeKHR> availModes;
    availModes.resize(availCount);
    vkGetPhysicalDeviceSurfacePresentModesKHR(g_ctx.physicalDevice, g_ctx.surface, &availCount, availModes.data());

    //for (uint32_t avail_i = 0; avail_i < avail_count; avail_i++)
    //    printf("[vulkan] avail_modes[%d] = %d\n", avail_i, avail_modes[avail_i]);

    for (uint32_t request_i = 0; request_i < requestModesCount; request_i++)
        for (uint32_t avail_i = 0; avail_i < availCount; avail_i++)
            if (presentModes[request_i] == availModes[avail_i])
                return presentModes[request_i];

    return VK_PRESENT_MODE_FIFO_KHR; // Always available
}

static uint32_t GetMinImageCount(VkSurfaceCapabilitiesKHR surfaceProperties, VkPresentModeKHR presentMode)
{
    uint32_t minImageCount = 0;

    // (ImGui note) Even thought mailbox seems to get us maximum framerate with a single window, it halves framerate with a second window etc. (w/ Nvidia and SDK 1.82.1)
    if (presentMode == VK_PRESENT_MODE_MAILBOX_KHR)
        minImageCount = 3;

    // FIFO must be supported by all implementations.
    else if (presentMode == VK_PRESENT_MODE_FIFO_KHR || presentMode == VK_PRESENT_MODE_FIFO_RELAXED_KHR)
        minImageCount = 2;

    else if (presentMode == VK_PRESENT_MODE_IMMEDIATE_KHR)
        minImageCount = 1;

    // Make sure we have at least the minimun number of VkImages to use in the swapchain.
    if (minImageCount < surfaceProperties.minImageCount)
    {
        minImageCount = surfaceProperties.minImageCount;
    }
    else if ((surfaceProperties.maxImageCount > 0) && (minImageCount > surfaceProperties.maxImageCount))
    {
        // Application must settle for fewer images than desired.
        minImageCount = surfaceProperties.maxImageCount;
    }

    return minImageCount;
}

static VkSurfaceTransformFlagBitsKHR FindSuitablePreTransfrom(VkSurfaceCapabilitiesKHR surfaceProperties)
{
    if (surfaceProperties.supportedTransforms & VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR)
        return VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;

    return surfaceProperties.currentTransform;
}

static VkCompositeAlphaFlagBitsKHR GetSupportedComposite(VkSurfaceCapabilitiesKHR surfaceProperties)
{
    if (surfaceProperties.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR)
        return VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;

    if (surfaceProperties.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR)
        return VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR;

    if (surfaceProperties.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR)
        return VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR;

    if (surfaceProperties.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR)
        return VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR;
    
    return VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
}

static void InitializeSwapchain(uint32_t width, uint32_t height)
{
    VkSwapchainKHR oldSwapchain = g_ctx.swapchain;

    VkSurfaceCapabilitiesKHR surfaceProperties;
    VkResult err = vkGetPhysicalDeviceSurfaceCapabilitiesKHR(g_ctx.physicalDevice, g_ctx.surface, &surfaceProperties);

    VkSurfaceFormatKHR surfaceFormat = SelectSurfaceFormat();

    VkExtent2D swapchainSize = surfaceProperties.currentExtent;
    if (swapchainSize.width == 0xFFFFFFFF)
    {
        swapchainSize.width = width;
        swapchainSize.height = height;
    }

    VkPresentModeKHR presentMode = SelectPresentMode();
    uint32_t minImageCount = GetMinImageCount(surfaceProperties, presentMode);
    VkSurfaceTransformFlagBitsKHR preTransform = FindSuitablePreTransfrom(surfaceProperties);
    VkCompositeAlphaFlagBitsKHR composite = GetSupportedComposite(surfaceProperties);

    VkSwapchainCreateInfoKHR info{ VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR };
    info.surface = g_ctx.surface;
    info.minImageCount = minImageCount;
    info.imageFormat = surfaceFormat.format;
    info.imageColorSpace = surfaceFormat.colorSpace;
    info.imageExtent.width = swapchainSize.width;
    info.imageExtent.height = swapchainSize.height;
    info.imageArrayLayers = 1;
    info.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    info.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE; // Assume that graphics family == present family
    info.preTransform = preTransform;
    info.compositeAlpha = composite;
    info.presentMode = presentMode;
    info.clipped = VK_TRUE;
    info.oldSwapchain = oldSwapchain;

    err = vkCreateSwapchainKHR(g_ctx.device, &info, nullptr, &g_ctx.swapchain);

    if (oldSwapchain != VK_NULL_HANDLE)
    {
        // TODO: Handle this
        //for (VkImageView imageView : g_ctx.imageViews)
        //{
        //    vkDestroyImageView(g_ctx.device, imageView, nullptr);
        //}
        //
        //uint32_t imageCount;
        //err = vkGetSwapchainImagesKHR(g_ctx.device, oldSwapchain, &imageCount, nullptr);
        //
        //for (size_t i = 0; i < imageCount; i++)
        //{
        //    ShutdownPerFrame(g_ctx.perframe[i]);
        //}
        //
        //g_ctx.imageViews.clear();
        //
        //vkDestroySwapchainKHR(g_ctx.device, oldSwapchain, nullptr);
    }

    g_ctx.width = swapchainSize.width;
    g_ctx.height = swapchainSize.height;
    g_ctx.format = surfaceFormat.format;

    uint32_t imageCount;
    err = vkGetSwapchainImagesKHR(g_ctx.device, g_ctx.swapchain, &imageCount, nullptr);

    /// The swapchain images.
    std::vector<VkImage> swapchainImages(imageCount);
    err = vkGetSwapchainImagesKHR(g_ctx.device, g_ctx.swapchain, &imageCount, swapchainImages.data());

    // Initialize per-frame resources.
    // Every swapchain image has its own command pool and fence manager.
    // This makes it very easy to keep track of when we can reset command buffers and such.
    g_ctx.frames.clear();
    g_ctx.frames.resize(imageCount);

    for (size_t i = 0; i < imageCount; i++)
    {
        InitializeFrame(g_ctx.frames[i]);
    }

    for (size_t i = 0; i < imageCount; i++)
    {
        // Create an image view which we can render into.
        VkImageViewCreateInfo viewInfo{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
        viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
        viewInfo.format = g_ctx.format;
        viewInfo.image = swapchainImages[i];
        viewInfo.subresourceRange.levelCount = 1;
        viewInfo.subresourceRange.layerCount = 1;
        viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        viewInfo.components.r = VK_COMPONENT_SWIZZLE_R;
        viewInfo.components.g = VK_COMPONENT_SWIZZLE_G;
        viewInfo.components.b = VK_COMPONENT_SWIZZLE_B;
        viewInfo.components.a = VK_COMPONENT_SWIZZLE_A;

        VkImageView image_view;
        err = vkCreateImageView(g_ctx.device, &viewInfo, nullptr, &image_view);

        g_ctx.imageViews.push_back(image_view);
    }
}

static void InitializeFramebuffers()
{
    // Create framebuffer for each swapchain image view
    for (auto& imageView : g_ctx.imageViews)
    {
        // Build the framebuffer.
        VkFramebufferCreateInfo fb_info{ VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO };
        fb_info.renderPass = g_ctx.renderPass;
        fb_info.attachmentCount = 1;
        fb_info.pAttachments = &imageView;
        fb_info.width = g_ctx.width;
        fb_info.height = g_ctx.height;
        fb_info.layers = 1;

        VkFramebuffer framebuffer;
        VkResult err =vkCreateFramebuffer(g_ctx.device, &fb_info, nullptr, &framebuffer);

        g_ctx.framebuffers.push_back(framebuffer);
    }
}

static void InitializeRenderPass()
{
    VkAttachmentDescription attachment = { 0 };
    // Backbuffer format.
    attachment.format = g_ctx.format;
    // Not multisampled.
    attachment.samples = VK_SAMPLE_COUNT_1_BIT;
    // When starting the frame, we want tiles to be cleared.
    attachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    // When ending the frame, we want tiles to be written out.
    attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    // Don't care about stencil since we're not using it.
    attachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    attachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;

    // The image layout will be undefined when the render pass begins.
    attachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    // After the render pass is complete, we will transition to PRESENT_SRC_KHR layout.
    attachment.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

    // We have one subpass. This subpass has one color attachment.
    // While executing this subpass, the attachment will be in attachment optimal layout.
    VkAttachmentReference colorRef = { 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };

    // We will end up with two transitions.
    // The first one happens right before we start subpass #0, where
    // UNDEFINED is transitioned into COLOR_ATTACHMENT_OPTIMAL.
    // The final layout in the render pass attachment states PRESENT_SRC_KHR, so we
    // will get a final transition from COLOR_ATTACHMENT_OPTIMAL to PRESENT_SRC_KHR.
    VkSubpassDescription subpass = { 0 };
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &colorRef;

    // Create a dependency to external events.
    // We need to wait for the WSI semaphore to signal.
    // Only pipeline stages which depend on COLOR_ATTACHMENT_OUTPUT_BIT will
    // actually wait for the semaphore, so we must also wait for that pipeline stage.
    VkSubpassDependency dependency = { 0 };
    dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
    dependency.dstSubpass = 0;
    dependency.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependency.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;

    // Since we changed the image layout, we need to make the memory visible to
    // color attachment to modify.
    dependency.srcAccessMask = 0;
    dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

    // Finally, create the renderpass.
    VkRenderPassCreateInfo rpInfo = { VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO };
    rpInfo.attachmentCount = 1;
    rpInfo.pAttachments = &attachment;
    rpInfo.subpassCount = 1;
    rpInfo.pSubpasses = &subpass;
    rpInfo.dependencyCount = 1;
    rpInfo.pDependencies = &dependency;

    VkResult err = vkCreateRenderPass(g_ctx.device, &rpInfo, nullptr, &g_ctx.renderPass);
}

static void InitializePipeline()
{
//    // Create a blank pipeline layout.
//    // We are not binding any resources to the pipeline in this first sample.
//    VkPipelineLayoutCreateInfo layout_info{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
//    VK_CHECK(vkCreatePipelineLayout(context.device, &layout_info, nullptr, &context.pipeline_layout));
//
//    VkPipelineVertexInputStateCreateInfo vertex_input{ VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
//
//    // Specify we will use triangle lists to draw geometry.
//    VkPipelineInputAssemblyStateCreateInfo input_assembly{ VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO };
//    input_assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
//
//    // Specify rasterization state.
//    VkPipelineRasterizationStateCreateInfo raster{ VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO };
//    raster.cullMode = VK_CULL_MODE_BACK_BIT;
//    raster.frontFace = VK_FRONT_FACE_CLOCKWISE;
//    raster.lineWidth = 1.0f;
//
//    // Our attachment will write to all color channels, but no blending is enabled.
//    VkPipelineColorBlendAttachmentState blend_attachment{};
//    blend_attachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
//
//    VkPipelineColorBlendStateCreateInfo blend{ VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO };
//    blend.attachmentCount = 1;
//    blend.pAttachments = &blend_attachment;
//
//    // We will have one viewport and scissor box.
//    VkPipelineViewportStateCreateInfo viewport{ VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO };
//    viewport.viewportCount = 1;
//    viewport.scissorCount = 1;
//
//    // Disable all depth testing.
//    VkPipelineDepthStencilStateCreateInfo depth_stencil{ VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
//
//    // No multisampling.
//    VkPipelineMultisampleStateCreateInfo multisample{ VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO };
//    multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
//
//    // Specify that these states will be dynamic, i.e. not part of pipeline state object.
//    std::array<VkDynamicState, 2> dynamics{ VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
//
//    VkPipelineDynamicStateCreateInfo dynamic{ VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO };
//    dynamic.pDynamicStates = dynamics.data();
//    dynamic.dynamicStateCount = vkb::to_u32(dynamics.size());
//
//    // Load our SPIR-V shaders.
//    std::array<VkPipelineShaderStageCreateInfo, 2> shader_stages{};
//
//    // Vertex stage of the pipeline
//    shader_stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
//    shader_stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
//    shader_stages[0].module = load_shader_module(context, "triangle.vert");
//    shader_stages[0].pName = "main";
//
//    // Fragment stage of the pipeline
//    shader_stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
//    shader_stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
//    shader_stages[1].module = load_shader_module(context, "triangle.frag");
//    shader_stages[1].pName = "main";
//
//    VkGraphicsPipelineCreateInfo pipe{ VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO };
//    pipe.stageCount = vkb::to_u32(shader_stages.size());
//    pipe.pStages = shader_stages.data();
//    pipe.pVertexInputState = &vertex_input;
//    pipe.pInputAssemblyState = &input_assembly;
//    pipe.pRasterizationState = &raster;
//    pipe.pColorBlendState = &blend;
//    pipe.pMultisampleState = &multisample;
//    pipe.pViewportState = &viewport;
//    pipe.pDepthStencilState = &depth_stencil;
//    pipe.pDynamicState = &dynamic;
//
//    // We need to specify the pipeline layout and the render pass description up front as well.
//    pipe.renderPass = context.render_pass;
//    pipe.layout = context.pipeline_layout;
//
//    VK_CHECK(vkCreateGraphicsPipelines(context.device, VK_NULL_HANDLE, 1, &pipe, nullptr, &context.pipeline));
//
//    // Pipeline is baked, we can delete the shader modules now.
//    vkDestroyShaderModule(context.device, shader_stages[0].module, nullptr);
//    vkDestroyShaderModule(context.device, shader_stages[1].module, nullptr);
}

bool Graphics::InitializeBackend(void* device)
{
#ifdef WINDOW_GLFW_BACKEND
    GLFWwindow* glfwWindow = (GLFWwindow*)device;

    uint32_t extensionsCount = 0;
    const char** extensions = glfwGetRequiredInstanceExtensions(&extensionsCount);

    InitializeInstance(extensionsCount, extensions);

    VkResult err = glfwCreateWindowSurface(g_ctx.instance, glfwWindow, nullptr /*g_ctx.allocator*/, &g_ctx.surface);
    //check_vk_result(err);
#else

    Log::Error("`Window backend not supported!");
    return false;
#endif

    int w, h;
    Window::GetSize(&w, &h);

    InitializeDevice();
    InitializeSwapchain(w, h);
    InitializeRenderPass();
    InitializeFramebuffers();

    InitializePipeline();
    
    return true;
}

static void ShutdownFramebuffers()
{
    // Wait until device is idle before teardown.
    vkQueueWaitIdle(g_ctx.queue);

    for (auto& framebuffer : g_ctx.framebuffers)
    {
        vkDestroyFramebuffer(g_ctx.device, framebuffer, nullptr);
    }

    g_ctx.framebuffers.clear();
}

static void ShutdownFrame(Frame& frame)
{
    if (frame.queueSubmitFence != VK_NULL_HANDLE)
    {
        vkDestroyFence(g_ctx.device, frame.queueSubmitFence, nullptr);
        frame.queueSubmitFence = VK_NULL_HANDLE;
    }

    if (frame.primaryCommandBuffer != VK_NULL_HANDLE)
    {
        vkFreeCommandBuffers(g_ctx.device, frame.primaryCommandPool, 1, &frame.primaryCommandBuffer);
        frame.primaryCommandBuffer = VK_NULL_HANDLE;
    }

    if (frame.primaryCommandPool != VK_NULL_HANDLE)
    {
        vkDestroyCommandPool(g_ctx.device, frame.primaryCommandPool, nullptr);
        frame.primaryCommandPool = VK_NULL_HANDLE;
    }

    if (frame.swapchainAcquireSemaphore != VK_NULL_HANDLE)
    {
        vkDestroySemaphore(g_ctx.device, frame.swapchainAcquireSemaphore, nullptr);
        frame.swapchainAcquireSemaphore = VK_NULL_HANDLE;
    }

    if (frame.swapchainReleaseSemaphore != VK_NULL_HANDLE)
    {
        vkDestroySemaphore(g_ctx.device, frame.swapchainReleaseSemaphore, nullptr);
        frame.swapchainReleaseSemaphore = VK_NULL_HANDLE;
    }

    frame.device = VK_NULL_HANDLE;
    frame.queueIndex = -1;
}

void Graphics::ShutdownBackend()
{
    // Don't release anything until the GPU is completely idle.
    vkDeviceWaitIdle(g_ctx.device);

    ShutdownFramebuffers();

    for (auto& frame : g_ctx.frames)
    {
        ShutdownFrame(frame);
    }

    g_ctx.frames.clear();

    for (auto semaphore : g_ctx.recycledSemaphores)
    {
        vkDestroySemaphore(g_ctx.device, semaphore, nullptr);
    }

    if (g_ctx.pipeline != VK_NULL_HANDLE)
    {
        vkDestroyPipeline(g_ctx.device, g_ctx.pipeline, nullptr);
    }

    if (g_ctx.pipelineLayout != VK_NULL_HANDLE)
    {
        vkDestroyPipelineLayout(g_ctx.device, g_ctx.pipelineLayout, nullptr);
    }

    if (g_ctx.renderPass != VK_NULL_HANDLE)
    {
        vkDestroyRenderPass(g_ctx.device, g_ctx.renderPass, nullptr);
    }

    for (VkImageView imageView : g_ctx.imageViews)
    {
        vkDestroyImageView(g_ctx.device, imageView, nullptr);
    }

    if (g_ctx.swapchain != VK_NULL_HANDLE)
    {
        vkDestroySwapchainKHR(g_ctx.device, g_ctx.swapchain, nullptr);
        g_ctx.swapchain = VK_NULL_HANDLE;
    }

    if (g_ctx.surface != VK_NULL_HANDLE)
    {
        vkDestroySurfaceKHR(g_ctx.instance, g_ctx.surface, nullptr);
        g_ctx.surface = VK_NULL_HANDLE;
    }

    if (g_ctx.device != VK_NULL_HANDLE)
    {
        vkDestroyDevice(g_ctx.device, nullptr);
        g_ctx.device = VK_NULL_HANDLE;
    }

#ifdef GRAPHICS_VK_DEBUG_REPORT
    if (g_ctx.debugCallback != VK_NULL_HANDLE)
    {
        auto vkDestroyDebugReportCallbackEXT = (PFN_vkDestroyDebugReportCallbackEXT)vkGetInstanceProcAddr(g_ctx.instance, "vkDestroyDebugReportCallbackEXT");
        ENGINE_ASSERT(vkDestroyDebugReportCallbackEXT != NULL);

        vkDestroyDebugReportCallbackEXT(g_ctx.instance, g_ctx.debugCallback, nullptr);
        g_ctx.debugCallback = VK_NULL_HANDLE;
    }
#endif
}

static VkResult AcquireNextImage(uint32_t* image)
{
    VkSemaphore acquire_semaphore;
    if (g_ctx.recycledSemaphores.empty())
    {
        VkSemaphoreCreateInfo info = { VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
        VkResult err = vkCreateSemaphore(g_ctx.device, &info, nullptr, &acquire_semaphore);
    }
    else
    {
        acquire_semaphore = g_ctx.recycledSemaphores.back();
        g_ctx.recycledSemaphores.pop_back();
    }

    VkResult res = vkAcquireNextImageKHR(g_ctx.device, g_ctx.swapchain, UINT64_MAX, acquire_semaphore, VK_NULL_HANDLE, image);

    if (res != VK_SUCCESS)
    {
        g_ctx.recycledSemaphores.push_back(acquire_semaphore);
        return res;
    }

    // If we have outstanding fences for this swapchain image, wait for them to complete first.
    // After begin frame returns, it is safe to reuse or delete resources which
    // were used previously.
    //
    // We wait for fences which completes N frames earlier, so we do not stall,
    // waiting for all GPU work to complete before this returns.
    // Normally, this doesn't really block at all,
    // since we're waiting for old frames to have been completed, but just in case.
    if (g_ctx.frames[*image].queueSubmitFence != VK_NULL_HANDLE)
    {
        vkWaitForFences(g_ctx.device, 1, &g_ctx.frames[*image].queueSubmitFence, true, UINT64_MAX);
        vkResetFences(g_ctx.device, 1, &g_ctx.frames[*image].queueSubmitFence);
    }

    if (g_ctx.frames[*image].primaryCommandPool != VK_NULL_HANDLE)
    {
        vkResetCommandPool(g_ctx.device, g_ctx.frames[*image].primaryCommandPool, 0);
    }

    // Recycle the old semaphore back into the semaphore manager.
    VkSemaphore old_semaphore = g_ctx.frames[*image].swapchainAcquireSemaphore;

    if (old_semaphore != VK_NULL_HANDLE)
    {
        g_ctx.recycledSemaphores.push_back(old_semaphore);
    }

    g_ctx.frames[*image].swapchainAcquireSemaphore = acquire_semaphore;

    return VK_SUCCESS;
}

static VkResult PresentImage(uint32_t index)
{
    VkPresentInfoKHR present{ VK_STRUCTURE_TYPE_PRESENT_INFO_KHR };
    present.swapchainCount = 1;
    present.pSwapchains = &g_ctx.swapchain;
    present.pImageIndices = &index;
    present.waitSemaphoreCount = 1;
    present.pWaitSemaphores = &g_ctx.frames[index].swapchainReleaseSemaphore;
    // Present swapchain image
    return vkQueuePresentKHR(g_ctx.queue, &present);
}

static void DemoRender(uint32_t index)
{
    // Render to this framebuffer.
    VkFramebuffer framebuffer = g_ctx.framebuffers[index];

    // Allocate or re-use a primary command buffer.
    VkCommandBuffer cmd = g_ctx.frames[index].primaryCommandBuffer;

    // We will only submit this once before it's recycled.
    VkCommandBufferBeginInfo begin_info{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
    begin_info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    // Begin command recording
    vkBeginCommandBuffer(cmd, &begin_info);

    // Set clear color values.
    VkClearValue clear_value;
    clear_value.color = { {1.01f, 0.01f, 0.033f, 1.0f} };

    // Begin the render pass.
    VkRenderPassBeginInfo rp_begin{ VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO };
    rp_begin.renderPass = g_ctx.renderPass;
    rp_begin.framebuffer = framebuffer;
    rp_begin.renderArea.extent.width = g_ctx.width;
    rp_begin.renderArea.extent.height = g_ctx.height;
    rp_begin.clearValueCount = 1;
    rp_begin.pClearValues = &clear_value;
    // We will add draw commands in the same command buffer.
    vkCmdBeginRenderPass(cmd, &rp_begin, VK_SUBPASS_CONTENTS_INLINE);

    VkViewport vp{};
    vp.width = static_cast<float>(g_ctx.width);
    vp.height = static_cast<float>(g_ctx.height);
    vp.minDepth = 0.0f;
    vp.maxDepth = 1.0f;
    // Set viewport dynamically
    vkCmdSetViewport(cmd, 0, 1, &vp);

    VkRect2D scissor{};
    scissor.extent.width = g_ctx.width;
    scissor.extent.height = g_ctx.height;
    // Set scissor dynamically
    vkCmdSetScissor(cmd, 0, 1, &scissor);

    // Bind the graphics pipeline.
    //vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, g_ctx.pipeline);

    // Draw three vertices with one instance.
    //vkCmdDraw(cmd, 3, 1, 0, 0);

    // Complete render pass.
    vkCmdEndRenderPass(cmd);

    // Complete the command buffer.
    VkResult err = vkEndCommandBuffer(cmd);

    // Submit it to the queue with a release semaphore.
    if (g_ctx.frames[index].swapchainReleaseSemaphore == VK_NULL_HANDLE)
    {
        VkSemaphoreCreateInfo semaphore_info{ VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
        err = vkCreateSemaphore(g_ctx.device, &semaphore_info, nullptr,
            &g_ctx.frames[index].swapchainReleaseSemaphore);
    }

    VkPipelineStageFlags wait_stage{ VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT };

    VkSubmitInfo info{ VK_STRUCTURE_TYPE_SUBMIT_INFO };
    info.commandBufferCount = 1;
    info.pCommandBuffers = &cmd;
    info.waitSemaphoreCount = 1;
    info.pWaitSemaphores = &g_ctx.frames[index].swapchainAcquireSemaphore;
    info.pWaitDstStageMask = &wait_stage;
    info.signalSemaphoreCount = 1;
    info.pSignalSemaphores = &g_ctx.frames[index].swapchainReleaseSemaphore;

    // Submit command buffer to graphics queue
    err = vkQueueSubmit(g_ctx.queue, 1, &info, g_ctx.frames[index].queueSubmitFence);
}

void Graphics::SwapBuffers()
{
    uint32_t index;
    auto res = AcquireNextImage(&index);

    // Handle outdated error in acquire.
    //if (res == VK_SUBOPTIMAL_KHR || res == VK_ERROR_OUT_OF_DATE_KHR)
    //{
    //    resize(context.swapchain_dimensions.width, context.swapchain_dimensions.height);
    //    res = acquire_next_image(context, &index);
    //}

    if (res != VK_SUCCESS)
    {
        vkQueueWaitIdle(g_ctx.queue);
        return;
    }

    //render_triangle(context, index);
    DemoRender(index);

    res = PresentImage(index);

    // Handle Outdated error in present.
    //if (res == VK_SUBOPTIMAL_KHR || res == VK_ERROR_OUT_OF_DATE_KHR)
    //{
    //    resize(context.swapchain_dimensions.width, context.swapchain_dimensions.height);
    //}
    //else if (res != VK_SUCCESS)
    //{
    //    LOGE("Failed to present swapchain image.");
    //}
}

GraphicsHandle Graphics::CreateShader(const ShaderInfo& info)
{
    return INVALID_GRAPHICS_HANDLE;
}

GraphicsHandle Graphics::CreatePipeline(const PipelineInfo& info)
{
    return INVALID_GRAPHICS_HANDLE;
}

void Graphics::ClearRenderTarget(const GraphicsHandle rt, const f32 clearColor[4])
{
}

void Graphics::ClearDepthStencil(const GraphicsHandle dt, ClearFlags flags, f32 depth, i32 stencil)
{
}

GraphicsHandle Graphics::CreateBuffer(const BufferInfo& info)
{
    return INVALID_GRAPHICS_HANDLE;
}

GraphicsHandle Graphics::CreateBuffer(const BufferInfo& info, const BufferData& data)
{
    return INVALID_GRAPHICS_HANDLE;
}

void Graphics::UpdateBuffer(const GraphicsHandle buffer, const BufferData& data)
{
}

void Graphics::SetStaticVariable(const GraphicsHandle pipeline, ShaderType shaderType, const char* name, const GraphicsHandle buffer)
{
}

void Graphics::SetPipeline(const GraphicsHandle pipeline)
{
}

void Graphics::SetVertexBuffers(i32 i, i32 count, const GraphicsHandle* pBuffers, const u64* offset)
{
}

void Graphics::SetIndexBuffer(const GraphicsHandle buffer, i32 i)
{
}

void Graphics::Draw(const DrawAttribs& attribs)
{
}

void Graphics::DrawIndexed(const DrawIndexedAttribs& attribs)
{
}

#endif // GRAPHICS_VK_BACKEND