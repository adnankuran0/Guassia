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



struct Vertex
{
    glm::vec3 pos;
    glm::vec4 color; // rgba
    float radius;
};

struct PushConstant
{
    glm::mat4 mvp;
    glm::vec2 projScale;
    float radiusScale = 1.0f;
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
    std::vector<Vertex> pointVertices;
    pointVertices.reserve(gaussians.size());
    for (const auto& g : gaussians)
    {
        pointVertices.push_back({
            glm::vec3(g.pos[0], g.pos[1], g.pos[2]),
            glm::vec4(g.color[0], g.color[1], g.color[2], g.opacity),
            3.0f * std::max({ g.scale[0], g.scale[1], g.scale[2] })
            });
    }

    auto device = context.GetDevice();
    auto nvrhiDevice = context.GetNVRHIDevice();

    // Create shaders
    std::filesystem::path shaderDir = gs::utils::GetExecutableDir() / "Shaders";
    nvrhi::ShaderHandle vertexShader = gs::utils::LoadShader(nvrhiDevice, shaderDir / "cube.vert.spv", nvrhi::ShaderType::Vertex);
    nvrhi::ShaderHandle fragmentShader = gs::utils::LoadShader(nvrhiDevice, shaderDir / "cube.frag.spv", nvrhi::ShaderType::Pixel);
     
    // Input data layout
    nvrhi::VertexAttributeDesc attrs[] = {
    nvrhi::VertexAttributeDesc().setName("POSITION")
        .setFormat(nvrhi::Format::RGB32_FLOAT)
        .setOffset(offsetof(Vertex, pos))
        .setElementStride(sizeof(Vertex))
        .setIsInstanced(true),

    nvrhi::VertexAttributeDesc().setName("COLOR")
        .setFormat(nvrhi::Format::RGBA32_FLOAT)
        .setOffset(offsetof(Vertex, color))
        .setElementStride(sizeof(Vertex))
        .setIsInstanced(true),

    nvrhi::VertexAttributeDesc().setName("RADIUS")
        .setFormat(nvrhi::Format::R32_FLOAT)
        .setOffset(offsetof(Vertex, radius))
        .setElementStride(sizeof(Vertex))
        .setIsInstanced(true)
    };

    nvrhi::InputLayoutHandle inputLayout = nvrhiDevice->createInputLayout(attrs, 3, vertexShader);

    PushConstant pc;

    nvrhi::BindingLayoutDesc layoutDesc;
    layoutDesc.visibility = nvrhi::ShaderType::Vertex;
    layoutDesc.addItem(nvrhi::BindingLayoutItem::PushConstants(0, sizeof(PushConstant)));
    nvrhi::BindingLayoutHandle bindingLayout = nvrhiDevice->createBindingLayout(layoutDesc);

    nvrhi::BindingSetDesc setDesc;
    setDesc.addItem(nvrhi::BindingSetItem::PushConstants(0, sizeof(PushConstant)));
    nvrhi::BindingSetHandle bindingSet = nvrhiDevice->createBindingSet(setDesc, bindingLayout);

    // Create graphics pipeline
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

    // Create buffers
    nvrhi::BufferDesc vbDesc;
    vbDesc.byteSize = pointVertices.size() * sizeof(Vertex);
    vbDesc.isVertexBuffer = true;
    vbDesc.initialState = nvrhi::ResourceStates::VertexBuffer;
    vbDesc.keepInitialState = true;
    nvrhi::BufferHandle vertexBuffer = nvrhiDevice->createBuffer(vbDesc);

    // Set buffers
    {
        nvrhi::CommandListHandle uploadCmd = nvrhiDevice->createCommandList();
        uploadCmd->open();
        uploadCmd->writeBuffer(vertexBuffer, pointVertices.data(), vbDesc.byteSize);
        uploadCmd->close();
        nvrhiDevice->executeCommandList(uploadCmd);
        nvrhiDevice->waitForIdle();
    }

    float lastTime = (float)glfwGetTime();

    std::vector<Vertex> sortedVertices(pointVertices.size());
    std::vector<uint32_t> order(pointVertices.size());
    std::vector<float> depths(pointVertices.size());
    std::iota(order.begin(), order.end(), 0);

    // Render Loop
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
        nvrhi::utils::ClearColorAttachment(cmd, currentFB, 0, nvrhi::Color(0.1f, 0.1f, 0.1f, 1.0f));
        nvrhi::utils::ClearDepthStencilAttachment(cmd, currentFB, 1.0f, 0);

        nvrhi::GraphicsState state;
        state.pipeline = graphicsPipeline;
        state.framebuffer = currentFB;
        state.addBindingSet(bindingSet);
        state.addVertexBuffer(nvrhi::VertexBufferBinding()
            .setBuffer(vertexBuffer)
            .setOffset(0)
            .setSlot(0));
        
        auto extent = swapchain.GetExtent();
        state.viewport.addViewportAndScissorRect(nvrhi::Viewport(static_cast<float>(extent.width), static_cast<float>(extent.height)));
        cmd->setGraphicsState(state);

        static float speed = 1.0f;
        static float scale = 1.0f;
        static float radiusMul = 1.0f;

        ImGui::SliderFloat("Model Rotation Speed", &speed, 0.0f, 10.0f);
        ImGui::SliderFloat("Model Scale", &scale, 0.01f, 20.0f);
        ImGui::SliderFloat("Radius", &radiusMul, 0.1f, 5.0f);


        // MVP
        float t = (float)glfwGetTime();
        glm::mat4 model = glm::rotate(glm::mat4(1.0f), t * speed, glm::vec3(0.0f, 1.0f, 0.0f));
        model = glm::scale(model, glm::vec3(scale));

        // depth sort
        glm::mat4 modelView = camera.View() * model;
        glm::vec3 row2 = glm::vec3(modelView[0][2], modelView[1][2], modelView[2][2]);
        float tz = modelView[3][2];

        for (size_t i = 0; i < pointVertices.size(); ++i)
            depths[i] = glm::dot(row2, pointVertices[i].pos) + tz;

        std::sort(order.begin(), order.end(),
            [&](uint32_t a, uint32_t b) { return depths[a] < depths[b]; });

        for (size_t i = 0; i < order.size(); ++i)
            sortedVertices[i] = pointVertices[order[i]];

        cmd->writeBuffer(vertexBuffer, sortedVertices.data(), vbDesc.byteSize);

        float aspect = (float)extent.width / (float)extent.height;
        glm::mat4 proj = camera.Proj(aspect);
        pc.mvp = proj * camera.View() * model;
        pc.projScale = glm::vec2(proj[0][0], proj[1][1]);
        pc.radiusScale = radiusMul * scale;
        cmd->setPushConstants(&pc, sizeof(PushConstant));

        nvrhi::DrawArguments drawArgs;
        drawArgs.vertexCount = 4;
        drawArgs.instanceCount = static_cast<uint32_t>(pointVertices.size());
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