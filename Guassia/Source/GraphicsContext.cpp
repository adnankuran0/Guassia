#include "GraphicsContext.h"
#include "Logger.h"
#include "Window.h"
#include "GLFW/glfw3.h"
#include <algorithm>
#include <cstring>
#include <sstream>
#include <stdexcept>
#include <vector>

VULKAN_HPP_DEFAULT_DISPATCH_LOADER_DYNAMIC_STORAGE

using namespace gs;

namespace {

const char* kRequiredDeviceExtensions[] = {
    VK_KHR_SWAPCHAIN_EXTENSION_NAME,
    VK_KHR_SYNCHRONIZATION_2_EXTENSION_NAME,
    VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME
};

uint64_t ComputeDeviceLocalVRAM(vk::PhysicalDevice pd)
{
    uint64_t total = 0;
    const auto memProps = pd.getMemoryProperties();
    for (uint32_t i = 0; i < memProps.memoryHeapCount; ++i)
    {
        if ((memProps.memoryHeaps[i].flags & vk::MemoryHeapFlagBits::eDeviceLocal) == vk::MemoryHeapFlagBits::eDeviceLocal)
            total += memProps.memoryHeaps[i].size;
    }
    return total;
}

bool HasRequiredExtensions(vk::PhysicalDevice pd)
{
    const auto exts = pd.enumerateDeviceExtensionProperties();
    for (const char* req : kRequiredDeviceExtensions)
    {
        bool found = false;
        for (const auto& ext : exts)
        {
            if (std::strcmp(ext.extensionName, req) == 0)
            {
                found = true;
                break;
            }
        }
        if (!found)
            return false;
    }
    return true;
}

uint32_t FindGraphicsPresentQueue(vk::PhysicalDevice pd, vk::SurfaceKHR surface)
{
    const auto queueFamilies = pd.getQueueFamilyProperties();
    for (uint32_t i = 0; i < static_cast<uint32_t>(queueFamilies.size()); ++i)
    {
        const bool graphicsSupport = (queueFamilies[i].queueFlags & vk::QueueFlagBits::eGraphics) == vk::QueueFlagBits::eGraphics;
        const bool presentSupport = pd.getSurfaceSupportKHR(i, surface);
        if (graphicsSupport && presentSupport)
            return i;
    }
    return UINT32_MAX;
}

} // namespace

