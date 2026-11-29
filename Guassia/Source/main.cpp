#include <vulkan/vulkan.hpp>
#include "nvrhi/vulkan.h"
#include "nvrhi/utils.h"

#include <iostream>
#include <vector>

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
    glm::vec3 color;
};

const Vertex vertices[] = {
    {{-0.5f,-0.5f, 0.5f}, {1,0,0}},
    {{ 0.5f,-0.5f, 0.5f}, {0,1,0}},
    {{ 0.5f, 0.5f, 0.5f}, {0,0,1}},
    {{-0.5f, 0.5f, 0.5f}, {1,1,0}},
    {{-0.5f,-0.5f,-0.5f}, {1,0,1}},
    {{ 0.5f,-0.5f,-0.5f}, {0,1,1}},
    {{ 0.5f, 0.5f,-0.5f}, {1,1,1}},
    {{-0.5f, 0.5f,-0.5f}, {0.3f,0.3f,0.3f}}
};

const uint16_t indices[] = {
    0,1,2, 2,3,0, // front
    5,4,7, 7,6,5, // back
    1,5,6, 6,2,1, // right
    4,0,3, 3,7,4, // left
    3,2,6, 6,7,3, // top
    4,5,1, 1,0,4 // bottom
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

    gs::Window window(800,600,"Guassia");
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
            glm::vec3(g.color[0], g.color[1], g.color[2])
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
    .setOffset(offsetof(Vertex,pos))
    .setElementStride(sizeof(Vertex)),
    
    nvrhi::VertexAttributeDesc().setName("COLOR")
    .setFormat(nvrhi::Format::RGB32_FLOAT)
    .setOffset(offsetof(Vertex,color))
    .setElementStride(sizeof(Vertex))};
    nvrhi::InputLayoutHandle inputLayout = nvrhiDevice->createInputLayout(attrs, 2, vertexShader);

    nvrhi::BindingLayoutDesc layoutDesc;
    layoutDesc.visibility = nvrhi::ShaderType::Vertex;
    layoutDesc.addItem(nvrhi::BindingLayoutItem::PushConstants(0, sizeof(glm::mat4)));
    nvrhi::BindingLayoutHandle bindingLayout = nvrhiDevice->createBindingLayout(layoutDesc);

    nvrhi::BindingSetDesc setDesc;
    setDesc.addItem(nvrhi::BindingSetItem::PushConstants(0, sizeof(glm::mat4)));
    nvrhi::BindingSetHandle bindingSet = nvrhiDevice->createBindingSet(setDesc, bindingLayout);

    // Create graphics pipeline
    nvrhi::GraphicsPipelineDesc pipelineDesc;
    pipelineDesc.VS = vertexShader;
    pipelineDesc.PS = fragmentShader;
    pipelineDesc.inputLayout = inputLayout;
    pipelineDesc.primType = nvrhi::PrimitiveType::PointList;
    pipelineDesc.addBindingLayout(bindingLayout);
    pipelineDesc.renderState.rasterState.cullMode = nvrhi::RasterCullMode::None;
    pipelineDesc.renderState.rasterState.frontCounterClockwise = true;
    pipelineDesc.renderState.depthStencilState.depthTestEnable = true;
    pipelineDesc.renderState.depthStencilState.depthWriteEnable = true;
    pipelineDesc.renderState.depthStencilState.depthFunc = nvrhi::ComparisonFunc::Less;
    nvrhi::GraphicsPipelineHandle graphicsPipeline = nvrhiDevice->createGraphicsPipeline(pipelineDesc, swapchain.GetFramebuffer(0)->getFramebufferInfo());

    // Create buffers
    nvrhi::BufferDesc vbDesc;
    vbDesc.byteSize = pointVertices.size() * sizeof(Vertex);
    vbDesc.isVertexBuffer = true;
    vbDesc.initialState = nvrhi::ResourceStates::VertexBuffer;
    vbDesc.keepInitialState = true;
    nvrhi::BufferHandle vertexBuffer = nvrhiDevice->createBuffer(vbDesc);

    nvrhi::BufferDesc ibDesc;
    ibDesc.byteSize = sizeof(indices);
    ibDesc.isIndexBuffer = true;
    ibDesc.initialState = nvrhi::ResourceStates::IndexBuffer;
    ibDesc.keepInitialState = true;
    nvrhi::BufferHandle indexBuffer = nvrhiDevice->createBuffer(ibDesc);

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
        ImGui::SliderFloat("Speed", &speed, 0.0f, 10.0f);
        ImGui::SliderFloat("Scale",&scale,0.01f,20.0f);

        // MVP
        float t = (float)glfwGetTime();
        glm::mat4 model = glm::rotate(glm::mat4(1.0f), t * speed, glm::vec3(0.0f, 1.0f, 0.0f));
        model = glm::scale(model, glm::vec3(scale));
        glm::mat4 mvp = camera.Proj((float)extent.width / (float)extent.height) * camera.View() * model;

        cmd->setPushConstants(&mvp, sizeof(mvp));

        nvrhi::DrawArguments drawArgs;
        drawArgs.vertexCount = static_cast<uint32_t>(pointVertices.size());
        cmd->draw(drawArgs);

        
        imguiRenderer.Render(cmd, currentFB);

        renderer.EndFrame();
    }

    device.waitIdle();
    graphicsPipeline = nullptr;
    fragmentShader = nullptr;
    vertexShader = nullptr;
    indexBuffer = nullptr;
    vertexBuffer = nullptr;
    bindingSet = nullptr;
    bindingLayout = nullptr;
    inputLayout = nullptr;
}