#include "GraphicsContext.h"

#include "GLFW/glfw3.h"
#include <iostream>
#include "Window.h"

VULKAN_HPP_DEFAULT_DISPATCH_LOADER_DYNAMIC_STORAGE

using namespace gs;

GraphicsContext::GraphicsContext(Window& window) : m_Window(window)
{

    // init dynamic dispatcher
    auto vkGetInstanceProcAddr = m_DynamicLoader.getProcAddress<PFN_vkGetInstanceProcAddr>("vkGetInstanceProcAddr");
    VULKAN_HPP_DEFAULT_DISPATCHER.init(vkGetInstanceProcAddr);

    // create vulkan instance
    uint32_t glfwExtCount = 0;
    const char** glfwExts = glfwGetRequiredInstanceExtensions(&glfwExtCount);

    vk::ApplicationInfo appInfo("Guassia", 1, "GuassiaEngine", 1, VK_API_VERSION_1_3);
    vk::InstanceCreateInfo instanceInfo({}, &appInfo, 0, nullptr, glfwExtCount, glfwExts);
    m_Instance = vk::createInstance(instanceInfo);
    VULKAN_HPP_DEFAULT_DISPATCHER.init(m_Instance);

    VkSurfaceKHR rawSurface;
    if (glfwCreateWindowSurface(m_Instance, window.GetHandle(), nullptr, &rawSurface) != VK_SUCCESS)
    {
        std::cout << "Failed to create surface!\n";
        return;
    }
    m_Surface = rawSurface;

    // Choose physical device
    auto physicalDevices = m_Instance.enumeratePhysicalDevices();
    if (physicalDevices.empty())
    {
        std::cerr << "Cant find GPU!" << std::endl;
        return;
    }
    m_PhysicalDevice = physicalDevices[0];
    std::cout << "GPU: " << m_PhysicalDevice.getProperties().deviceName << std::endl;

    auto queueFamilies = m_PhysicalDevice.getQueueFamilyProperties();
    for (uint32_t i = 0; i < queueFamilies.size(); ++i)
    {
        bool graphicsSupport = (queueFamilies[i].queueFlags & vk::QueueFlagBits::eGraphics) == vk::QueueFlagBits::eGraphics;
        bool presentSupport = m_PhysicalDevice.getSurfaceSupportKHR(i, m_Surface);

        if (graphicsSupport && presentSupport)
        {
            m_GraphicsQueueFamily = i;
            break;
        }
    }
    if (m_GraphicsQueueFamily == UINT32_MAX)
    {
        std::cout << "No suitable graphics queue!\n";
        return;
    }

    // Create logical device
    float queuePriority = 1.0f;
    vk::DeviceQueueCreateInfo queueCreateInfo({}, m_GraphicsQueueFamily, 1, &queuePriority);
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

    m_Device = m_PhysicalDevice.createDevice(deviceCreateInfo);
    VULKAN_HPP_DEFAULT_DISPATCHER.init(m_Device);

    m_GraphicsQueue = m_Device.getQueue(m_GraphicsQueueFamily, 0);

    // NVRHI wrapper
    nvrhi::vulkan::DeviceDesc nvrhiDesc;
    nvrhiDesc.instance = m_Instance;
    nvrhiDesc.physicalDevice = m_PhysicalDevice;
    nvrhiDesc.device = m_Device;
    nvrhiDesc.graphicsQueue = m_GraphicsQueue;
    nvrhiDesc.graphicsQueueIndex = m_GraphicsQueueFamily;
    nvrhiDesc.deviceExtensions = deviceExtensions;
    nvrhiDesc.numDeviceExtensions = 3;

    m_NvrhiDevice = nvrhi::vulkan::createDevice(nvrhiDesc);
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
