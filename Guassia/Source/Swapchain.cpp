#include "Swapchain.h"
#include "Window.h"
#include "GraphicsContext.h"
#include <iostream>

using namespace gs;

Swapchain::Swapchain(GraphicsContext& context, Window& window) : m_Context(context), m_Window(window)
{
    Create(nullptr);
}

Swapchain::~Swapchain()
{
    m_Context.GetDevice().waitIdle();
    DestroyResources();

    if (m_Swapchain)
        m_Context.GetDevice().destroySwapchainKHR(m_Swapchain);
}

void Swapchain::Recreate()
{
    auto device = m_Context.GetDevice();

    device.waitIdle();

    DestroyResources();

    vk::SwapchainKHR oldSwapchain = m_Swapchain;
    m_Swapchain = nullptr;

    Create(oldSwapchain);

    if (oldSwapchain)
        device.destroySwapchainKHR(oldSwapchain);

}

void Swapchain::Create(vk::SwapchainKHR oldSwapchain)
{
    int width, height;
    m_Window.GetFramebufferSize(&width, &height);
    // Wait if window minimized
    while ((width == 0 || height == 0) && !m_Window.ShouldClose())
    {
        glfwWaitEvents();
        m_Window.GetFramebufferSize(&width, &height);
    }

    auto surface = m_Context.GetSurface();
    auto device = m_Context.GetDevice();
    auto physicalDevice = m_Context.GetPhysicalDevice();
    auto nvrhiDevice = m_Context.GetNVRHIDevice();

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
    swapchainInfo.presentMode = vk::PresentModeKHR::eFifo;
    swapchainInfo.oldSwapchain = oldSwapchain;

    m_Swapchain = device.createSwapchainKHR(swapchainInfo);

    std::vector<vk::Image> swapchainImages = device.getSwapchainImagesKHR(m_Swapchain);

    // Create depth texture
    nvrhi::TextureDesc depthDesc;
    depthDesc.isRenderTarget = true;
    depthDesc.width = m_Extent.width;
    depthDesc.height = m_Extent.height;
    depthDesc.format = nvrhi::Format::D32;
    depthDesc.initialState = nvrhi::ResourceStates::DepthWrite;
    depthDesc.keepInitialState = true;
    depthDesc.setClearValue(nvrhi::Color(1.f)).setUseClearValue(true);
    m_DepthTexture = nvrhiDevice->createTexture(depthDesc);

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
        fbDesc.setDepthAttachment(m_DepthTexture);
        m_Framebuffers[i] = nvrhiDevice->createFramebuffer(fbDesc);
    }
}

void Swapchain::DestroyResources()
{
    m_Framebuffers.clear();
    m_Textures.clear();
    m_DepthTexture = nullptr;
    m_Context.GetNVRHIDevice()->runGarbageCollection();
}
