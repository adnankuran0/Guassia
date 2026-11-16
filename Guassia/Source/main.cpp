#include <vulkan/vulkan.hpp>
#define GLFW_INCLUDE_NONE
#include "GLFW/glfw3.h"
#include "nvrhi/vulkan.h"
#include <iostream>
#include <vector>

VULKAN_HPP_DEFAULT_DISPATCH_LOADER_DYNAMIC_STORAGE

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
    uint32_t graphicsQueueFamily = 0;
    auto queueFamilies = physicalDevice.getQueueFamilyProperties();
    for (uint32_t i = 0; i < queueFamilies.size(); ++i)
    {
        if (queueFamilies[i].queueFlags & vk::QueueFlagBits::eGraphics)
        {
            graphicsQueueFamily = i;
            break;
        }
    }

    // Create logical device
    float queuePriority = 1.0f;
    vk::DeviceQueueCreateInfo queueCreateInfo({}, graphicsQueueFamily, 1, &queuePriority);
    const char* deviceExtensions[] = { VK_KHR_SWAPCHAIN_EXTENSION_NAME };

    vk::DeviceCreateInfo deviceCreateInfo({}, 1, &queueCreateInfo, 0, nullptr, 1, deviceExtensions);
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
    nvrhiDesc.numDeviceExtensions = 1;

    nvrhi::DeviceHandle nvrhiDevice = nvrhi::vulkan::createDevice(nvrhiDesc);

    if (nvrhiDevice)
    {
        nvrhi::BufferDesc desc = nvrhi::BufferDesc().setByteSize(1024).setIsVertexBuffer(true);
        nvrhiDevice->createBuffer(desc);

        std::cout << "NVRHI is working!" << std::endl;
    }

    while (!glfwWindowShouldClose(window))
    {
        glfwPollEvents();
    }

    // Cleanup
    nvrhiDevice = nullptr;
    device.destroy();
    instance.destroy();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}