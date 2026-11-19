#include <vulkan/vulkan.hpp>
#define GLFW_INCLUDE_NONE
#include "GLFW/glfw3.h"
#include "nvrhi/vulkan.h"
#include <iostream>
#include <vector>
#include <fstream>
#include <filesystem>
#ifdef _WIN32
#include <windows.h>
#endif
#include "nvrhi/utils.h"
#include <glm/glm.hpp>

VULKAN_HPP_DEFAULT_DISPATCH_LOADER_DYNAMIC_STORAGE

std::filesystem::path GetExecutableDir()
{
#ifdef _WIN32
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    return std::filesystem::path(path).parent_path();
#else
    return std::filesystem::canonical("/proc/self/exe").parent_path();
#endif
}


std::vector<uint8_t> ReadFile(const std::string& filename)
{
    std::ifstream file(filename, std::ios::ate | std::ios::binary);
    if (!file.is_open())
        throw std::runtime_error("Failed to open file: " + filename);

    size_t fileSize = static_cast<size_t>(file.tellg());
    file.seekg(0);
    std::vector<uint8_t> buffer(fileSize);
    file.read(reinterpret_cast<char*>(buffer.data()), fileSize);
    return buffer;
}

int main()
{
    if (!glfwInit())
        return -1;

    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    GLFWwindow* window = glfwCreateWindow(800, 600, "Test window", nullptr, nullptr);
    if (!window)
    {
        glfwTerminate();
        return -1;
    }


    // init dynamic dispatcher
    vk::detail::DynamicLoader dl;
    auto vkGetInstanceProcAddr = dl.getProcAddress<PFN_vkGetInstanceProcAddr>("vkGetInstanceProcAddr");
    VULKAN_HPP_DEFAULT_DISPATCHER.init(vkGetInstanceProcAddr);

    // create vulkan instance
    uint32_t glfwExtCount = 0;
    const char** glfwExts = glfwGetRequiredInstanceExtensions(&glfwExtCount);

    vk::ApplicationInfo appInfo("Guassia", 1, "GuassiaEngine", 1, VK_API_VERSION_1_3);
    vk::InstanceCreateInfo instanceInfo({}, &appInfo, 0, nullptr, glfwExtCount, glfwExts);
    vk::Instance instance = vk::createInstance(instanceInfo);
    VULKAN_HPP_DEFAULT_DISPATCHER.init(instance);

    vk::SurfaceKHR surface;
    VkSurfaceKHR rawSurface;
    if (glfwCreateWindowSurface(instance, window, nullptr, &rawSurface) != VK_SUCCESS)
    {
        std::cout << "Failed to create surface!\n";
        return -1;
    }
    surface = rawSurface;

    // Choose physical device
    auto physicalDevices = instance.enumeratePhysicalDevices();
    if (physicalDevices.empty())
    {
        std::cerr << "Cant find GPU!" << std::endl;
        return -1;
    }
    vk::PhysicalDevice physicalDevice = physicalDevices[0];
    std::cout << "GPU: " << physicalDevice.getProperties().deviceName << std::endl;

    // Find graphics queue family
    uint32_t graphicsQueueFamily = UINT32_MAX;
    auto queueFamilies = physicalDevice.getQueueFamilyProperties();
    for (uint32_t i = 0; i < queueFamilies.size(); ++i)
    {
        bool graphicsSupport = (queueFamilies[i].queueFlags & vk::QueueFlagBits::eGraphics) == vk::QueueFlagBits::eGraphics;
        bool presentSupport = physicalDevice.getSurfaceSupportKHR(i, surface);

        if (graphicsSupport && presentSupport)
        {
            graphicsQueueFamily = i;
            break;
        }
    }
    if (graphicsQueueFamily == UINT32_MAX)
    {
        std::cout << "No suitable graphics queue!\n";
        return -1;
    }

    // Create logical device
    float queuePriority = 1.0f;
    vk::DeviceQueueCreateInfo queueCreateInfo({}, graphicsQueueFamily, 1, &queuePriority);
    const char* deviceExtensions[] = {
        VK_KHR_SWAPCHAIN_EXTENSION_NAME,
        VK_KHR_SYNCHRONIZATION_2_EXTENSION_NAME,
        VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME
    };

    vk::PhysicalDeviceSynchronization2Features sync2Features{};
    sync2Features.synchronization2 = VK_TRUE;

    vk::PhysicalDeviceDynamicRenderingFeatures dynamicRenderingFeatures{};
    dynamicRenderingFeatures.dynamicRendering = VK_TRUE;
    dynamicRenderingFeatures.pNext = &sync2Features;

    vk::DeviceCreateInfo deviceCreateInfo{};
    deviceCreateInfo.pNext = &dynamicRenderingFeatures;
    deviceCreateInfo.queueCreateInfoCount = 1;
    deviceCreateInfo.pQueueCreateInfos = &queueCreateInfo;
    deviceCreateInfo.enabledExtensionCount = 3;
    deviceCreateInfo.ppEnabledExtensionNames = deviceExtensions;

    vk::Device device = physicalDevice.createDevice(deviceCreateInfo);
    VULKAN_HPP_DEFAULT_DISPATCHER.init(device);

    vk::Queue graphicsQueue = device.getQueue(graphicsQueueFamily, 0);

    // NVRHI wrapper
    nvrhi::vulkan::DeviceDesc nvrhiDesc;
    nvrhiDesc.instance = instance;
    nvrhiDesc.physicalDevice = physicalDevice;
    nvrhiDesc.device = device;
    nvrhiDesc.graphicsQueue = graphicsQueue;
    nvrhiDesc.graphicsQueueIndex = graphicsQueueFamily;
    nvrhiDesc.deviceExtensions = deviceExtensions;
    nvrhiDesc.numDeviceExtensions = 3;

    nvrhi::DeviceHandle nvrhiDevice = nvrhi::vulkan::createDevice(nvrhiDesc);

    // Get surface capabilities for swapchain creation
    auto surfaceCapabilities = physicalDevice.getSurfaceCapabilitiesKHR(surface);
    auto surfaceFormats = physicalDevice.getSurfaceFormatsKHR(surface);

    // Choose surface format
    vk::SurfaceFormatKHR surfaceFormat = surfaceFormats[0];
    for (const auto& format : surfaceFormats)
    {
        if (format.format == vk::Format::eB8G8R8A8Unorm && format.colorSpace == vk::ColorSpaceKHR::eSrgbNonlinear)
        {
            surfaceFormat = format;
            break;
        }
    }

    vk::PresentModeKHR presentMode = vk::PresentModeKHR::eFifo;

    int width, height;
    glfwGetFramebufferSize(window, &width, &height);
    // Wait until get a valid framebuffer size
    while (width == 0 || height == 0)
    {
        glfwWaitEvents();
        glfwGetFramebufferSize(window, &width, &height);
    }

    // Choose extent
    vk::Extent2D extent;

    if (surfaceCapabilities.currentExtent.width != UINT32_MAX)
    {
        extent = surfaceCapabilities.currentExtent;
    }
    else
    {
        extent.width = std::clamp(
            static_cast<uint32_t>(width),
            surfaceCapabilities.minImageExtent.width,
            surfaceCapabilities.maxImageExtent.width
        );

        extent.height = std::clamp(
            static_cast<uint32_t>(height),
            surfaceCapabilities.minImageExtent.height,
            surfaceCapabilities.maxImageExtent.height
        );
    }

    // Choose image count
    uint32_t imageCount = surfaceCapabilities.minImageCount + 1; // target triple buffering
    if (surfaceCapabilities.maxImageCount > 0 &&
        imageCount > surfaceCapabilities.maxImageCount)
    {
        imageCount = surfaceCapabilities.maxImageCount;
    }

    // Validate image usage
    if (!(surfaceCapabilities.supportedUsageFlags &
        vk::ImageUsageFlagBits::eColorAttachment))
    {
        std::cerr << "Color attachment usage is not supported!\n";
        return -1;
    }

    // Create swapchain
    vk::SwapchainCreateInfoKHR swapchainInfo{};
    swapchainInfo.surface = surface;
    swapchainInfo.minImageCount = imageCount;
    swapchainInfo.imageFormat = surfaceFormat.format;
    swapchainInfo.imageColorSpace = surfaceFormat.colorSpace;
    swapchainInfo.imageExtent = extent;
    swapchainInfo.imageArrayLayers = 1;
    swapchainInfo.imageUsage = vk::ImageUsageFlagBits::eColorAttachment;
    swapchainInfo.preTransform = surfaceCapabilities.currentTransform;
    swapchainInfo.clipped = VK_TRUE;

    vk::SwapchainKHR swapchain = device.createSwapchainKHR(swapchainInfo);

    std::vector<vk::Image> swapchainImages = device.getSwapchainImagesKHR(swapchain);

    // NVRHI wrapping for swapchain images
    std::vector<nvrhi::TextureHandle> swapchainTextures(swapchainImages.size());
    std::vector<nvrhi::FramebufferHandle> swapchainFramebuffers(swapchainImages.size());

    for (size_t i = 0; i < swapchainImages.size(); i++)
    {
        nvrhi::TextureDesc texDesc;
        texDesc.width = extent.width;
        texDesc.height = extent.height;
        texDesc.format = nvrhi::Format::BGRA8_UNORM;
        texDesc.initialState = nvrhi::ResourceStates::Present;
        texDesc.keepInitialState = true;
        texDesc.isRenderTarget = true;

        swapchainTextures[i] = nvrhiDevice->createHandleForNativeTexture(nvrhi::ObjectTypes::VK_Image,
            nvrhi::Object(static_cast<VkImage>(swapchainImages[i])),texDesc);

        nvrhi::FramebufferDesc fbDesc; 
        fbDesc.addColorAttachment(swapchainTextures[i]);
        swapchainFramebuffers[i] = nvrhiDevice->createFramebuffer(fbDesc);
    }


    // Create shaders
    std::filesystem::path shaderDir = GetExecutableDir() / "Shaders";

    auto vsBinary = ReadFile((shaderDir / "triangle.vert.spv").string());
    auto fsBinary = ReadFile((shaderDir / "triangle.frag.spv").string());

    nvrhi::ShaderDesc vsDesc;
    vsDesc.shaderType = nvrhi::ShaderType::Vertex;
    nvrhi::ShaderHandle vertexShader = nvrhiDevice->createShader(vsDesc, vsBinary.data(), vsBinary.size());
    nvrhi::ShaderDesc fsDesc;
    fsDesc.shaderType = nvrhi::ShaderType::Pixel;
    nvrhi::ShaderHandle fragmentShader = nvrhiDevice->createShader(fsDesc, fsBinary.data(), fsBinary.size());

    // Create graphics pipeline
    nvrhi::GraphicsPipelineDesc pipelineDesc;
    pipelineDesc.VS = vertexShader;
    pipelineDesc.PS = fragmentShader;
    pipelineDesc.primType = nvrhi::PrimitiveType::TriangleList;
    pipelineDesc.renderState.rasterState.cullMode = nvrhi::RasterCullMode::None;
    pipelineDesc.renderState.depthStencilState.depthTestEnable = false;
    nvrhi::GraphicsPipelineHandle graphicsPipeline = nvrhiDevice->createGraphicsPipeline(pipelineDesc, swapchainFramebuffers[0]);

    // Create command list
    nvrhi::CommandListHandle commandList = nvrhiDevice->createCommandList();
    vk::Semaphore imageAvailableSemaphore = device.createSemaphore({});
    vk::Semaphore renderFinishedSemaphore = device.createSemaphore({});

    glm::vec3 test(5.0, 2.0, 3.0);

    // Render Loop
    while (!glfwWindowShouldClose(window))
    {
        glfwPollEvents();

        uint32_t imageIndex = 0;
        vk::Result acquireRes = device.acquireNextImageKHR(swapchain, UINT64_MAX, imageAvailableSemaphore, nullptr, &imageIndex);
        if (acquireRes != vk::Result::eSuccess && acquireRes != vk::Result::eSuboptimalKHR)
            break;

        commandList->open();

        nvrhi::utils::ClearColorAttachment(commandList, swapchainFramebuffers[imageIndex], 0, nvrhi::Color(0.1f, 0.1f, 0.1f, 1.0f));

        nvrhi::GraphicsState state;
        state.pipeline = graphicsPipeline;
        state.framebuffer = swapchainFramebuffers[imageIndex];
        state.viewport.addViewportAndScissorRect(nvrhi::Viewport(static_cast<float>(extent.width), static_cast<float>(extent.height)));

        commandList->setGraphicsState(state);

        nvrhi::DrawArguments drawArgs;
        drawArgs.vertexCount = 3;
        commandList->draw(drawArgs);
        commandList->close();

        nvrhi::vulkan::IDevice* vkNvrhiDevice = static_cast<nvrhi::vulkan::IDevice*>(nvrhiDevice.Get());
        vkNvrhiDevice->queueWaitForSemaphore(nvrhi::CommandQueue::Graphics, imageAvailableSemaphore, 0);
        vkNvrhiDevice->queueSignalSemaphore(nvrhi::CommandQueue::Graphics, renderFinishedSemaphore, 0);

        nvrhiDevice->executeCommandList(commandList);

        vk::PresentInfoKHR presentInfo{};
        presentInfo.waitSemaphoreCount = 1;
        presentInfo.pWaitSemaphores = &renderFinishedSemaphore;
        presentInfo.swapchainCount = 1;
        presentInfo.pSwapchains = &swapchain;
        presentInfo.pImageIndices = &imageIndex;

        (void)graphicsQueue.presentKHR(presentInfo);
        nvrhiDevice->waitForIdle();
    }

    // Cleanup
    device.waitIdle();

    device.destroySemaphore(renderFinishedSemaphore);
    device.destroySemaphore(imageAvailableSemaphore);

    commandList = nullptr;
    graphicsPipeline = nullptr;
    fragmentShader = nullptr;
    vertexShader = nullptr;

    swapchainFramebuffers.clear();
    swapchainTextures.clear();
    nvrhiDevice = nullptr;

    device.destroySwapchainKHR(swapchain);
    instance.destroySurfaceKHR(surface);

    device.destroy();
    instance.destroy();

    glfwDestroyWindow(window);
    glfwTerminate();
}