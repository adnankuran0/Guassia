#include <vulkan/vulkan.hpp>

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

#include "Window.h"
#include "GraphicsContext.h"
#include "Swapchain.h"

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
    gs::Window window(800,600,"Guassia");
    gs::GraphicsContext context(window);
    gs::Swapchain swapchain(context, window);

    auto device = context.GetDevice();
    auto nvrhiDevice = context.GetNVRHIDevice();

    // Create shaders
    std::filesystem::path shaderDir = GetExecutableDir() / "Shaders";

    auto vsBinary = ReadFile((shaderDir / "triangle.vert.spv").string());
    auto fsBinary = ReadFile((shaderDir / "triangle.frag.spv").string());

    nvrhi::ShaderDesc vsDesc;
    vsDesc.shaderType = nvrhi::ShaderType::Vertex;
    nvrhi::ShaderHandle vertexShader = context.GetNVRHIDevice()->createShader(vsDesc, vsBinary.data(), vsBinary.size());
    nvrhi::ShaderDesc fsDesc;
    fsDesc.shaderType = nvrhi::ShaderType::Pixel;
    nvrhi::ShaderHandle fragmentShader = context.GetNVRHIDevice()->createShader(fsDesc, fsBinary.data(), fsBinary.size());

    // Create graphics pipeline
    nvrhi::GraphicsPipelineDesc pipelineDesc;
    pipelineDesc.VS = vertexShader;
    pipelineDesc.PS = fragmentShader;
    pipelineDesc.primType = nvrhi::PrimitiveType::TriangleList;
    pipelineDesc.renderState.rasterState.cullMode = nvrhi::RasterCullMode::None;
    pipelineDesc.renderState.depthStencilState.depthTestEnable = false;
    nvrhi::GraphicsPipelineHandle graphicsPipeline = nvrhiDevice->createGraphicsPipeline(pipelineDesc, swapchain.GetFramebuffer(0));

    // Create command list
    nvrhi::CommandListHandle commandList = context.GetNVRHIDevice()->createCommandList();
    vk::Semaphore imageAvailableSemaphore = context.GetDevice().createSemaphore({});
    vk::Semaphore renderFinishedSemaphore = context.GetDevice().createSemaphore({});


    // Render Loop
    while (!window.ShouldClose())
    {
        glfwPollEvents();

        uint32_t imageIndex = 0;
        vk::Result acquireRes = device.acquireNextImageKHR(
            swapchain.GetHandle(), UINT64_MAX, imageAvailableSemaphore, nullptr, &imageIndex);
        if (acquireRes != vk::Result::eSuccess && acquireRes != vk::Result::eSuboptimalKHR)
            break;

        commandList->open();

        nvrhi::IFramebuffer* currentFB = swapchain.GetFramebuffer(imageIndex);
        nvrhi::utils::ClearColorAttachment(commandList, currentFB, 0, nvrhi::Color(0.1f, 0.1f, 0.1f, 1.0f));

        nvrhi::GraphicsState state;
        state.pipeline = graphicsPipeline;
        state.framebuffer = currentFB;
        auto extent = swapchain.GetExtent();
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

        vk::SwapchainKHR scHandle = swapchain.GetHandle();
        vk::PresentInfoKHR presentInfo{};
        presentInfo.waitSemaphoreCount = 1;
        presentInfo.pWaitSemaphores = &renderFinishedSemaphore;
        presentInfo.swapchainCount = 1;
        presentInfo.pSwapchains = &scHandle;
        presentInfo.pImageIndices = &imageIndex;

        (void)context.GetGraphicsQueue().presentKHR(presentInfo);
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
}