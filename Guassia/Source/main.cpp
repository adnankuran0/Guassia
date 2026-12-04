#include <vulkan/vulkan.hpp>
#include "nvrhi/vulkan.h"
#include "nvrhi/utils.h"

#include <iostream>
#include <vector>
#include <algorithm>
#include <numeric>

#include "Utils.h"
#include "Window.h"
#include "GraphicsContext.h"
#include "Swapchain.h"
#include "Renderer.h"
#include "ImGuiRenderer.h"
#include "Camera.h"
#include "CameraController.h"
#include "PLYLoader.h"

#include "glm/glm.hpp"
#include "glm/gtc/matrix_transform.hpp"

struct PushConstant
{
    glm::mat4 modelView;
    glm::vec4 proj;
    glm::vec2 viewport;
    float scaleMod = 1.0f;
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

    auto gaussians = plyLoader.LoadGaussianData(plyFilePath);

    auto device = context.GetDevice();
    auto nvrhiDevice = context.GetNVRHIDevice();

    std::filesystem::path shaderDir = gs::utils::GetExecutableDir() / "Shaders";
    nvrhi::ShaderHandle vertexShader = gs::utils::LoadShader(nvrhiDevice, shaderDir / "cube.vert.spv", nvrhi::ShaderType::Vertex);
    nvrhi::ShaderHandle fragmentShader = gs::utils::LoadShader(nvrhiDevice, shaderDir / "cube.frag.spv", nvrhi::ShaderType::Pixel);
     
    nvrhi::VertexAttributeDesc attrs[] = {
        nvrhi::VertexAttributeDesc().setName("POSITION")
            .setFormat(nvrhi::Format::RGB32_FLOAT)
            .setOffset(offsetof(gs::Gaussian, pos))
            .setElementStride(sizeof(gs::Gaussian))
            .setIsInstanced(true),

        nvrhi::VertexAttributeDesc().setName("SCALE")
            .setFormat(nvrhi::Format::RGB32_FLOAT)
            .setOffset(offsetof(gs::Gaussian, scale))
            .setElementStride(sizeof(gs::Gaussian))
            .setIsInstanced(true),

        nvrhi::VertexAttributeDesc().setName("ROTATION")
            .setFormat(nvrhi::Format::RGBA32_FLOAT)
            .setOffset(offsetof(gs::Gaussian, rot))
            .setElementStride(sizeof(gs::Gaussian))
            .setIsInstanced(true),

        nvrhi::VertexAttributeDesc().setName("COLOR")
            .setFormat(nvrhi::Format::RGB32_FLOAT)
            .setOffset(offsetof(gs::Gaussian, color))
            .setElementStride(sizeof(gs::Gaussian))
            .setIsInstanced(true),

        nvrhi::VertexAttributeDesc().setName("OPACITY")
            .setFormat(nvrhi::Format::R32_FLOAT)
            .setOffset(offsetof(gs::Gaussian, opacity))
            .setElementStride(sizeof(gs::Gaussian))
            .setIsInstanced(true)
    };

    nvrhi::InputLayoutHandle inputLayout = nvrhiDevice->createInputLayout(attrs, 5, vertexShader);

    PushConstant pc;

    nvrhi::BindingLayoutDesc layoutDesc;
    layoutDesc.visibility = nvrhi::ShaderType::Vertex;
    layoutDesc.addItem(nvrhi::BindingLayoutItem::PushConstants(0, sizeof(PushConstant)));
    nvrhi::BindingLayoutHandle bindingLayout = nvrhiDevice->createBindingLayout(layoutDesc);

    nvrhi::BindingSetDesc setDesc;
    setDesc.addItem(nvrhi::BindingSetItem::PushConstants(0, sizeof(PushConstant)));
    nvrhi::BindingSetHandle bindingSet = nvrhiDevice->createBindingSet(setDesc, bindingLayout);

    nvrhi::GraphicsPipelineDesc pipelineDesc;
    pipelineDesc.VS = vertexShader;
    pipelineDesc.PS = fragmentShader;
    pipelineDesc.inputLayout = inputLayout;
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

    nvrhi::BufferDesc vbDesc;
    vbDesc.byteSize = gaussians.size() * sizeof(gs::Gaussian);
    vbDesc.isVertexBuffer = true;
    vbDesc.initialState = nvrhi::ResourceStates::VertexBuffer;
    vbDesc.keepInitialState = true;
    nvrhi::BufferHandle vertexBuffer = nvrhiDevice->createBuffer(vbDesc);

