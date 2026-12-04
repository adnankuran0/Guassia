#include <vulkan/vulkan.hpp>
#include "nvrhi/vulkan.h"
#include "nvrhi/utils.h"

#include <iostream>
#include <vector>
#include <memory>
#include <algorithm>

#include "Utils.h"
#include "Window.h"
#include "GraphicsContext.h"
#include "Swapchain.h"
#include "Renderer.h"
#include "ImGuiRenderer.h"
#include "Camera.h"
#include "CameraController.h"
#include "PLYLoader.h"
#include "GPUSorter.h"

#include "glm/glm.hpp"
#include "glm/gtc/matrix_transform.hpp"

struct PushConstant
{
    glm::mat4 modelView;
    glm::vec4 proj;
    glm::vec4 camPos;
    glm::vec2 viewport;
    float scaleMod = 1.0f;
    int shDegree = 3;
};

int main(int argc, char* argv[])
{
    if (argc <= 1) 
    {
        std::cout << "Please specify a .ply file!\n";
        std::cin.get();
        return -1;
    }

    std::string plyFilePath = argv[1];

    gs::Window window(1280,720,"Guassia");
    gs::GraphicsContext context(window);
    gs::Swapchain swapchain(context, window);
    gs::Renderer renderer(context,swapchain);
    gs::ImGuiRenderer imguiRenderer(context, window);
    gs::Camera camera;
    gs::CameraController cameraController(camera,window);
    gs::PLYLoader plyLoader;

    auto scene = plyLoader.LoadGaussianData(plyFilePath);
    const auto& gaussians = scene.gaussians;
    const auto& shData = scene.sh;

    auto device = context.GetDevice();
    auto nvrhiDevice = context.GetNVRHIDevice();

    std::filesystem::path shaderDir = gs::utils::GetExecutableDir() / "Shaders";
    nvrhi::ShaderHandle vertexShader = gs::utils::LoadShader(nvrhiDevice, shaderDir / "cube.vert.spv", nvrhi::ShaderType::Vertex);
    nvrhi::ShaderHandle fragmentShader = gs::utils::LoadShader(nvrhiDevice, shaderDir / "cube.frag.spv", nvrhi::ShaderType::Pixel);

    nvrhi::BufferDesc gbDesc;
    gbDesc.byteSize = std::max<size_t>(1, gaussians.size()) * sizeof(gs::Gaussian);
    gbDesc.structStride = sizeof(gs::Gaussian);
    gbDesc.initialState = nvrhi::ResourceStates::ShaderResource;
    gbDesc.keepInitialState = true;
    nvrhi::BufferHandle gaussianBuffer = nvrhiDevice->createBuffer(gbDesc);

    nvrhi::BufferDesc shDesc;
    shDesc.byteSize = std::max<size_t>(1, shData.size()) * sizeof(gs::SHData);
    shDesc.structStride = sizeof(float);
    shDesc.initialState = nvrhi::ResourceStates::ShaderResource;
    shDesc.keepInitialState = true;
    nvrhi::BufferHandle shBuffer = nvrhiDevice->createBuffer(shDesc);

    if (!gaussians.empty())
    {
        nvrhi::CommandListHandle uploadCmd = nvrhiDevice->createCommandList();
        uploadCmd->open();
        uploadCmd->writeBuffer(gaussianBuffer, gaussians.data(), gaussians.size() * sizeof(gs::Gaussian));
        uploadCmd->writeBuffer(shBuffer, shData.data(), shData.size() * sizeof(gs::SHData));
        uploadCmd->close();
        nvrhiDevice->executeCommandList(uploadCmd);
        nvrhiDevice->waitForIdle();
    }

    auto gpuSorter = std::make_unique<gs::GPUSorter>(nvrhiDevice, gaussianBuffer, static_cast<uint32_t>(gaussians.size()));

    PushConstant pc;

    nvrhi::BindingLayoutDesc layoutDesc;
    layoutDesc.visibility = nvrhi::ShaderType::Vertex;
    layoutDesc.bindingOffsets = nvrhi::VulkanBindingOffsets()
        .setShaderResourceOffset(0)
        .setSamplerOffset(0)
        .setConstantBufferOffset(0)
        .setUnorderedAccessViewOffset(0);
    layoutDesc.addItem(nvrhi::BindingLayoutItem::PushConstants(0, sizeof(PushConstant)));
    layoutDesc.addItem(nvrhi::BindingLayoutItem::StructuredBuffer_SRV(0));
    layoutDesc.addItem(nvrhi::BindingLayoutItem::StructuredBuffer_SRV(1));
    layoutDesc.addItem(nvrhi::BindingLayoutItem::StructuredBuffer_SRV(2));
    nvrhi::BindingLayoutHandle bindingLayout = nvrhiDevice->createBindingLayout(layoutDesc);

    nvrhi::BindingSetDesc setDesc;
    setDesc.addItem(nvrhi::BindingSetItem::PushConstants(0, sizeof(PushConstant)));
    setDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_SRV(0, gaussianBuffer));
    setDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_SRV(1, gpuSorter->GetSortedIndicesBuffer()));
    setDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_SRV(2, shBuffer));
    nvrhi::BindingSetHandle bindingSet = nvrhiDevice->createBindingSet(setDesc, bindingLayout);

    nvrhi::GraphicsPipelineDesc pipelineDesc;
    pipelineDesc.VS = vertexShader;
    pipelineDesc.PS = fragmentShader;
    pipelineDesc.inputLayout = nullptr;
    pipelineDesc.primType = nvrhi::PrimitiveType::TriangleStrip;
    pipelineDesc.addBindingLayout(bindingLayout);
    pipelineDesc.renderState.rasterState.cullMode = nvrhi::RasterCullMode::None;
    pipelineDesc.renderState.rasterState.frontCounterClockwise = true;
    pipelineDesc.renderState.depthStencilState.depthTestEnable = true;
    pipelineDesc.renderState.depthStencilState.depthWriteEnable = false;
    pipelineDesc.renderState.depthStencilState.depthFunc = nvrhi::ComparisonFunc::Less;

    auto& rt = pipelineDesc.renderState.blendState.targets[0];
    rt.blendEnable = true;
    rt.srcBlend = nvrhi::BlendFactor::SrcAlpha;
    rt.destBlend = nvrhi::BlendFactor::InvSrcAlpha;
    rt.blendOp = nvrhi::BlendOp::Add;
    rt.srcBlendAlpha = nvrhi::BlendFactor::One;
    rt.destBlendAlpha = nvrhi::BlendFactor::InvSrcAlpha;
    rt.blendOpAlpha = nvrhi::BlendOp::Add;

    nvrhi::GraphicsPipelineHandle graphicsPipeline = nvrhiDevice->createGraphicsPipeline(pipelineDesc, swapchain.GetFramebuffer(0)->getFramebufferInfo());

    float lastTime = (float)glfwGetTime();

    while (!window.ShouldClose())
    {
        float currentTime = (float)glfwGetTime();
        float deltaTime = currentTime - lastTime;
        lastTime = currentTime;

        glfwPollEvents();

        cameraController.OnUpdate(deltaTime);

        if (!renderer.BeginFrame(window))
            continue;
        imguiRenderer.BeginFrame();

        auto* cmd = renderer.GetCommandList();
        nvrhi::IFramebuffer* currentFB = renderer.GetCurrentFramebuffer();

        static float speed = 1.0f;
        static float scale = 1.0f;
        static float gaussianScale = 1.0f;
        static int shDegree = scene.shDegree;

        ImGui::Text("Gaussian count %zu", gaussians.size());
        ImGui::Text("FPS: %.1f (%.2f ms)", 1.0f / deltaTime, deltaTime * 1000.0f);
        ImGui::SliderFloat("Model Rotation Speed", &speed, 0.0f, 10.0f);
        ImGui::SliderFloat("Model Scale", &scale, 0.01f, 20.0f);
        ImGui::SliderFloat("Gaussian Scale", &gaussianScale, 0.1f, 5.0f);
        if (scene.shDegree > 0)
            ImGui::SliderInt("SH Degree", &shDegree, 0, scene.shDegree);

        float t = (float)glfwGetTime();
        glm::mat4 model = glm::rotate(glm::mat4(1.0f), t * speed, glm::vec3(0.0f, 1.0f, 0.0f));
        model = glm::scale(model, glm::vec3(scale));

        auto extent = swapchain.GetExtent();
        float aspect = (float)extent.width / (float)extent.height;
        glm::mat4 modelView = camera.View() * model;
        glm::mat4 proj = camera.Proj(aspect);
        glm::vec3 camPosLocal = glm::vec3(glm::inverse(model) * glm::vec4(camera.GetPosition(), 1.0f));

        pc.modelView = modelView;
        pc.proj = glm::vec4(proj[0][0], proj[1][1], proj[2][2], proj[3][2]);
        pc.camPos = glm::vec4(camPosLocal, 0.0f);
        pc.viewport = glm::vec2(static_cast<float>(extent.width), static_cast<float>(extent.height));
        pc.scaleMod = gaussianScale;
        pc.shDegree = shDegree;

        if (!gaussians.empty())
            gpuSorter->Sort(cmd, modelView);

        nvrhi::utils::ClearColorAttachment(cmd, currentFB, 0, nvrhi::Color(0.0f, 0.0f, 0.0f, 1.0f));
        nvrhi::utils::ClearDepthStencilAttachment(cmd, currentFB, 1.0f, 0);

        if (!gaussians.empty())
        {
            nvrhi::GraphicsState state;
            state.pipeline = graphicsPipeline;
            state.framebuffer = currentFB;
            state.addBindingSet(bindingSet);
            state.viewport.addViewportAndScissorRect(nvrhi::Viewport(static_cast<float>(extent.width), static_cast<float>(extent.height)));
            cmd->setGraphicsState(state);
            cmd->setPushConstants(&pc, sizeof(PushConstant));

            nvrhi::DrawArguments drawArgs;
            drawArgs.vertexCount = 4;
            drawArgs.instanceCount = static_cast<uint32_t>(gaussians.size());
            cmd->draw(drawArgs);
        }

        imguiRenderer.Render(cmd, currentFB);

        renderer.EndFrame();
    }

    device.waitIdle();
    gpuSorter.reset();
    graphicsPipeline = nullptr;
    fragmentShader = nullptr;
    vertexShader = nullptr;
    shBuffer = nullptr;
    gaussianBuffer = nullptr;
    bindingSet = nullptr;
    bindingLayout = nullptr;
}
