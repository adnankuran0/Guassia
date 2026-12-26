#include <vulkan/vulkan.hpp>
#include "nvrhi/vulkan.h"
#include "nvrhi/utils.h"

#include <iostream>
#include <vector>
#include <memory>
#include <algorithm>
#include <cstring>
#include <cctype>
#include <atomic>
#include <mutex>
#include <optional>
#include <thread>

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
#include "ProjectFile.h"
#include "GPUSorter.h"
#include "Editor/SplatEditor.h"
#include "Editor/ToolManager.h"
#include "Editor/SelectionTools.h"
#include "Editor/MeasureTool.h"
#include "Editor/FocusTool.h"
#include "Physics/VoxelGrid.h"
#include "Physics/FPSController.h"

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
    std::string initialPlyPath = (argc > 1) ? argv[1] : "";

    gs::Window window(1280,720,"Guassia");
    gs::GraphicsContext context(window);
    gs::Swapchain swapchain(context, window);
    gs::Renderer renderer(context,swapchain);
    gs::ImGuiRenderer imguiRenderer(context, window);
    gs::Camera camera;
    gs::CameraController cameraController(camera,window);
    gs::physics::VoxelBuildSettings voxelSettings;
    gs::physics::VoxelGrid voxelGrid;
    gs::physics::FPSController fpsController(camera, window, voxelGrid);

    struct AsyncLoadState
    {
        std::atomic<float> progress{ 0.0f };
        std::atomic<bool> isLoading{ false };
        std::atomic<bool> readyToUpload{ false };
        std::atomic<bool> hasError{ false };
        std::atomic<bool> cancelRequested{ false };
        std::mutex mutex;
        std::string stage = "Starting...";
        std::string errorMessage;
        gs::GaussianScene scene;
        gs::physics::VoxelGrid voxelGrid;
    };

    AsyncLoadState loadState;
    std::thread loadThread;

    struct AsyncExportState
    {
        std::atomic<float> progress{ 0.0f };
        std::atomic<bool> isExporting{ false };
        std::atomic<bool> finished{ false };
        std::atomic<bool> hasError{ false };
        std::atomic<bool> cancelRequested{ false };
        std::mutex mutex;
        std::string stage = "Exporting...";
        std::string errorMessage;
        std::string outputPath;
        gs::ExportStats stats{};
    };

    AsyncExportState exportState;
    std::thread exportThread;

    auto device = context.GetDevice();
    auto nvrhiDevice = context.GetNVRHIDevice();

    std::filesystem::path shaderDir = gs::utils::GetExecutableDir() / "Shaders";
    nvrhi::ShaderHandle vertexShader = gs::utils::LoadShader(nvrhiDevice, shaderDir / "cube.vert.spv", nvrhi::ShaderType::Vertex);
    nvrhi::ShaderHandle fragmentShader = gs::utils::LoadShader(nvrhiDevice, shaderDir / "cube.frag.spv", nvrhi::ShaderType::Pixel);
    nvrhi::ShaderHandle depthFragShader = gs::utils::LoadShader(nvrhiDevice, shaderDir / "splat_depth.frag.spv", nvrhi::ShaderType::Pixel);
    nvrhi::ShaderHandle blitVS = gs::utils::LoadShader(nvrhiDevice, shaderDir / "blit.vert.spv", nvrhi::ShaderType::Vertex);
    nvrhi::ShaderHandle blitPS = gs::utils::LoadShader(nvrhiDevice, shaderDir / "blit.frag.spv", nvrhi::ShaderType::Pixel);

    nvrhi::BufferHandle gaussianBuffer;
    nvrhi::BufferHandle shBuffer;
    nvrhi::BufferHandle splatDataBuffer;

    nvrhi::BufferDesc indirectDesc;
    indirectDesc.byteSize = 14 * sizeof(uint32_t);
    indirectDesc.structStride = sizeof(uint32_t);
    indirectDesc.canHaveUAVs = true;
    indirectDesc.isDrawIndirectArgs = true;
    indirectDesc.initialState = nvrhi::ResourceStates::IndirectArgument;
    indirectDesc.keepInitialState = true;
    nvrhi::BufferHandle indirectBuffer = nvrhiDevice->createBuffer(indirectDesc);

    std::unique_ptr<gs::GPUSorter> gpuSorter;

    gs::editor::SplatEditor splatEditor;
    splatEditor.Initialize(nvrhiDevice, shaderDir);

    gs::editor::ToolManager toolManager;
    toolManager.RegisterTool<gs::editor::SelectBoxTool>();
    toolManager.RegisterTool<gs::editor::SelectBrushTool>();
    toolManager.RegisterTool<gs::editor::SelectLassoTool>();
    auto* measureTool = toolManager.RegisterTool<gs::editor::MeasureTool>();
    toolManager.RegisterTool<gs::editor::FocusTool>(cameraController);

    PushConstant pc;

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
    preprocessLayoutDesc.addItem(nvrhi::BindingLayoutItem::StructuredBuffer_SRV(6));
    nvrhi::BindingLayoutHandle preprocessLayout = nvrhiDevice->createBindingLayout(preprocessLayoutDesc);

    nvrhi::ComputePipelineDesc preprocessPipeDesc;
    preprocessPipeDesc.CS = preprocessShader;
    preprocessPipeDesc.addBindingLayout(preprocessLayout);
    nvrhi::ComputePipelineHandle preprocessPipeline = nvrhiDevice->createComputePipeline(preprocessPipeDesc);

    nvrhi::BindingSetHandle preprocessBindingSet;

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

    nvrhi::BindingSetHandle bindingSet;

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
    nvrhi::FramebufferHandle depthOnlyFramebuffer;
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

        nvrhi::FramebufferDesc depthFbDesc;
        depthFbDesc.setDepthAttachment(viewportDepth);
        depthOnlyFramebuffer = nvrhiDevice->createFramebuffer(depthFbDesc);

        nvrhi::FramebufferDesc vpFbDesc;
        vpFbDesc.addColorAttachment(viewportColor);
        viewportFramebuffer = nvrhiDevice->createFramebuffer(vpFbDesc);

        nvrhi::BindingSetDesc blitSetDesc;
        blitSetDesc.addItem(nvrhi::BindingSetItem::Texture_SRV(0, hdrColor));
        blitSetDesc.addItem(nvrhi::BindingSetItem::Sampler(1, blitSampler));
        blitBindingSet = nvrhiDevice->createBindingSet(blitSetDesc, blitBindingLayout);

        splatEditor.SetDepthTexture(viewportDepth.Get(), blitSampler.Get());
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

    nvrhi::GraphicsPipelineDesc depthPipeDesc;
    depthPipeDesc.VS = vertexShader;
    depthPipeDesc.PS = depthFragShader;
    depthPipeDesc.inputLayout = nullptr;
    depthPipeDesc.primType = nvrhi::PrimitiveType::TriangleStrip;
    depthPipeDesc.addBindingLayout(bindingLayout);
    depthPipeDesc.renderState.rasterState.cullMode = nvrhi::RasterCullMode::None;
    depthPipeDesc.renderState.rasterState.frontCounterClockwise = true;
    depthPipeDesc.renderState.depthStencilState.depthTestEnable = true;
    depthPipeDesc.renderState.depthStencilState.depthWriteEnable = true;
    depthPipeDesc.renderState.depthStencilState.depthFunc = nvrhi::ComparisonFunc::Less;
    nvrhi::GraphicsPipelineHandle depthOnlyPipeline = nvrhiDevice->createGraphicsPipeline(depthPipeDesc, depthOnlyFramebuffer->getFramebufferInfo());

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
    renderSettings.shDegree = 0;
    renderSettings.maxShDegree = 0;

    gs::ui::SceneInfo sceneInfo;
    sceneInfo.filePath = "";
    sceneInfo.fileName = "";
    sceneInfo.gaussianCount = 0;
    sceneInfo.shDegree = 0;
    sceneInfo.isLoading = false;
    sceneInfo.loadProgress = 0.0f;

    auto startAsyncLoad = [&](const std::string& path)
    {
        if (path.empty())
            return;

        loadState.cancelRequested.store(true, std::memory_order_relaxed);
        if (loadThread.joinable())
            loadThread.join();

        loadState.cancelRequested.store(false, std::memory_order_relaxed);
        loadState.readyToUpload.store(false, std::memory_order_relaxed);
        loadState.hasError.store(false, std::memory_order_relaxed);
        loadState.progress.store(0.0f, std::memory_order_relaxed);
        loadState.isLoading.store(true, std::memory_order_release);
        {
            std::lock_guard<std::mutex> lock(loadState.mutex);
            loadState.stage = "Starting...";
            loadState.errorMessage.clear();
            loadState.scene = {};
            loadState.voxelGrid.Clear();
        }

        sceneInfo.filePath = path;
        sceneInfo.fileName = std::filesystem::path(path).filename().string();
        sceneInfo.isLoading = true;
        sceneInfo.loadProgress = 0.0f;

        const gs::physics::VoxelBuildSettings buildSettingsCopy = voxelSettings;
        loadThread = std::thread([&, path, buildSettingsCopy]()
        {
            try
            {
                auto loadedScene = gs::PLYLoader::LoadGaussianData(
                    path,
                    [&](float progress, const std::string& stage)
                    {
                        loadState.progress.store(progress, std::memory_order_relaxed);
                        std::lock_guard<std::mutex> lock(loadState.mutex);
                        loadState.stage = stage;
                    },
                    &loadState.cancelRequested);

                if (!loadState.cancelRequested.load(std::memory_order_relaxed))
                {
                    {
                        loadState.progress.store(0.92f, std::memory_order_relaxed);
                        std::lock_guard<std::mutex> lock(loadState.mutex);
                        loadState.stage = "Building collision voxels...";
                    }

                    gs::physics::VoxelGrid builtVoxels;
                    builtVoxels.Build(loadedScene.gaussians, buildSettingsCopy, &loadState.cancelRequested);

                    if (!loadState.cancelRequested.load(std::memory_order_relaxed))
                    {
                        std::lock_guard<std::mutex> lock(loadState.mutex);
                        loadState.scene = std::move(loadedScene);
                        loadState.voxelGrid = std::move(builtVoxels);
                        loadState.progress.store(0.95f, std::memory_order_relaxed);
                        loadState.stage = "Uploading to GPU...";
                    }
                }
            }
            catch (const std::exception& e)
            {
                if (!loadState.cancelRequested.load(std::memory_order_relaxed))
                {
                    std::lock_guard<std::mutex> lock(loadState.mutex);
                    loadState.errorMessage = e.what();
                    loadState.hasError.store(true, std::memory_order_release);
                }
            }
            loadState.readyToUpload.store(true, std::memory_order_release);
        });
    };

    bool openFileDialogRequested = false;
    bool openProjectDialogRequested = false;
    bool exportPlyDialogRequested = false;
    bool saveProjectRequested = false;
    bool saveProjectAsRequested = false;
    bool forceClose = false;
    bool sceneLoaded = false;
    gs::GaussianScene scene;
    glm::mat4 currentModel = glm::mat4(1.0f);

    std::string currentProjectPath;
    std::optional<gs::ProjectData> pendingProjectData;
    uint64_t savedMeasureRevision = measureTool->GetRevision();

    std::string statusMessage;
    bool statusIsError = false;
    float statusMessageTimer = 0.0f;
    std::string lastWindowTitle;

    auto setStatus = [&](const std::string& msg, bool isError = false, float duration = 5.0f)
    {
        statusMessage = msg;
        statusIsError = isError;
        statusMessageTimer = duration;
    };

    auto isProjectPath = [](const std::string& path) -> bool
    {
        std::string ext = std::filesystem::path(path).extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return ext == ".guassia";
    };

    auto hasUnsavedChanges = [&]() -> bool
    {
        return sceneLoaded && (splatEditor.IsDirty() || measureTool->GetRevision() != savedMeasureRevision);
    };

    auto isBusy = [&]() -> bool
    {
        return loadState.isLoading.load(std::memory_order_acquire) || exportState.isExporting.load(std::memory_order_acquire);
    };

    auto startAsyncExport = [&](const std::string& path)
    {
        if (path.empty() || !sceneLoaded || isBusy())
            return;

        std::vector<uint32_t> states;
        if (!splatEditor.ReadbackState(states))
        {
            setStatus("Failed to read splat edit state from GPU.", true);
            return;
        }

        if (exportThread.joinable())
            exportThread.join();

        exportState.cancelRequested.store(false, std::memory_order_relaxed);
        exportState.finished.store(false, std::memory_order_relaxed);
        exportState.hasError.store(false, std::memory_order_relaxed);
        exportState.progress.store(0.0f, std::memory_order_relaxed);
        exportState.isExporting.store(true, std::memory_order_release);
        {
            std::lock_guard<std::mutex> lock(exportState.mutex);
            exportState.stage = "Preparing export...";
            exportState.errorMessage.clear();
            exportState.outputPath = path;
            exportState.stats = {};
        }

        exportThread = std::thread([&, path, states = std::move(states)]()
        {
            try
            {
                auto stats = gs::PLYLoader::SaveGaussianData(
                    path,
                    scene,
                    &states,
                    [&](float progress, const std::string& stage)
                    {
                        exportState.progress.store(progress, std::memory_order_relaxed);
                        std::lock_guard<std::mutex> lock(exportState.mutex);
                        exportState.stage = stage;
                    },
                    &exportState.cancelRequested);

                if (!exportState.cancelRequested.load(std::memory_order_relaxed))
                {
                    std::lock_guard<std::mutex> lock(exportState.mutex);
                    exportState.stats = stats;
                }
            }
            catch (const std::exception& e)
            {
                if (!exportState.cancelRequested.load(std::memory_order_relaxed))
                {
                    std::lock_guard<std::mutex> lock(exportState.mutex);
                    exportState.errorMessage = e.what();
                    exportState.hasError.store(true, std::memory_order_release);
                }
            }
            exportState.finished.store(true, std::memory_order_release);
        });
    };

    auto saveProject = [&](bool forceSaveAs) -> bool
    {
        if (!sceneLoaded || isBusy())
            return false;

        std::string targetPath = currentProjectPath;
        if (forceSaveAs || targetPath.empty())
        {
            std::string defaultName;
            if (!currentProjectPath.empty())
                defaultName = std::filesystem::path(currentProjectPath).filename().string();
            else if (!sceneInfo.fileName.empty())
                defaultName = std::filesystem::path(sceneInfo.fileName).stem().string() + ".guassia";

            targetPath = gs::utils::SaveProjectFileDialog(defaultName);
            if (targetPath.empty())
                return false;
        }

        std::vector<uint32_t> states;
        if (!splatEditor.ReadbackState(states))
        {
            setStatus("Failed to read splat edit state for save.", true);
            return false;
        }

        gs::ProjectData data;
        data.plyPath = sceneInfo.filePath;
        data.sourceGaussianCount = scene.gaussians.size();
        data.cameraPos = camera.GetPosition();
        data.cameraYaw = camera.GetYaw();
        data.cameraPitch = camera.GetPitch();
        data.renderSettings = renderSettings;
        data.voxelSettings = voxelSettings;
        data.xray = splatEditor.IsXRay();
        data.measureUnitScale = measureTool->GetUnitScale();
        data.measureUnitIndex = measureTool->GetUnitIndex();
        data.measureShowComponents = measureTool->GetShowComponents();
        data.distances = measureTool->GetMeasurements();
        data.polylines = measureTool->GetPolylines();
        data.angles = measureTool->GetAngles();
        data.deletedRanges = gs::ProjectFile::EncodeStateRanges(states, gs::editor::StateDeleted);
        data.hiddenRanges = gs::ProjectFile::EncodeStateRanges(states, gs::editor::StateHidden);

        std::string err;
        if (!gs::ProjectFile::Save(targetPath, data, err))
        {
            setStatus("Save failed: " + err, true);
            return false;
        }

        currentProjectPath = targetPath;
        splatEditor.MarkSaved();
        savedMeasureRevision = measureTool->GetRevision();
        setStatus("Saved project: " + std::filesystem::path(targetPath).filename().string(), false);
        return true;
    };

    auto openProject = [&](const std::string& projectPath)
    {
        if (projectPath.empty() || isBusy())
            return;

        gs::ProjectData loaded;
        std::string err;
        if (!gs::ProjectFile::Load(projectPath, loaded, err))
        {
            setStatus("Open project failed: " + err, true);
            return;
        }

        std::error_code ec;
        if (!std::filesystem::exists(std::filesystem::path(loaded.plyPath), ec) || ec)
        {
            setStatus("Source PLY not found: " + loaded.plyPath, true);
            return;
        }

        currentProjectPath = projectPath;
        voxelSettings = loaded.voxelSettings;
        pendingProjectData = std::move(loaded);
        startAsyncLoad(pendingProjectData->plyPath);
    };

    if (!initialPlyPath.empty())
    {
        if (isProjectPath(initialPlyPath))
            openProject(initialPlyPath);
        else
            startAsyncLoad(initialPlyPath);
    }

    auto toggleFPSMode = [&]()
    {
        if (!fpsController.IsActive())
            cameraController.CancelNavigation();
        fpsController.Toggle(currentModel);
    };

    auto rebuildVoxels = [&]()
    {
        if (sceneLoaded && !scene.gaussians.empty())
        {
            voxelGrid.Build(scene.gaussians, voxelSettings);
            fpsController.OnSceneLoaded(currentModel);
        }
    };

    gs::ui::UIManager uiManager;
    auto requestWithUnsavedGuard = [&](const std::string& prompt, std::function<void()> action)
    {
        if (!hasUnsavedChanges())
        {
            action();
            return;
        }

        uiManager.RequestUnsavedChangesModal(
            prompt,
            [&, action]()
            {
                if (saveProject(false))
                    action();
            },
            [action]()
            {
                action();
            });
    };

    auto requestExit = [&]()
    {
        requestWithUnsavedGuard(
            "You have unsaved changes. Save project before exiting?",
            [&]()
            {
                forceClose = true;
                glfwSetWindowShouldClose(window.GetHandle(), GLFW_TRUE);
            });
    };

    window.SetCloseCallback([&]()
    {
        if (forceClose)
            return;
        if (hasUnsavedChanges())
        {
            glfwSetWindowShouldClose(window.GetHandle(), GLFW_FALSE);
            requestExit();
        }
    });

    uiManager.SetFileCallbacks({
        [&]()
        {
            requestWithUnsavedGuard(
                "You have unsaved changes. Save project before opening another PLY?",
                [&]() { openFileDialogRequested = true; });
        },
        [&]()
        {
            requestWithUnsavedGuard(
                "You have unsaved changes. Save project before opening another project?",
                [&]() { openProjectDialogRequested = true; });
        },
        [&]() { saveProjectRequested = true; },
        [&]() { saveProjectAsRequested = true; },
        [&]() { exportPlyDialogRequested = true; },
        [&]() { requestExit(); },
        [&]() { return sceneLoaded; },
        [&]() { return isBusy(); },
    });
    uiManager.SetEditCallbacks({
        [&]() { splatEditor.QueueUndo(); },
        [&]() { splatEditor.QueueRedo(); },
        [&]() { return splatEditor.CanUndo(); },
        [&]() { return splatEditor.CanRedo(); },
    });
    auto* viewportPanel = uiManager.RegisterPanel<gs::ui::ViewportPanel>();
    viewportPanel->SetEditorContext(&splatEditor, &toolManager);
    viewportPanel->SetPhysicsContext(&fpsController, &voxelGrid, toggleFPSMode);
    uiManager.RegisterPanel<gs::ui::ScenePanel>(sceneInfo);
    auto* inspectorPanel = uiManager.RegisterPanel<gs::ui::InspectorPanel>(renderSettings, camera);
    inspectorPanel->SetEditorContext(&splatEditor, &toolManager);
    inspectorPanel->SetPhysicsContext(&fpsController, &voxelGrid, &voxelSettings, toggleFPSMode, rebuildVoxels);
    auto* statsPanel = uiManager.RegisterPanel<gs::ui::StatsPanel>();

    float lastTime = (float)glfwGetTime();
    PushConstant prevPc{};
    bool hasPreprocessed = false;
    bool prevTabDown = false;
    bool prevEscDown = false;

    while (!window.ShouldClose())
    {
        float currentTime = (float)glfwGetTime();
        float deltaTime = std::max(0.0001f, currentTime - lastTime);
        lastTime = currentTime;

        glfwPollEvents();

        if (openFileDialogRequested)
        {
            openFileDialogRequested = false;
            std::string selectedPath = gs::utils::OpenPLYFileDialog();
            if (!selectedPath.empty())
            {
                pendingProjectData.reset();
                startAsyncLoad(selectedPath);
            }
        }

        if (openProjectDialogRequested)
        {
            openProjectDialogRequested = false;
            std::string selectedPath = gs::utils::OpenProjectFileDialog();
            if (!selectedPath.empty())
                openProject(selectedPath);
        }

        if (saveProjectRequested)
        {
            saveProjectRequested = false;
            saveProject(false);
        }

        if (saveProjectAsRequested)
        {
            saveProjectAsRequested = false;
            saveProject(true);
        }

        if (exportPlyDialogRequested)
        {
            exportPlyDialogRequested = false;
            std::string defaultName = sceneInfo.fileName.empty()
                ? "export.ply"
                : std::filesystem::path(sceneInfo.fileName).stem().string() + "_edited.ply";
            std::string selectedPath = gs::utils::SavePLYFileDialog(defaultName);
            if (!selectedPath.empty())
                startAsyncExport(selectedPath);
        }

        if (exportState.finished.load(std::memory_order_acquire))
        {
            if (exportThread.joinable())
                exportThread.join();
            exportState.finished.store(false, std::memory_order_relaxed);
            exportState.isExporting.store(false, std::memory_order_release);

            if (exportState.hasError.load(std::memory_order_acquire))
            {
                std::lock_guard<std::mutex> lock(exportState.mutex);
                setStatus("Export failed: " + exportState.errorMessage, true);
            }
            else
            {
                gs::ExportStats stats{};
                std::string outName;
                {
                    std::lock_guard<std::mutex> lock(exportState.mutex);
                    stats = exportState.stats;
                    outName = std::filesystem::path(exportState.outputPath).filename().string();
                }
                setStatus(
                    "Exported " + std::to_string(stats.exportedCount) + " splats to " + outName +
                    " (skipped " + std::to_string(stats.skippedDeleted) + " deleted)",
                    false);
            }
        }

        if (loadState.readyToUpload.load(std::memory_order_acquire))
        {
            if (loadThread.joinable())
                loadThread.join();
            loadState.readyToUpload.store(false, std::memory_order_relaxed);

            if (!loadState.hasError.load(std::memory_order_acquire))
            {
                if (sceneLoaded)
                    device.waitIdle();

                {
                    std::lock_guard<std::mutex> lock(loadState.mutex);
                    scene = std::move(loadState.scene);
                    voxelGrid = std::move(loadState.voxelGrid);
                }

                const auto& gaussians = scene.gaussians;
                const auto& shData = scene.sh;

                nvrhi::BufferDesc gbDesc;
                gbDesc.byteSize = std::max<size_t>(1, gaussians.size()) * sizeof(gs::Gaussian);
                gbDesc.structStride = sizeof(gs::Gaussian);
                gbDesc.initialState = nvrhi::ResourceStates::ShaderResource;
                gbDesc.keepInitialState = true;
                gaussianBuffer = nvrhiDevice->createBuffer(gbDesc);

                nvrhi::BufferDesc shDesc;
                shDesc.byteSize = std::max<size_t>(1, shData.size()) * sizeof(gs::SHData);
                shDesc.structStride = sizeof(float);
                shDesc.initialState = nvrhi::ResourceStates::ShaderResource;
                shDesc.keepInitialState = true;
                shBuffer = nvrhiDevice->createBuffer(shDesc);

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
                splatDataBuffer = nvrhiDevice->createBuffer(splatDesc);

                gpuSorter = std::make_unique<gs::GPUSorter>(nvrhiDevice, static_cast<uint32_t>(gaussians.size()), indirectBuffer);
                splatEditor.OnSceneLoaded(gaussianBuffer, static_cast<uint32_t>(gaussians.size()));
                splatEditor.SetPickSceneBuffers(splatDataBuffer.Get(), gpuSorter->GetSortedIndicesBuffer(), indirectBuffer.Get());

                nvrhi::BindingSetDesc preprocessSetDesc;
                preprocessSetDesc.addItem(nvrhi::BindingSetItem::PushConstants(0, sizeof(PushConstant)));
                preprocessSetDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_SRV(0, gaussianBuffer));
                preprocessSetDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_SRV(1, shBuffer));
                preprocessSetDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_UAV(2, splatDataBuffer));
                preprocessSetDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_UAV(3, gpuSorter->GetKeysBuffer()));
                preprocessSetDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_UAV(4, gpuSorter->GetValsBuffer()));
                preprocessSetDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_UAV(5, indirectBuffer));
                preprocessSetDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_SRV(6, splatEditor.GetStateBuffer()));
                preprocessBindingSet = nvrhiDevice->createBindingSet(preprocessSetDesc, preprocessLayout);

                nvrhi::BindingSetDesc setDesc;
                setDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_SRV(0, splatDataBuffer));
                setDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_SRV(1, gpuSorter->GetSortedIndicesBuffer()));
                bindingSet = nvrhiDevice->createBindingSet(setDesc, bindingLayout);

                pc.count = static_cast<uint32_t>(gaussians.size());
                renderSettings.shDegree = scene.shDegree;
                renderSettings.maxShDegree = scene.shDegree;
                sceneInfo.gaussianCount = gaussians.size();
                sceneInfo.shDegree = scene.shDegree;
                hasPreprocessed = false;
                sceneLoaded = true;
                fpsController.OnSceneLoaded(currentModel);

                if (pendingProjectData.has_value())
                {
                    const auto& proj = *pendingProjectData;
                    camera.SetPosition(proj.cameraPos);
                    camera.SetYawPitch(proj.cameraYaw, proj.cameraPitch);
                    cameraController.ClearOrbitTarget();

                    renderSettings.rotationSpeed = proj.renderSettings.rotationSpeed;
                    renderSettings.modelScale = proj.renderSettings.modelScale;
                    renderSettings.gaussianScale = proj.renderSettings.gaussianScale;
                    renderSettings.shDegree = std::clamp(proj.renderSettings.shDegree, 0, scene.shDegree);
                    renderSettings.maxShDegree = scene.shDegree;

                    splatEditor.SetXRay(proj.xray);
                    measureTool->LoadSerializedData(
                        proj.distances,
                        proj.polylines,
                        proj.angles,
                        proj.measureUnitScale,
                        proj.measureUnitIndex,
                        proj.measureShowComponents);
                    savedMeasureRevision = measureTool->GetRevision();

                    if (proj.sourceGaussianCount == gaussians.size())
                    {
                        std::vector<uint32_t> states(gaussians.size(), 0u);
                        gs::ProjectFile::DecodeStateRanges(static_cast<uint32_t>(gaussians.size()), proj.deletedRanges, gs::editor::StateDeleted, states);
                        gs::ProjectFile::DecodeStateRanges(static_cast<uint32_t>(gaussians.size()), proj.hiddenRanges, gs::editor::StateHidden, states);
                        splatEditor.UploadState(states);
                        setStatus("Loaded project: " + std::filesystem::path(currentProjectPath).filename().string(), false);
                    }
                    else
                    {
                        setStatus("Project loaded, but PLY count changed; edit mask skipped.", true, 8.0f);
                    }

                    pendingProjectData.reset();
                }
                else
                {
                    currentProjectPath.clear();
                    measureTool->ClearMeasurements();
                    savedMeasureRevision = measureTool->GetRevision();
                }
            }
            else if (pendingProjectData.has_value())
            {
                std::lock_guard<std::mutex> lock(loadState.mutex);
                setStatus("Project load failed: " + loadState.errorMessage, true);
                pendingProjectData.reset();
            }

            loadState.progress.store(1.0f, std::memory_order_relaxed);
            loadState.isLoading.store(false, std::memory_order_release);
        }

        const bool isLoading = loadState.isLoading.load(std::memory_order_acquire);
        const float loadProgress = loadState.progress.load(std::memory_order_relaxed);
        std::string loadStage;
        std::string loadError;
        if (isLoading || loadState.hasError.load(std::memory_order_acquire))
        {
            std::lock_guard<std::mutex> lock(loadState.mutex);
            loadStage = loadState.stage;
            loadError = loadState.errorMessage;
        }

        sceneInfo.isLoading = isLoading;
        sceneInfo.loadProgress = loadProgress;
        viewportPanel->SetLoadingState(isLoading, loadProgress, loadStage, sceneInfo.fileName, loadError);

        const bool tabDown = glfwGetKey(window.GetHandle(), GLFW_KEY_TAB) == GLFW_PRESS;
        const bool escDown = glfwGetKey(window.GetHandle(), GLFW_KEY_ESCAPE) == GLFW_PRESS;
        const bool tabPressed = tabDown && !prevTabDown;
        const bool escPressed = escDown && !prevEscDown;
        prevTabDown = tabDown;
        prevEscDown = escDown;

        if (tabPressed && !ImGui::GetIO().WantTextInput)
            toggleFPSMode();
        if (escPressed && fpsController.IsActive())
            fpsController.Exit();

        float t = (float)glfwGetTime();
        currentModel = glm::rotate(glm::mat4(1.0f), t * renderSettings.rotationSpeed, glm::vec3(0.0f, 1.0f, 0.0f));
        currentModel = glm::scale(currentModel, glm::vec3(renderSettings.modelScale));

        if (fpsController.IsActive())
            fpsController.OnUpdate(deltaTime, currentModel);
        else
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

        const glm::mat4& model = currentModel;

        float aspect = static_cast<float>(vpWidth) / static_cast<float>(vpHeight);
        glm::mat4 modelView = camera.View() * model;
        glm::mat4 proj = camera.Proj(aspect);
        viewportPanel->SetCameraMatrices(model, modelView, proj);
        glm::vec3 camPosLocal = glm::vec3(glm::inverse(model) * glm::vec4(camera.GetPosition(), 1.0f));

        pc.modelView = modelView;
        pc.proj = glm::vec4(proj[0][0], proj[1][1], proj[2][2], proj[3][2]);
        pc.camPos = glm::vec4(camPosLocal, 0.0f);
        pc.viewport = glm::vec2(static_cast<float>(vpWidth), static_cast<float>(vpHeight));
        pc.scaleMod = renderSettings.gaussianScale;
        pc.shDegree = renderSettings.shDegree;

        if (sceneLoaded && !scene.gaussians.empty())
        {
            if (splatEditor.HasPendingSpatialEditsRequiringDepth() && hasPreprocessed)
            {
                nvrhi::utils::ClearDepthStencilAttachment(cmd, depthOnlyFramebuffer, 1.0f, 0);
                nvrhi::GraphicsState depthState;
                depthState.pipeline = depthOnlyPipeline;
                depthState.framebuffer = depthOnlyFramebuffer;
                depthState.addBindingSet(bindingSet);
                depthState.setIndirectParams(indirectBuffer);
                depthState.viewport.addViewportAndScissorRect(nvrhi::Viewport(static_cast<float>(vpWidth), static_cast<float>(vpHeight)));
                cmd->setGraphicsState(depthState);
                cmd->drawIndirect(0, 1);
            }

            if (splatEditor.HasPendingDepthPick() && hasPreprocessed)
            {
                splatEditor.ExecuteDepthPick(cmd);
            }

            if (splatEditor.ExecutePendingEdits(cmd, modelView, pc.proj, pc.viewport))
                hasPreprocessed = false;
        }

        if (sceneLoaded && !scene.gaussians.empty() && (!hasPreprocessed || std::memcmp(&pc, &prevPc, sizeof(PushConstant)) != 0))
        {
            const uint32_t initIndirect[14] = { 4u, 0u, 0u, 0u, 0u, 1u, 1u, 0u, 1u, 1u, 0u, 1u, 1u, 0u };
            cmd->writeBuffer(indirectBuffer, initIndirect, sizeof(initIndirect));

            nvrhi::ComputeState prepState;
            prepState.pipeline = preprocessPipeline;
            prepState.addBindingSet(preprocessBindingSet);
            cmd->setComputeState(prepState);
            cmd->setPushConstants(&pc, sizeof(PushConstant));
            cmd->dispatch((static_cast<uint32_t>(scene.gaussians.size()) + 255u) / 256u);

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

        if (sceneLoaded && !scene.gaussians.empty())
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

        statsPanel->PushFrameSample(deltaTime, scene.gaussians.size(), vpWidth, vpHeight);

        if (statusMessageTimer > 0.0f)
        {
            statusMessageTimer = std::max(0.0f, statusMessageTimer - deltaTime);
            if (statusMessageTimer == 0.0f)
            {
                statusMessage.clear();
                statusIsError = false;
            }
        }

        const bool isExporting = exportState.isExporting.load(std::memory_order_acquire);
        const float exportProgress = exportState.progress.load(std::memory_order_relaxed);
        std::string exportStage;
        if (isExporting)
        {
            std::lock_guard<std::mutex> lock(exportState.mutex);
            exportStage = exportState.stage;
        }

        const bool dirty = hasUnsavedChanges();
        std::string displayName;
        if (!currentProjectPath.empty())
            displayName = std::filesystem::path(currentProjectPath).filename().string();
        else if (!sceneInfo.fileName.empty())
            displayName = sceneInfo.fileName;

        std::string desiredTitle = "Guassia";
        if (!displayName.empty())
            desiredTitle += " - " + displayName;
        if (dirty)
            desiredTitle += "*";
        if (desiredTitle != lastWindowTitle)
        {
            window.SetTitle(desiredTitle);
            lastWindowTitle = desiredTitle;
        }

        gs::ui::StatusBarInfo statusInfo;
        statusInfo.fps = 1.0f / deltaTime;
        statusInfo.frameTimeMs = deltaTime * 1000.0f;
        statusInfo.gaussianCount = scene.gaussians.size();
        statusInfo.viewportWidth = vpWidth;
        statusInfo.viewportHeight = vpHeight;
        statusInfo.isLoading = isLoading || isExporting;
        statusInfo.loadProgress = isExporting ? exportProgress : loadProgress;
        statusInfo.loadStage = isExporting ? exportStage : loadStage;
        statusInfo.statusMessage = statusMessage;
        statusInfo.statusIsError = statusIsError;
        statusInfo.isDirty = dirty;

        uiManager.Render(statusInfo);

        nvrhi::utils::ClearColorAttachment(cmd, currentFB, 0, nvrhi::Color(0.075f, 0.082f, 0.094f, 1.0f));
        imguiRenderer.Render(cmd, currentFB);

        renderer.EndFrame();
        splatEditor.NotifyDepthPickSubmitted();
    }

    loadState.cancelRequested.store(true, std::memory_order_relaxed);
    if (loadThread.joinable())
        loadThread.join();

    exportState.cancelRequested.store(true, std::memory_order_relaxed);
    if (exportThread.joinable())
        exportThread.join();

    device.waitIdle();
    imguiRenderer.ClearTextureCache();
    splatEditor.Shutdown();
    gpuSorter.reset();
    blitPipeline = nullptr;
    depthOnlyPipeline = nullptr;
    graphicsPipeline = nullptr;
    blitBindingSet = nullptr;
    blitBindingLayout = nullptr;
    blitSampler = nullptr;
    viewportFramebuffer = nullptr;
    depthOnlyFramebuffer = nullptr;
    hdrFramebuffer = nullptr;
    viewportColor = nullptr;
    viewportDepth = nullptr;
    hdrColor = nullptr;
    blitPS = nullptr;
    blitVS = nullptr;
    depthFragShader = nullptr;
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
