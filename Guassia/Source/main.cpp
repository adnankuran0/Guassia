#include <vulkan/vulkan.hpp>
#include "nvrhi/vulkan.h"
#include "nvrhi/utils.h"

#include <iostream>
#include <vector>
#include <memory>
#include <algorithm>
#include <cstring>

#include "Utils.h"
#include "Window.h"
#include "GraphicsContext.h"
#include "Swapchain.h"
#include "Renderer.h"
#include "ImGuiRenderer.h"
#include "UI/UIManager.h"
#include "UI/Panels/ViewportPanel.h"
#include "UI/Panels/InspectorPanel.h"
#include "UI/Panels/ScenePanel.h"
#include "UI/Panels/StatsPanel.h"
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
    uint32_t count = 0;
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
    nvrhi::ShaderHandle blitVS = gs::utils::LoadShader(nvrhiDevice, shaderDir / "blit.vert.spv", nvrhi::ShaderType::Vertex);
    nvrhi::ShaderHandle blitPS = gs::utils::LoadShader(nvrhiDevice, shaderDir / "blit.frag.spv", nvrhi::ShaderType::Pixel);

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

    nvrhi::BufferDesc splatDesc;
    splatDesc.byteSize = std::max<size_t>(1, gaussians.size()) * (12 * sizeof(float));
    splatDesc.structStride = 12 * sizeof(float);
    splatDesc.canHaveUAVs = true;
    splatDesc.initialState = nvrhi::ResourceStates::UnorderedAccess;
    splatDesc.keepInitialState = true;
    nvrhi::BufferHandle splatDataBuffer = nvrhiDevice->createBuffer(splatDesc);

    nvrhi::BufferDesc indirectDesc;
    indirectDesc.byteSize = 14 * sizeof(uint32_t);
    indirectDesc.structStride = sizeof(uint32_t);
    indirectDesc.canHaveUAVs = true;
    indirectDesc.isDrawIndirectArgs = true;
    indirectDesc.initialState = nvrhi::ResourceStates::IndirectArgument;
    indirectDesc.keepInitialState = true;
    nvrhi::BufferHandle indirectBuffer = nvrhiDevice->createBuffer(indirectDesc);

    auto gpuSorter = std::make_unique<gs::GPUSorter>(nvrhiDevice, static_cast<uint32_t>(gaussians.size()), indirectBuffer);

    PushConstant pc;
    pc.count = static_cast<uint32_t>(gaussians.size());

    nvrhi::VulkanBindingOffsets zeroOffsets = nvrhi::VulkanBindingOffsets()
        .setShaderResourceOffset(0)
        .setSamplerOffset(0)
        .setConstantBufferOffset(0)
        .setUnorderedAccessViewOffset(0);

    nvrhi::ShaderHandle preprocessShader = gs::utils::LoadShader(nvrhiDevice, shaderDir / "preprocess.comp.spv", nvrhi::ShaderType::Compute);
    nvrhi::BindingLayoutDesc preprocessLayoutDesc;
    preprocessLayoutDesc.visibility = nvrhi::ShaderType::Compute;
    preprocessLayoutDesc.bindingOffsets = zeroOffsets;
    preprocessLayoutDesc.addItem(nvrhi::BindingLayoutItem::PushConstants(0, sizeof(PushConstant)));
    preprocessLayoutDesc.addItem(nvrhi::BindingLayoutItem::StructuredBuffer_SRV(0));
    preprocessLayoutDesc.addItem(nvrhi::BindingLayoutItem::StructuredBuffer_SRV(1));
    preprocessLayoutDesc.addItem(nvrhi::BindingLayoutItem::StructuredBuffer_UAV(2));
    preprocessLayoutDesc.addItem(nvrhi::BindingLayoutItem::StructuredBuffer_UAV(3));
    preprocessLayoutDesc.addItem(nvrhi::BindingLayoutItem::StructuredBuffer_UAV(4));
    preprocessLayoutDesc.addItem(nvrhi::BindingLayoutItem::StructuredBuffer_UAV(5));
    nvrhi::BindingLayoutHandle preprocessLayout = nvrhiDevice->createBindingLayout(preprocessLayoutDesc);

    nvrhi::ComputePipelineDesc preprocessPipeDesc;
    preprocessPipeDesc.CS = preprocessShader;
    preprocessPipeDesc.addBindingLayout(preprocessLayout);
    nvrhi::ComputePipelineHandle preprocessPipeline = nvrhiDevice->createComputePipeline(preprocessPipeDesc);

    nvrhi::BindingSetDesc preprocessSetDesc;
    preprocessSetDesc.addItem(nvrhi::BindingSetItem::PushConstants(0, sizeof(PushConstant)));
    preprocessSetDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_SRV(0, gaussianBuffer));
    preprocessSetDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_SRV(1, shBuffer));
    preprocessSetDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_UAV(2, splatDataBuffer));
    preprocessSetDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_UAV(3, gpuSorter->GetKeysBuffer()));
    preprocessSetDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_UAV(4, gpuSorter->GetValsBuffer()));
    preprocessSetDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_UAV(5, indirectBuffer));
    nvrhi::BindingSetHandle preprocessBindingSet = nvrhiDevice->createBindingSet(preprocessSetDesc, preprocessLayout);

    nvrhi::ShaderHandle prepareSortShader = gs::utils::LoadShader(nvrhiDevice, shaderDir / "prepare_sort.comp.spv", nvrhi::ShaderType::Compute);
    nvrhi::BindingLayoutDesc prepareSortLayoutDesc;
    prepareSortLayoutDesc.visibility = nvrhi::ShaderType::Compute;
    prepareSortLayoutDesc.bindingOffsets = zeroOffsets;
    prepareSortLayoutDesc.addItem(nvrhi::BindingLayoutItem::StructuredBuffer_UAV(0));
    nvrhi::BindingLayoutHandle prepareSortLayout = nvrhiDevice->createBindingLayout(prepareSortLayoutDesc);

    nvrhi::ComputePipelineDesc prepareSortPipeDesc;
    prepareSortPipeDesc.CS = prepareSortShader;
    prepareSortPipeDesc.addBindingLayout(prepareSortLayout);
    nvrhi::ComputePipelineHandle prepareSortPipeline = nvrhiDevice->createComputePipeline(prepareSortPipeDesc);

    nvrhi::BindingSetDesc prepareSortSetDesc;
    prepareSortSetDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_UAV(0, indirectBuffer));
    nvrhi::BindingSetHandle prepareSortBindingSet = nvrhiDevice->createBindingSet(prepareSortSetDesc, prepareSortLayout);

    nvrhi::BindingLayoutDesc layoutDesc;
    layoutDesc.visibility = nvrhi::ShaderType::Vertex;
    layoutDesc.bindingOffsets = zeroOffsets;
    layoutDesc.addItem(nvrhi::BindingLayoutItem::StructuredBuffer_SRV(0));
    layoutDesc.addItem(nvrhi::BindingLayoutItem::StructuredBuffer_SRV(1));
    nvrhi::BindingLayoutHandle bindingLayout = nvrhiDevice->createBindingLayout(layoutDesc);

    nvrhi::BindingSetDesc setDesc;
    setDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_SRV(0, splatDataBuffer));
    setDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_SRV(1, gpuSorter->GetSortedIndicesBuffer()));
    nvrhi::BindingSetHandle bindingSet = nvrhiDevice->createBindingSet(setDesc, bindingLayout);

    nvrhi::SamplerDesc samplerDesc;
    samplerDesc.addressU = nvrhi::SamplerAddressMode::Clamp;
    samplerDesc.addressV = nvrhi::SamplerAddressMode::Clamp;
    samplerDesc.addressW = nvrhi::SamplerAddressMode::Clamp;
    samplerDesc.minFilter = true;
    samplerDesc.magFilter = true;
    nvrhi::SamplerHandle blitSampler = nvrhiDevice->createSampler(samplerDesc);

    nvrhi::BindingLayoutDesc blitLayoutDesc;
    blitLayoutDesc.visibility = nvrhi::ShaderType::Pixel;
    blitLayoutDesc.bindingOffsets = zeroOffsets;
    blitLayoutDesc.addItem(nvrhi::BindingLayoutItem::Texture_SRV(0));
    blitLayoutDesc.addItem(nvrhi::BindingLayoutItem::Sampler(1));
    nvrhi::BindingLayoutHandle blitBindingLayout = nvrhiDevice->createBindingLayout(blitLayoutDesc);

    uint32_t vpWidth = 0;
    uint32_t vpHeight = 0;
    nvrhi::TextureHandle hdrColor;
    nvrhi::TextureHandle viewportDepth;
    nvrhi::TextureHandle viewportColor;
    nvrhi::FramebufferHandle hdrFramebuffer;
    nvrhi::FramebufferHandle viewportFramebuffer;
    nvrhi::BindingSetHandle blitBindingSet;

    auto createViewportTargets = [&](uint32_t w, uint32_t h)
    {
        w = std::max<uint32_t>(1, w);
        h = std::max<uint32_t>(1, h);

        if (vpWidth != 0)
        {
            device.waitIdle();
            imguiRenderer.InvalidateTexture(viewportColor.Get());
        }

        vpWidth = w;
        vpHeight = h;

        nvrhi::TextureDesc hdrDesc;
        hdrDesc.width = w;
        hdrDesc.height = h;
        hdrDesc.format = nvrhi::Format::RGBA16_FLOAT;
        hdrDesc.isRenderTarget = true;
        hdrDesc.initialState = nvrhi::ResourceStates::RenderTarget;
        hdrDesc.keepInitialState = true;
        hdrDesc.setClearValue(nvrhi::Color(0.0f, 0.0f, 0.0f, 0.0f)).setUseClearValue(true);
        hdrColor = nvrhiDevice->createTexture(hdrDesc);

        nvrhi::TextureDesc depthDesc;
        depthDesc.width = w;
        depthDesc.height = h;
        depthDesc.format = nvrhi::Format::D32;
        depthDesc.isRenderTarget = true;
        depthDesc.initialState = nvrhi::ResourceStates::DepthWrite;
        depthDesc.keepInitialState = true;
        depthDesc.setClearValue(nvrhi::Color(1.0f, 0.0f, 0.0f, 0.0f)).setUseClearValue(true);
        viewportDepth = nvrhiDevice->createTexture(depthDesc);

        nvrhi::TextureDesc colorDesc;
        colorDesc.width = w;
        colorDesc.height = h;
        colorDesc.format = nvrhi::Format::RGBA8_UNORM;
        colorDesc.isRenderTarget = true;
        colorDesc.initialState = nvrhi::ResourceStates::ShaderResource;
        colorDesc.keepInitialState = true;
        colorDesc.setClearValue(nvrhi::Color(0.05f, 0.05f, 0.06f, 1.0f)).setUseClearValue(true);
        viewportColor = nvrhiDevice->createTexture(colorDesc);

        nvrhi::FramebufferDesc hdrFbDesc;
        hdrFbDesc.addColorAttachment(hdrColor);
        hdrFbDesc.setDepthAttachment(viewportDepth);
        hdrFramebuffer = nvrhiDevice->createFramebuffer(hdrFbDesc);

        nvrhi::FramebufferDesc vpFbDesc;
        vpFbDesc.addColorAttachment(viewportColor);
        viewportFramebuffer = nvrhiDevice->createFramebuffer(vpFbDesc);

        nvrhi::BindingSetDesc blitSetDesc;
        blitSetDesc.addItem(nvrhi::BindingSetItem::Texture_SRV(0, hdrColor));
        blitSetDesc.addItem(nvrhi::BindingSetItem::Sampler(1, blitSampler));
        blitBindingSet = nvrhiDevice->createBindingSet(blitSetDesc, blitBindingLayout);
    };

    auto initExtent = swapchain.GetExtent();
    createViewportTargets(initExtent.width, initExtent.height);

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
    rt.srcBlend = nvrhi::BlendFactor::One;
    rt.destBlend = nvrhi::BlendFactor::InvSrcAlpha;
    rt.blendOp = nvrhi::BlendOp::Add;
    rt.srcBlendAlpha = nvrhi::BlendFactor::One;
    rt.destBlendAlpha = nvrhi::BlendFactor::InvSrcAlpha;
    rt.blendOpAlpha = nvrhi::BlendOp::Add;

    nvrhi::GraphicsPipelineHandle graphicsPipeline = nvrhiDevice->createGraphicsPipeline(pipelineDesc, hdrFramebuffer->getFramebufferInfo());

    nvrhi::GraphicsPipelineDesc blitPipeDesc;
    blitPipeDesc.VS = blitVS;
    blitPipeDesc.PS = blitPS;
    blitPipeDesc.inputLayout = nullptr;
    blitPipeDesc.primType = nvrhi::PrimitiveType::TriangleList;
    blitPipeDesc.addBindingLayout(blitBindingLayout);
    blitPipeDesc.renderState.rasterState.cullMode = nvrhi::RasterCullMode::None;
    blitPipeDesc.renderState.depthStencilState.depthTestEnable = false;
    blitPipeDesc.renderState.depthStencilState.depthWriteEnable = false;
    blitPipeDesc.renderState.blendState.targets[0].blendEnable = false;

    nvrhi::GraphicsPipelineHandle blitPipeline = nvrhiDevice->createGraphicsPipeline(blitPipeDesc, viewportFramebuffer->getFramebufferInfo());

    gs::ui::RenderSettings renderSettings;
    renderSettings.shDegree = scene.shDegree;
    renderSettings.maxShDegree = scene.shDegree;

    gs::ui::SceneInfo sceneInfo;
    sceneInfo.filePath = plyFilePath;
    sceneInfo.fileName = std::filesystem::path(plyFilePath).filename().string();
    sceneInfo.gaussianCount = gaussians.size();
    sceneInfo.shDegree = scene.shDegree;

    gs::ui::UIManager uiManager;
    uiManager.SetExitCallback([&]() {
        glfwSetWindowShouldClose(window.GetHandle(), GLFW_TRUE);
    });
    auto* viewportPanel = uiManager.RegisterPanel<gs::ui::ViewportPanel>();
    uiManager.RegisterPanel<gs::ui::ScenePanel>(sceneInfo);
    uiManager.RegisterPanel<gs::ui::InspectorPanel>(renderSettings, camera);
    auto* statsPanel = uiManager.RegisterPanel<gs::ui::StatsPanel>();

    float lastTime = (float)glfwGetTime();
    PushConstant prevPc{};
    bool hasPreprocessed = false;

    while (!window.ShouldClose())
    {
        float currentTime = (float)glfwGetTime();
        float deltaTime = std::max(0.0001f, currentTime - lastTime);
        lastTime = currentTime;

        glfwPollEvents();

        cameraController.OnUpdate(deltaTime, viewportPanel->IsHovered());
        uiManager.OnUpdate(deltaTime);

        if (!renderer.BeginFrame(window))
            continue;
        imguiRenderer.BeginFrame();

        uint32_t desiredW = viewportPanel->GetWidth();
        uint32_t desiredH = viewportPanel->GetHeight();
        if (desiredW != vpWidth || desiredH != vpHeight)
            createViewportTargets(desiredW, desiredH);

        viewportPanel->SetTexture(viewportColor.Get());

        auto* cmd = renderer.GetCommandList();
        nvrhi::IFramebuffer* currentFB = renderer.GetCurrentFramebuffer();

        float t = (float)glfwGetTime();
        glm::mat4 model = glm::rotate(glm::mat4(1.0f), t * renderSettings.rotationSpeed, glm::vec3(0.0f, 1.0f, 0.0f));
        model = glm::scale(model, glm::vec3(renderSettings.modelScale));

        float aspect = static_cast<float>(vpWidth) / static_cast<float>(vpHeight);
        glm::mat4 modelView = camera.View() * model;
        glm::mat4 proj = camera.Proj(aspect);
        glm::vec3 camPosLocal = glm::vec3(glm::inverse(model) * glm::vec4(camera.GetPosition(), 1.0f));

        pc.modelView = modelView;
        pc.proj = glm::vec4(proj[0][0], proj[1][1], proj[2][2], proj[3][2]);
        pc.camPos = glm::vec4(camPosLocal, 0.0f);
        pc.viewport = glm::vec2(static_cast<float>(vpWidth), static_cast<float>(vpHeight));
        pc.scaleMod = renderSettings.gaussianScale;
        pc.shDegree = renderSettings.shDegree;

        if (!gaussians.empty() && (!hasPreprocessed || std::memcmp(&pc, &prevPc, sizeof(PushConstant)) != 0))
        {
            const uint32_t initIndirect[14] = { 4u, 0u, 0u, 0u, 0u, 1u, 1u, 0u, 1u, 1u, 0u, 1u, 1u, 0u };
            cmd->writeBuffer(indirectBuffer, initIndirect, sizeof(initIndirect));

            nvrhi::ComputeState prepState;
            prepState.pipeline = preprocessPipeline;
            prepState.addBindingSet(preprocessBindingSet);
            cmd->setComputeState(prepState);
            cmd->setPushConstants(&pc, sizeof(PushConstant));
            cmd->dispatch((static_cast<uint32_t>(gaussians.size()) + 255u) / 256u);

            nvrhi::ComputeState sortPrepState;
            sortPrepState.pipeline = prepareSortPipeline;
            sortPrepState.addBindingSet(prepareSortBindingSet);
            cmd->setComputeState(sortPrepState);
            cmd->dispatch(1u);

            gpuSorter->SortIndirect(cmd, indirectBuffer);
            prevPc = pc;
            hasPreprocessed = true;
        }

        nvrhi::utils::ClearColorAttachment(cmd, hdrFramebuffer, 0, nvrhi::Color(0.0f, 0.0f, 0.0f, 0.0f));
        nvrhi::utils::ClearDepthStencilAttachment(cmd, hdrFramebuffer, 1.0f, 0);

        if (!gaussians.empty())
        {
            nvrhi::GraphicsState state;
            state.pipeline = graphicsPipeline;
            state.framebuffer = hdrFramebuffer;
            state.addBindingSet(bindingSet);
            state.setIndirectParams(indirectBuffer);
            state.viewport.addViewportAndScissorRect(nvrhi::Viewport(static_cast<float>(vpWidth), static_cast<float>(vpHeight)));
            cmd->setGraphicsState(state);
            cmd->drawIndirect(0, 1);
        }

        nvrhi::GraphicsState blitState;
        blitState.pipeline = blitPipeline;
        blitState.framebuffer = viewportFramebuffer;
        blitState.addBindingSet(blitBindingSet);
        blitState.viewport.addViewportAndScissorRect(nvrhi::Viewport(static_cast<float>(vpWidth), static_cast<float>(vpHeight)));
        cmd->setGraphicsState(blitState);

        nvrhi::DrawArguments blitArgs;
        blitArgs.vertexCount = 3;
        blitArgs.instanceCount = 1;
        cmd->draw(blitArgs);

        statsPanel->PushFrameSample(deltaTime, gaussians.size(), vpWidth, vpHeight);

        gs::ui::StatusBarInfo statusInfo;
        statusInfo.fps = 1.0f / deltaTime;
        statusInfo.frameTimeMs = deltaTime * 1000.0f;
        statusInfo.gaussianCount = gaussians.size();
        statusInfo.viewportWidth = vpWidth;
        statusInfo.viewportHeight = vpHeight;

        uiManager.Render(statusInfo);

        nvrhi::utils::ClearColorAttachment(cmd, currentFB, 0, nvrhi::Color(0.075f, 0.082f, 0.094f, 1.0f));
        imguiRenderer.Render(cmd, currentFB);

        renderer.EndFrame();
    }

    device.waitIdle();
    imguiRenderer.ClearTextureCache();
    gpuSorter.reset();
    blitPipeline = nullptr;
    graphicsPipeline = nullptr;
    blitBindingSet = nullptr;
    blitBindingLayout = nullptr;
    blitSampler = nullptr;
    viewportFramebuffer = nullptr;
    hdrFramebuffer = nullptr;
    viewportColor = nullptr;
    viewportDepth = nullptr;
    hdrColor = nullptr;
    blitPS = nullptr;
    blitVS = nullptr;
    fragmentShader = nullptr;
    vertexShader = nullptr;
    prepareSortBindingSet = nullptr;
    prepareSortPipeline = nullptr;
    prepareSortLayout = nullptr;
    prepareSortShader = nullptr;
    preprocessBindingSet = nullptr;
    preprocessPipeline = nullptr;
    preprocessLayout = nullptr;
    preprocessShader = nullptr;
    indirectBuffer = nullptr;
    splatDataBuffer = nullptr;
    shBuffer = nullptr;
    gaussianBuffer = nullptr;
    bindingSet = nullptr;
    bindingLayout = nullptr;
}
