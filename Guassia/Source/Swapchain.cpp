#include "Swapchain.h"
#include "Window.h"
#include "GraphicsContext.h"
#include <iostream>

using namespace gs;

Swapchain::Swapchain(GraphicsContext& context, Window& window) : m_Context(context), m_Window(window)
{
    auto surface = context.GetSurface();
    auto device = context.GetDevice();
    auto physicalDevice = context.GetPhysicalDevice();
    auto nvrhiDevice = context.GetNVRHIDevice();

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
    window.GetFramebufferSize(&width, &height);
    // Wait until get a valid framebuffer size
    while (width == 0 || height == 0)
    {
        glfwWaitEvents();
        window.GetFramebufferSize(&width, &height);
    }

    if (surfaceCapabilities.currentExtent.width != UINT32_MAX)
    {
        m_Extent = surfaceCapabilities.currentExtent;
    }
    else
    {
        m_Extent.width = std::clamp(
            static_cast<uint32_t>(width),
            surfaceCapabilities.minImageExtent.width,
            surfaceCapabilities.maxImageExtent.width
        );

        m_Extent.height = std::clamp(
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
        return;
    }

    // Create swapchain
    vk::SwapchainCreateInfoKHR swapchainInfo{};
    swapchainInfo.surface = surface;
    swapchainInfo.minImageCount = imageCount;
    swapchainInfo.imageFormat = surfaceFormat.format;
    swapchainInfo.imageColorSpace = surfaceFormat.colorSpace;
    swapchainInfo.imageExtent = m_Extent;
    swapchainInfo.imageArrayLayers = 1;
    swapchainInfo.imageUsage = vk::ImageUsageFlagBits::eColorAttachment;
    swapchainInfo.preTransform = surfaceCapabilities.currentTransform;
    swapchainInfo.clipped = VK_TRUE;

    m_Swapchain = device.createSwapchainKHR(swapchainInfo);

    std::vector<vk::Image> swapchainImages = device.getSwapchainImagesKHR(m_Swapchain);

    // NVRHI wrapping for swapchain images
    m_Textures.resize(swapchainImages.size());
    m_Framebuffers.resize(swapchainImages.size());

    for (size_t i = 0; i < swapchainImages.size(); i++)
    {
        nvrhi::TextureDesc texDesc;
        texDesc.width = m_Extent.width;
        texDesc.height = m_Extent.height;
        texDesc.format = nvrhi::Format::BGRA8_UNORM;
        texDesc.initialState = nvrhi::ResourceStates::Present;
        texDesc.keepInitialState = true;
        texDesc.isRenderTarget = true;

        m_Textures[i] = nvrhiDevice->createHandleForNativeTexture(nvrhi::ObjectTypes::VK_Image,
            nvrhi::Object(static_cast<VkImage>(swapchainImages[i])), texDesc);

        nvrhi::FramebufferDesc fbDesc;
        fbDesc.addColorAttachment(m_Textures[i]);
        m_Framebuffers[i] = nvrhiDevice->createFramebuffer(fbDesc);
    }
}

Swapchain::~Swapchain()
{
    m_Context.GetDevice().waitIdle();
    m_Framebuffers.clear();
    m_Textures.clear();

    if (m_Swapchain)
        m_Context.GetDevice().destroySwapchainKHR(m_Swapchain);
}