GraphicsContext::GraphicsContext(Window& window) : m_Window(window)
{
    auto vkGetInstanceProcAddr = m_DynamicLoader.getProcAddress<PFN_vkGetInstanceProcAddr>("vkGetInstanceProcAddr");
    if (!vkGetInstanceProcAddr)
        throw std::runtime_error("Vulkan runtime (vulkan-1.dll) not found. Please install or update your GPU drivers.");
    VULKAN_HPP_DEFAULT_DISPATCHER.init(vkGetInstanceProcAddr);

    uint32_t glfwExtCount = 0;
    const char** glfwExts = glfwGetRequiredInstanceExtensions(&glfwExtCount);
    if (!glfwExts || glfwExtCount == 0)
        throw std::runtime_error("GLFW could not find required Vulkan surface extensions.");

    vk::ApplicationInfo appInfo("Guassia", VK_MAKE_VERSION(1, 0, 0), "GuassiaEngine", VK_MAKE_VERSION(1, 0, 0), VK_API_VERSION_1_3);
    vk::InstanceCreateInfo instanceInfo({}, &appInfo, 0, nullptr, glfwExtCount, glfwExts);
    try
    {
        m_Instance = vk::createInstance(instanceInfo);
    }
    catch (const std::exception& e)
    {
        throw std::runtime_error(std::string("Failed to initialize Vulkan 1.3. Please update your GPU drivers.\nDetails: ") + e.what());
    }
    VULKAN_HPP_DEFAULT_DISPATCHER.init(m_Instance);

    VkSurfaceKHR rawSurface = VK_NULL_HANDLE;
    if (glfwCreateWindowSurface(m_Instance, window.GetHandle(), nullptr, &rawSurface) != VK_SUCCESS)
        throw std::runtime_error("Failed to create Vulkan window surface.");
    m_Surface = rawSurface;

    const auto physicalDevices = m_Instance.enumeratePhysicalDevices();
    if (physicalDevices.empty())
        throw std::runtime_error("No Vulkan-compatible GPU found on this system.");

    int64_t bestScore = -1;
    vk::PhysicalDevice bestDevice;
    uint32_t bestQueueFamily = UINT32_MAX;

    for (const auto& pd : physicalDevices)
    {
        const auto props = pd.getProperties();
        if (props.apiVersion < VK_API_VERSION_1_3)
        {
            GS_LOG_WARN(std::string("Skipping GPU (requires Vulkan 1.3+): ") + props.deviceName.data());
            continue;
        }
        if (!HasRequiredExtensions(pd))
        {
            GS_LOG_WARN(std::string("Skipping GPU (missing required extensions): ") + props.deviceName.data());
            continue;
        }
        const uint32_t qIdx = FindGraphicsPresentQueue(pd, m_Surface);
        if (qIdx == UINT32_MAX)
            continue;

        int64_t score = 0;
        if (props.deviceType == vk::PhysicalDeviceType::eDiscreteGpu)
            score += 10000;
        else if (props.deviceType == vk::PhysicalDeviceType::eIntegratedGpu)
            score += 1000;
        else if (props.deviceType == vk::PhysicalDeviceType::eVirtualGpu)
            score += 500;

        const uint64_t vramMB = ComputeDeviceLocalVRAM(pd) / (1024ULL * 1024ULL);
        score += static_cast<int64_t>(std::min<uint64_t>(vramMB, 999999ULL));

        if (score > bestScore)
        {
            bestScore = score;
            bestDevice = pd;
            bestQueueFamily = qIdx;
        }
    }

    if (!bestDevice || bestQueueFamily == UINT32_MAX)
        throw std::runtime_error("No compatible Vulkan 1.3 GPU with required features (Dynamic Rendering & Synchronization2) was found. Please update your GPU drivers.");

    m_PhysicalDevice = bestDevice;
    m_GraphicsQueueFamily = bestQueueFamily;

    const auto props = m_PhysicalDevice.getProperties();
    m_DeviceName = props.deviceName.data();
    m_DeviceLocalVRAMBytes = ComputeDeviceLocalVRAM(m_PhysicalDevice);

    std::ostringstream verStream;
    verStream << VK_VERSION_MAJOR(props.apiVersion) << "."
              << VK_VERSION_MINOR(props.apiVersion) << "."
              << VK_VERSION_PATCH(props.apiVersion);
    m_VulkanApiVersionStr = verStream.str();

    std::ostringstream gpuLog;
    gpuLog << "Selected GPU: " << m_DeviceName
           << " | Vulkan " << m_VulkanApiVersionStr
           << " | VRAM: " << (m_DeviceLocalVRAMBytes / (1024ULL * 1024ULL)) << " MB";
    GS_LOG_INFO(gpuLog.str());

    float queuePriority = 1.0f;
    vk::DeviceQueueCreateInfo queueCreateInfo({}, m_GraphicsQueueFamily, 1, &queuePriority);

    vk::PhysicalDeviceSynchronization2Features sync2Features{};
    sync2Features.synchronization2 = VK_TRUE;

    vk::PhysicalDeviceDynamicRenderingFeatures dynamicRenderingFeatures{};
    dynamicRenderingFeatures.dynamicRendering = VK_TRUE;
    dynamicRenderingFeatures.pNext = &sync2Features;

    vk::DeviceCreateInfo deviceCreateInfo{};
    deviceCreateInfo.pNext = &dynamicRenderingFeatures;
    deviceCreateInfo.queueCreateInfoCount = 1;
    deviceCreateInfo.pQueueCreateInfos = &queueCreateInfo;
    deviceCreateInfo.enabledExtensionCount = static_cast<uint32_t>(std::size(kRequiredDeviceExtensions));
    deviceCreateInfo.ppEnabledExtensionNames = kRequiredDeviceExtensions;

    m_Device = m_PhysicalDevice.createDevice(deviceCreateInfo);
    VULKAN_HPP_DEFAULT_DISPATCHER.init(m_Device);

    m_GraphicsQueue = m_Device.getQueue(m_GraphicsQueueFamily, 0);

    nvrhi::vulkan::DeviceDesc nvrhiDesc;
    nvrhiDesc.instance = m_Instance;
    nvrhiDesc.physicalDevice = m_PhysicalDevice;
    nvrhiDesc.device = m_Device;
    nvrhiDesc.graphicsQueue = m_GraphicsQueue;
    nvrhiDesc.graphicsQueueIndex = m_GraphicsQueueFamily;
    nvrhiDesc.deviceExtensions = kRequiredDeviceExtensions;
    nvrhiDesc.numDeviceExtensions = std::size(kRequiredDeviceExtensions);

    m_NvrhiDevice = nvrhi::vulkan::createDevice(nvrhiDesc);
    if (!m_NvrhiDevice)
        throw std::runtime_error("Failed to create NVRHI Vulkan device.");
}

GraphicsContext::~GraphicsContext()
{
    if (m_Device)
        m_Device.waitIdle();

    m_NvrhiDevice = nullptr;

    if (m_Device)
        m_Device.destroy();

    if (m_Instance && m_Surface)
        m_Instance.destroySurfaceKHR(m_Surface);

    if (m_Instance)
        m_Instance.destroy();
}