    {
        nvrhi::CommandListHandle uploadCmd = nvrhiDevice->createCommandList();
        uploadCmd->open();
        uploadCmd->writeBuffer(vertexBuffer, gaussians.data(), vbDesc.byteSize);
        uploadCmd->close();
        nvrhiDevice->executeCommandList(uploadCmd);
        nvrhiDevice->waitForIdle();
    }

    float lastTime = (float)glfwGetTime();

    std::vector<gs::Gaussian> sortedGaussians(gaussians.size());
    std::vector<uint32_t> order(gaussians.size());
    std::vector<float> depths(gaussians.size());
    std::iota(order.begin(), order.end(), 0);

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
        nvrhi::utils::ClearColorAttachment(cmd, currentFB, 0, nvrhi::Color(0.0f, 0.0f, 0.0f, 1.0f));
        nvrhi::utils::ClearDepthStencilAttachment(cmd, currentFB, 1.0f, 0);

        static float speed = 1.0f;
        static float scale = 1.0f;
        static float gaussianScale = 1.0f;

        ImGui::Text("Gaussian count %zu", gaussians.size());
        ImGui::Text("FPS: %.1f (%.2f ms)", 1.0f / deltaTime, deltaTime * 1000.0f);
        ImGui::SliderFloat("Model Rotation Speed", &speed, 0.0f, 10.0f);
        ImGui::SliderFloat("Model Scale", &scale, 0.01f, 20.0f);
        ImGui::SliderFloat("Gaussian Scale", &gaussianScale, 0.1f, 5.0f);

        float t = (float)glfwGetTime();
        glm::mat4 model = glm::rotate(glm::mat4(1.0f), t * speed, glm::vec3(0.0f, 1.0f, 0.0f));
        model = glm::scale(model, glm::vec3(scale));

        auto extent = swapchain.GetExtent();
        float aspect = (float)extent.width / (float)extent.height;
        glm::mat4 modelView = camera.View() * model;
        glm::mat4 proj = camera.Proj(aspect);

        pc.modelView = modelView;
        pc.proj = glm::vec4(proj[0][0], proj[1][1], proj[2][2], proj[3][2]);
        pc.viewport = glm::vec2(static_cast<float>(extent.width), static_cast<float>(extent.height));
        pc.scaleMod = gaussianScale;

        glm::vec3 row2 = glm::vec3(modelView[0][2], modelView[1][2], modelView[2][2]);
        float tz = modelView[3][2];

        for (size_t i = 0; i < gaussians.size(); ++i)
        {
            const float* p = gaussians[i].pos;
            depths[i] = row2.x * p[0] + row2.y * p[1] + row2.z * p[2] + tz;
        }

        std::sort(order.begin(), order.end(),
            [&](uint32_t a, uint32_t b) { return depths[a] < depths[b]; });

        for (size_t i = 0; i < order.size(); ++i)
            sortedGaussians[i] = gaussians[order[i]];

        nvrhi::GraphicsState state;
        state.pipeline = graphicsPipeline;
        state.framebuffer = currentFB;
        state.addBindingSet(bindingSet);
        state.addVertexBuffer(nvrhi::VertexBufferBinding()
            .setBuffer(vertexBuffer)
            .setOffset(0)
            .setSlot(0));
        
        state.viewport.addViewportAndScissorRect(nvrhi::Viewport(static_cast<float>(extent.width), static_cast<float>(extent.height)));
        cmd->writeBuffer(vertexBuffer, sortedGaussians.data(), vbDesc.byteSize);
        cmd->setGraphicsState(state);
        cmd->setPushConstants(&pc, sizeof(PushConstant));

        nvrhi::DrawArguments drawArgs;
        drawArgs.vertexCount = 4;
        drawArgs.instanceCount = static_cast<uint32_t>(gaussians.size());
        cmd->draw(drawArgs);

        imguiRenderer.Render(cmd, currentFB);

        renderer.EndFrame();
    }

    device.waitIdle();
    graphicsPipeline = nullptr;
    fragmentShader = nullptr;
    vertexShader = nullptr;
    vertexBuffer = nullptr;
    bindingSet = nullptr;
    bindingLayout = nullptr;
    inputLayout = nullptr;
}
