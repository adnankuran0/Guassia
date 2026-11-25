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


int main()
{
    gs::Window window(800,600,"Guassia");

    gs::GraphicsContext context(window);
    gs::Swapchain swapchain(context, window);
    gs::Renderer renderer(context,swapchain);

    auto device = context.GetDevice();
    auto nvrhiDevice = context.GetNVRHIDevice();

    // Create shaders
    std::filesystem::path shaderDir = gs::utils::GetExecutableDir() / "Shaders";

    auto vsBinary = gs::utils::ReadFile((shaderDir / "cube.vert.spv").string());
    auto fsBinary = gs::utils::ReadFile((shaderDir / "cube.frag.spv").string());

    nvrhi::ShaderDesc vsDesc;
    vsDesc.shaderType = nvrhi::ShaderType::Vertex;
    nvrhi::ShaderHandle vertexShader = context.GetNVRHIDevice()->createShader(vsDesc, vsBinary.data(), vsBinary.size());
    nvrhi::ShaderDesc fsDesc;
    fsDesc.shaderType = nvrhi::ShaderType::Pixel;
    nvrhi::ShaderHandle fragmentShader = context.GetNVRHIDevice()->createShader(fsDesc, fsBinary.data(), fsBinary.size());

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
    pipelineDesc.primType = nvrhi::PrimitiveType::TriangleList;
    pipelineDesc.addBindingLayout(bindingLayout);
    pipelineDesc.renderState.rasterState.cullMode = nvrhi::RasterCullMode::Back;
    pipelineDesc.renderState.rasterState.frontCounterClockwise = true;
    pipelineDesc.renderState.depthStencilState.depthTestEnable = true;
    pipelineDesc.renderState.depthStencilState.depthWriteEnable = true;
    pipelineDesc.renderState.depthStencilState.depthFunc = nvrhi::ComparisonFunc::Less;
    nvrhi::GraphicsPipelineHandle graphicsPipeline = nvrhiDevice->createGraphicsPipeline(pipelineDesc, swapchain.GetFramebuffer(0)->getFramebufferInfo());

    // Create buffers
    nvrhi::BufferDesc vbDesc;
    vbDesc.byteSize = sizeof(vertices);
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
        uploadCmd->writeBuffer(vertexBuffer, vertices, sizeof(vertices));
        uploadCmd->writeBuffer(indexBuffer, indices, sizeof(indices));
        uploadCmd->close();
        nvrhiDevice->executeCommandList(uploadCmd);
        nvrhiDevice->waitForIdle();
    }


    // Render Loop
    while (!window.ShouldClose())
    {
        glfwPollEvents();
        if (!renderer.BeginFrame(window))
            continue;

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
        state.indexBuffer = nvrhi::IndexBufferBinding()
            .setBuffer(indexBuffer)
            .setFormat(nvrhi::Format::R16_UINT)
            .setOffset(0);
        auto extent = swapchain.GetExtent();
        state.viewport.addViewportAndScissorRect(nvrhi::Viewport(static_cast<float>(extent.width), static_cast<float>(extent.height)));
        cmd->setGraphicsState(state);

        // MVP
        float t = (float)glfwGetTime();
        glm::mat4 model = glm::rotate(glm::mat4(1.0f), t, glm::vec3(0.5f, 1.0f, 0.0f));
        glm::mat4 view = glm::lookAt(glm::vec3(2, 2, 3), glm::vec3(0), glm::vec3(0, 1, 0));
        glm::mat4 proj = glm::perspective(glm::radians(45.0f), (float)extent.width / (float)extent.height, 0.1f, 100.0f);
        glm::mat4 mvp = proj * view * model;

        cmd->setPushConstants(&mvp, sizeof(mvp));

        nvrhi::DrawArguments drawArgs;
        drawArgs.vertexCount = 36;
        cmd->drawIndexed(drawArgs);
        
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