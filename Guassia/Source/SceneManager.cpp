#include "SceneManager.h"
#include "GraphicsContext.h"
#include "Logger.h"
#include "Utils.h"
#include "nvrhi/utils.h"
#include "nvrhi/vulkan.h"
#include <algorithm>
#include <cstring>

namespace gs {

void SceneManager::Initialize(
    GraphicsContext& context,
    const std::filesystem::path& shaderDir,
    const nvrhi::FramebufferInfo& hdrFbInfo,
    const nvrhi::FramebufferInfo& depthFbInfo,
    const nvrhi::FramebufferInfo& viewportFbInfo)
{
    m_Device = context.GetNVRHIDevice();

    m_VertexShader = utils::LoadShader(m_Device, shaderDir / "cube.vert.spv", nvrhi::ShaderType::Vertex);
    m_FragmentShader = utils::LoadShader(m_Device, shaderDir / "cube.frag.spv", nvrhi::ShaderType::Pixel);
    m_DepthFragShader = utils::LoadShader(m_Device, shaderDir / "splat_depth.frag.spv", nvrhi::ShaderType::Pixel);
    m_BlitVS = utils::LoadShader(m_Device, shaderDir / "blit.vert.spv", nvrhi::ShaderType::Vertex);
    m_BlitPS = utils::LoadShader(m_Device, shaderDir / "blit.frag.spv", nvrhi::ShaderType::Pixel);
    m_PreprocessShader = utils::LoadShader(m_Device, shaderDir / "preprocess.comp.spv", nvrhi::ShaderType::Compute);
    m_PrepareSortShader = utils::LoadShader(m_Device, shaderDir / "prepare_sort.comp.spv", nvrhi::ShaderType::Compute);

    nvrhi::BufferDesc indirectDesc;
    indirectDesc.byteSize = 14 * sizeof(uint32_t);
    indirectDesc.structStride = sizeof(uint32_t);
    indirectDesc.canHaveUAVs = true;
    indirectDesc.isDrawIndirectArgs = true;
    indirectDesc.initialState = nvrhi::ResourceStates::IndirectArgument;
    indirectDesc.keepInitialState = true;
    m_IndirectBuffer = m_Device->createBuffer(indirectDesc);

    nvrhi::BufferDesc cropDesc;
    cropDesc.byteSize = sizeof(CropUniformData);
    cropDesc.isConstantBuffer = true;
    cropDesc.initialState = nvrhi::ResourceStates::ConstantBuffer;
    cropDesc.keepInitialState = true;
    m_CropUniformBuffer = m_Device->createBuffer(cropDesc);

    nvrhi::VulkanBindingOffsets zeroOffsets = nvrhi::VulkanBindingOffsets()
        .setShaderResourceOffset(0)
        .setSamplerOffset(0)
        .setConstantBufferOffset(0)
        .setUnorderedAccessViewOffset(0);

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
    preprocessLayoutDesc.addItem(nvrhi::BindingLayoutItem::ConstantBuffer(7));
    m_PreprocessLayout = m_Device->createBindingLayout(preprocessLayoutDesc);

    nvrhi::ComputePipelineDesc preprocessPipeDesc;
    preprocessPipeDesc.CS = m_PreprocessShader;
    preprocessPipeDesc.addBindingLayout(m_PreprocessLayout);
    m_PreprocessPipeline = m_Device->createComputePipeline(preprocessPipeDesc);

    nvrhi::BindingLayoutDesc prepareSortLayoutDesc;
    prepareSortLayoutDesc.visibility = nvrhi::ShaderType::Compute;
    prepareSortLayoutDesc.bindingOffsets = zeroOffsets;
    prepareSortLayoutDesc.addItem(nvrhi::BindingLayoutItem::StructuredBuffer_UAV(0));
    m_PrepareSortLayout = m_Device->createBindingLayout(prepareSortLayoutDesc);

    nvrhi::ComputePipelineDesc prepareSortPipeDesc;
    prepareSortPipeDesc.CS = m_PrepareSortShader;
    prepareSortPipeDesc.addBindingLayout(m_PrepareSortLayout);
    m_PrepareSortPipeline = m_Device->createComputePipeline(prepareSortPipeDesc);

    nvrhi::BindingSetDesc prepareSortSetDesc;
    prepareSortSetDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_UAV(0, m_IndirectBuffer));
    m_PrepareSortBindingSet = m_Device->createBindingSet(prepareSortSetDesc, m_PrepareSortLayout);

    nvrhi::BindingLayoutDesc drawLayoutDesc;
    drawLayoutDesc.visibility = nvrhi::ShaderType::Vertex;
    drawLayoutDesc.bindingOffsets = zeroOffsets;
    drawLayoutDesc.addItem(nvrhi::BindingLayoutItem::StructuredBuffer_SRV(0));
    drawLayoutDesc.addItem(nvrhi::BindingLayoutItem::StructuredBuffer_SRV(1));
    m_DrawLayout = m_Device->createBindingLayout(drawLayoutDesc);

    nvrhi::SamplerDesc samplerDesc;
    samplerDesc.addressU = nvrhi::SamplerAddressMode::Clamp;
    samplerDesc.addressV = nvrhi::SamplerAddressMode::Clamp;
    samplerDesc.addressW = nvrhi::SamplerAddressMode::Clamp;
    samplerDesc.minFilter = true;
    samplerDesc.magFilter = true;
    m_BlitSampler = m_Device->createSampler(samplerDesc);

    nvrhi::BindingLayoutDesc blitLayoutDesc;
    blitLayoutDesc.visibility = nvrhi::ShaderType::Pixel;
    blitLayoutDesc.bindingOffsets = zeroOffsets;
    blitLayoutDesc.addItem(nvrhi::BindingLayoutItem::Texture_SRV(0));
    blitLayoutDesc.addItem(nvrhi::BindingLayoutItem::Sampler(1));
    m_BlitBindingLayout = m_Device->createBindingLayout(blitLayoutDesc);

    nvrhi::GraphicsPipelineDesc pipelineDesc;
    pipelineDesc.VS = m_VertexShader;
    pipelineDesc.PS = m_FragmentShader;
    pipelineDesc.inputLayout = nullptr;
    pipelineDesc.primType = nvrhi::PrimitiveType::TriangleStrip;
    pipelineDesc.addBindingLayout(m_DrawLayout);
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
    m_GraphicsPipeline = m_Device->createGraphicsPipeline(pipelineDesc, hdrFbInfo);

    nvrhi::GraphicsPipelineDesc depthPipeDesc;
    depthPipeDesc.VS = m_VertexShader;
    depthPipeDesc.PS = m_DepthFragShader;
    depthPipeDesc.inputLayout = nullptr;
    depthPipeDesc.primType = nvrhi::PrimitiveType::TriangleStrip;
    depthPipeDesc.addBindingLayout(m_DrawLayout);
    depthPipeDesc.renderState.rasterState.cullMode = nvrhi::RasterCullMode::None;
    depthPipeDesc.renderState.rasterState.frontCounterClockwise = true;
    depthPipeDesc.renderState.depthStencilState.depthTestEnable = true;
    depthPipeDesc.renderState.depthStencilState.depthWriteEnable = true;
    depthPipeDesc.renderState.depthStencilState.depthFunc = nvrhi::ComparisonFunc::Less;
    m_DepthOnlyPipeline = m_Device->createGraphicsPipeline(depthPipeDesc, depthFbInfo);

    nvrhi::GraphicsPipelineDesc blitPipeDesc;
    blitPipeDesc.VS = m_BlitVS;
    blitPipeDesc.PS = m_BlitPS;
    blitPipeDesc.inputLayout = nullptr;
    blitPipeDesc.primType = nvrhi::PrimitiveType::TriangleList;
    blitPipeDesc.addBindingLayout(m_BlitBindingLayout);
    blitPipeDesc.renderState.rasterState.cullMode = nvrhi::RasterCullMode::None;
    blitPipeDesc.renderState.depthStencilState.depthTestEnable = false;
    blitPipeDesc.renderState.depthStencilState.depthWriteEnable = false;
    blitPipeDesc.renderState.blendState.targets[0].blendEnable = false;
    m_BlitPipeline = m_Device->createGraphicsPipeline(blitPipeDesc, viewportFbInfo);
}

void SceneManager::CancelAllJobs()
{
    m_LoadState.cancelRequested.store(true, std::memory_order_relaxed);
    if (m_LoadThread.joinable())
        m_LoadThread.join();

    m_ExportState.cancelRequested.store(true, std::memory_order_relaxed);
    if (m_ExportThread.joinable())
        m_ExportThread.join();
}

void SceneManager::Shutdown()
{
    CancelAllJobs();
    m_GPUSorter.reset();
    m_BlitPipeline = nullptr;
    m_DepthOnlyPipeline = nullptr;
    m_GraphicsPipeline = nullptr;
    m_BlitBindingLayout = nullptr;
    m_BlitSampler = nullptr;
    m_BlitPS = nullptr;
    m_BlitVS = nullptr;
    m_DepthFragShader = nullptr;
    m_FragmentShader = nullptr;
    m_VertexShader = nullptr;
    m_PrepareSortBindingSet = nullptr;
    m_PrepareSortPipeline = nullptr;
    m_PrepareSortLayout = nullptr;
    m_PrepareSortShader = nullptr;
    m_PreprocessBindingSet = nullptr;
    m_PreprocessPipeline = nullptr;
    m_PreprocessLayout = nullptr;
    m_PreprocessShader = nullptr;
    m_CropUniformBuffer = nullptr;
    m_IndirectBuffer = nullptr;
    m_SplatDataBuffer = nullptr;
    m_SHBuffer = nullptr;
    m_GaussianBuffer = nullptr;
    m_DrawBindingSet = nullptr;
    m_DrawLayout = nullptr;
    m_Device = nullptr;
}

void SceneManager::StartAsyncLoad(
    const std::string& path,
    const physics::VoxelBuildSettings& voxelSettings,
    editor::SplatEditor& /*editor*/)
{
    if (path.empty())
        return;

    GS_LOG_INFO("Starting async PLY load: " + path);

    m_LoadState.cancelRequested.store(true, std::memory_order_relaxed);
    if (m_LoadThread.joinable())
        m_LoadThread.join();

    m_LoadState.cancelRequested.store(false, std::memory_order_relaxed);
    m_LoadState.readyToUpload.store(false, std::memory_order_relaxed);
    m_LoadState.hasError.store(false, std::memory_order_relaxed);
    m_LoadState.progress.store(0.0f, std::memory_order_relaxed);
    m_LoadState.isLoading.store(true, std::memory_order_release);
    {
        std::lock_guard<std::mutex> lock(m_LoadState.mutex);
        m_LoadState.stage = "Starting...";
        m_LoadState.errorMessage.clear();
        m_LoadState.filePath = path;
        m_LoadState.scene = {};
        m_LoadState.voxelGrid.Clear();
    }

    const physics::VoxelBuildSettings buildSettingsCopy = voxelSettings;
    m_LoadThread = std::thread([this, path, buildSettingsCopy]()
    {
        try
        {
            auto loadedScene = PLYLoader::LoadGaussianData(
                path,
                [this](float progress, const std::string& stage)
                {
                    m_LoadState.progress.store(progress, std::memory_order_relaxed);
                    std::lock_guard<std::mutex> lock(m_LoadState.mutex);
                    m_LoadState.stage = stage;
                },
                &m_LoadState.cancelRequested);

            if (!m_LoadState.cancelRequested.load(std::memory_order_relaxed))
            {
                {
                    m_LoadState.progress.store(0.92f, std::memory_order_relaxed);
                    std::lock_guard<std::mutex> lock(m_LoadState.mutex);
                    m_LoadState.stage = "Building collision voxels...";
                }

                physics::VoxelGrid builtVoxels;
                builtVoxels.Build(loadedScene.gaussians, buildSettingsCopy, &m_LoadState.cancelRequested);

                if (!m_LoadState.cancelRequested.load(std::memory_order_relaxed))
                {
                    std::lock_guard<std::mutex> lock(m_LoadState.mutex);
                    m_LoadState.scene = std::move(loadedScene);
                    m_LoadState.voxelGrid = std::move(builtVoxels);
                    m_LoadState.progress.store(0.95f, std::memory_order_relaxed);
                    m_LoadState.stage = "Uploading to GPU...";
                }
            }
        }
        catch (const std::exception& e)
        {
            if (!m_LoadState.cancelRequested.load(std::memory_order_relaxed))
            {
                GS_LOG_ERROR("PLY load failed (" + path + "): " + e.what());
                std::lock_guard<std::mutex> lock(m_LoadState.mutex);
                m_LoadState.errorMessage = e.what();
                m_LoadState.hasError.store(true, std::memory_order_release);
            }
        }
        m_LoadState.readyToUpload.store(true, std::memory_order_release);
    });
}

bool SceneManager::StartAsyncExport(
    const std::string& path,
    const std::vector<uint32_t>& states,
    const ExportOptions& options,
    std::string& outError)
{
    outError.clear();
    if (path.empty() || !m_SceneLoaded || IsBusy())
    {
        outError = "Cannot export right now.";
        return false;
    }

    GS_LOG_INFO("Starting async PLY export: " + path);

    if (m_ExportThread.joinable())
        m_ExportThread.join();

    m_ExportState.cancelRequested.store(false, std::memory_order_relaxed);
    m_ExportState.finished.store(false, std::memory_order_relaxed);
    m_ExportState.hasError.store(false, std::memory_order_relaxed);
    m_ExportState.progress.store(0.0f, std::memory_order_relaxed);
    m_ExportState.isExporting.store(true, std::memory_order_release);
    {
        std::lock_guard<std::mutex> lock(m_ExportState.mutex);
        m_ExportState.stage = "Preparing export...";
        m_ExportState.errorMessage.clear();
        m_ExportState.outputPath = path;
        m_ExportState.stats = {};
    }

    m_ExportThread = std::thread([this, path, states, options]()
    {
        try
        {
            auto stats = PLYLoader::SaveGaussianData(
                path,
                m_Scene,
                &states,
                [this](float progress, const std::string& stage)
                {
                    m_ExportState.progress.store(progress, std::memory_order_relaxed);
                    std::lock_guard<std::mutex> lock(m_ExportState.mutex);
                    m_ExportState.stage = stage;
                },
                &m_ExportState.cancelRequested,
                options);

            if (!m_ExportState.cancelRequested.load(std::memory_order_relaxed))
            {
                std::lock_guard<std::mutex> lock(m_ExportState.mutex);
                m_ExportState.stats = stats;
            }
        }
        catch (const std::exception& e)
        {
            if (!m_ExportState.cancelRequested.load(std::memory_order_relaxed))
            {
                GS_LOG_ERROR("PLY export failed (" + path + "): " + e.what());
                std::lock_guard<std::mutex> lock(m_ExportState.mutex);
                m_ExportState.errorMessage = e.what();
                m_ExportState.hasError.store(true, std::memory_order_release);
            }
        }
        m_ExportState.finished.store(true, std::memory_order_release);
    });
    return true;
}

bool SceneManager::PollAsyncLoad(
    GraphicsContext& context,
    editor::SplatEditor& splatEditor,
    physics::VoxelGrid& outVoxelGrid,
    std::string& outFilePath,
    std::string& outFileName,
    bool& outHasError,
    std::string& outErrorMsg)
{
    outHasError = false;
    outErrorMsg.clear();

    if (!m_LoadState.readyToUpload.load(std::memory_order_acquire))
        return false;

    if (m_LoadThread.joinable())
        m_LoadThread.join();
    m_LoadState.readyToUpload.store(false, std::memory_order_relaxed);

    if (m_LoadState.hasError.load(std::memory_order_acquire))
    {
        std::lock_guard<std::mutex> lock(m_LoadState.mutex);
        outHasError = true;
        outErrorMsg = m_LoadState.errorMessage;
        m_LoadState.progress.store(1.0f, std::memory_order_relaxed);
        m_LoadState.isLoading.store(false, std::memory_order_release);
        return false;
    }

    if (m_SceneLoaded)
        context.GetDevice().waitIdle();

    {
        std::lock_guard<std::mutex> lock(m_LoadState.mutex);
        m_Scene = std::move(m_LoadState.scene);
        outVoxelGrid = std::move(m_LoadState.voxelGrid);
        outFilePath = m_LoadState.filePath;
        outFileName = std::filesystem::path(outFilePath).filename().string();
    }

    const auto& gaussians = m_Scene.gaussians;
    const auto& shData = m_Scene.sh;

    nvrhi::BufferDesc gbDesc;
    gbDesc.byteSize = std::max<size_t>(1, gaussians.size()) * sizeof(Gaussian);
    gbDesc.structStride = sizeof(Gaussian);
    gbDesc.initialState = nvrhi::ResourceStates::ShaderResource;
    gbDesc.keepInitialState = true;
    m_GaussianBuffer = m_Device->createBuffer(gbDesc);

    nvrhi::BufferDesc shDesc;
    shDesc.byteSize = std::max<size_t>(1, shData.size()) * sizeof(SHData);
    shDesc.structStride = sizeof(float);
    shDesc.initialState = nvrhi::ResourceStates::ShaderResource;
    shDesc.keepInitialState = true;
    m_SHBuffer = m_Device->createBuffer(shDesc);

    if (!m_GaussianBuffer || !m_SHBuffer)
    {
        outHasError = true;
        outErrorMsg = "Failed to allocate GPU buffers for scene (insufficient VRAM?).";
        GS_LOG_ERROR(outErrorMsg);
        m_LoadState.progress.store(1.0f, std::memory_order_relaxed);
        m_LoadState.isLoading.store(false, std::memory_order_release);
        return false;
    }

    if (!gaussians.empty())
    {
        nvrhi::CommandListHandle uploadCmd = m_Device->createCommandList();
        uploadCmd->open();
        uploadCmd->writeBuffer(m_GaussianBuffer, gaussians.data(), gaussians.size() * sizeof(Gaussian));
        uploadCmd->writeBuffer(m_SHBuffer, shData.data(), shData.size() * sizeof(SHData));
        uploadCmd->close();
        m_Device->executeCommandList(uploadCmd);
        m_Device->waitForIdle();
    }

    nvrhi::BufferDesc splatDesc;
    splatDesc.byteSize = std::max<size_t>(1, gaussians.size()) * (12 * sizeof(float));
    splatDesc.structStride = 12 * sizeof(float);
    splatDesc.canHaveUAVs = true;
    splatDesc.initialState = nvrhi::ResourceStates::UnorderedAccess;
    splatDesc.keepInitialState = true;
    m_SplatDataBuffer = m_Device->createBuffer(splatDesc);

    m_GPUSorter = std::make_unique<GPUSorter>(m_Device, static_cast<uint32_t>(gaussians.size()), m_IndirectBuffer);
    splatEditor.OnSceneLoaded(m_GaussianBuffer, static_cast<uint32_t>(gaussians.size()));
    splatEditor.SetPickSceneBuffers(m_SplatDataBuffer.Get(), m_GPUSorter->GetSortedIndicesBuffer(), m_IndirectBuffer.Get());

    nvrhi::BindingSetDesc preprocessSetDesc;
    preprocessSetDesc.addItem(nvrhi::BindingSetItem::PushConstants(0, sizeof(PushConstant)));
    preprocessSetDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_SRV(0, m_GaussianBuffer));
    preprocessSetDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_SRV(1, m_SHBuffer));
    preprocessSetDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_UAV(2, m_SplatDataBuffer));
    preprocessSetDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_UAV(3, m_GPUSorter->GetKeysBuffer()));
    preprocessSetDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_UAV(4, m_GPUSorter->GetValsBuffer()));
    preprocessSetDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_UAV(5, m_IndirectBuffer));
    preprocessSetDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_SRV(6, splatEditor.GetStateBuffer()));
    preprocessSetDesc.addItem(nvrhi::BindingSetItem::ConstantBuffer(7, m_CropUniformBuffer));
    m_PreprocessBindingSet = m_Device->createBindingSet(preprocessSetDesc, m_PreprocessLayout);

    nvrhi::BindingSetDesc drawSetDesc;
    drawSetDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_SRV(0, m_SplatDataBuffer));
    drawSetDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_SRV(1, m_GPUSorter->GetSortedIndicesBuffer()));
    m_DrawBindingSet = m_Device->createBindingSet(drawSetDesc, m_DrawLayout);

    m_PushConstant.count = static_cast<uint32_t>(gaussians.size());
    m_HasPreprocessed = false;
    m_SceneLoaded = true;

    if (!gaussians.empty())
    {
        glm::vec3 bMin(gaussians[0].pos[0], gaussians[0].pos[1], gaussians[0].pos[2]);
        glm::vec3 bMax = bMin;
        for (const auto& g : gaussians)
        {
            bMin.x = std::min(bMin.x, g.pos[0]);
            bMin.y = std::min(bMin.y, g.pos[1]);
            bMin.z = std::min(bMin.z, g.pos[2]);
            bMax.x = std::max(bMax.x, g.pos[0]);
            bMax.y = std::max(bMax.y, g.pos[1]);
            bMax.z = std::max(bMax.z, g.pos[2]);
        }
        m_BoundsMin = bMin;
        m_BoundsMax = bMax;
        m_HasBounds = true;
    }
    else
    {
        m_HasBounds = false;
    }

    GS_LOG_INFO("Loaded scene: " + outFileName + " (" + std::to_string(gaussians.size()) + " gaussians, SH" + std::to_string(m_Scene.shDegree) + ")");

    m_LoadState.progress.store(1.0f, std::memory_order_relaxed);
    m_LoadState.isLoading.store(false, std::memory_order_release);
    return true;
}

std::optional<ExportCompletion> SceneManager::PollAsyncExport()
{
    if (!m_ExportState.finished.load(std::memory_order_acquire))
        return std::nullopt;

    if (m_ExportThread.joinable())
        m_ExportThread.join();
    m_ExportState.finished.store(false, std::memory_order_relaxed);
    m_ExportState.isExporting.store(false, std::memory_order_release);

    ExportCompletion res;
    res.hasError = m_ExportState.hasError.load(std::memory_order_acquire);
    std::lock_guard<std::mutex> lock(m_ExportState.mutex);
    res.errorMessage = m_ExportState.errorMessage;
    res.outputPath = m_ExportState.outputPath;
    res.stats = m_ExportState.stats;
    return res;
}

LoadStatusSnapshot SceneManager::GetStatusSnapshot() const
{
    LoadStatusSnapshot snap;
    snap.isLoading = IsLoading();
    snap.isExporting = IsExporting();
    snap.hasLoadError = m_LoadState.hasError.load(std::memory_order_acquire);

    if (snap.isExporting)
    {
        snap.progress = m_ExportState.progress.load(std::memory_order_relaxed);
        std::lock_guard<std::mutex> lock(m_ExportState.mutex);
        snap.stage = m_ExportState.stage;
    }
    else if (snap.isLoading || snap.hasLoadError)
    {
        snap.progress = m_LoadState.progress.load(std::memory_order_relaxed);
        std::lock_guard<std::mutex> lock(m_LoadState.mutex);
        snap.stage = m_LoadState.stage;
        snap.errorMessage = m_LoadState.errorMessage;
    }
    return snap;
}

void SceneManager::RenderScene(
    nvrhi::ICommandList* cmd,
    nvrhi::IFramebuffer* hdrFramebuffer,
    nvrhi::IFramebuffer* depthOnlyFramebuffer,
    nvrhi::IFramebuffer* viewportFramebuffer,
    nvrhi::IBindingSet* blitBindingSet,
    editor::SplatEditor& splatEditor,
    const glm::mat4& modelView,
    const glm::mat4& proj,
    const glm::vec3& camPosLocal,
    uint32_t vpWidth,
    uint32_t vpHeight,
    float scaleMod,
    int shDegree,
    const CropSettings& cropSettings,
    bool forceCropUpdate)
{
    m_PushConstant.modelView = modelView;
    m_PushConstant.proj = glm::vec4(proj[0][0], proj[1][1], proj[2][2], proj[3][2]);
    m_PushConstant.camPos = glm::vec4(camPosLocal, 0.0f);
    m_PushConstant.viewport = glm::vec2(static_cast<float>(vpWidth), static_cast<float>(vpHeight));
    m_PushConstant.scaleMod = scaleMod;
    m_PushConstant.shDegree = shDegree;

    if (m_SceneLoaded && !m_Scene.gaussians.empty())
    {
        if (splatEditor.HasPendingSpatialEditsRequiringDepth() && m_HasPreprocessed)
        {
            nvrhi::utils::ClearDepthStencilAttachment(cmd, depthOnlyFramebuffer, 1.0f, 0);
            nvrhi::GraphicsState depthState;
            depthState.pipeline = m_DepthOnlyPipeline;
            depthState.framebuffer = depthOnlyFramebuffer;
            depthState.addBindingSet(m_DrawBindingSet);
            depthState.setIndirectParams(m_IndirectBuffer);
            depthState.viewport.addViewportAndScissorRect(nvrhi::Viewport(static_cast<float>(vpWidth), static_cast<float>(vpHeight)));
            cmd->setGraphicsState(depthState);
            cmd->drawIndirect(0, 1);
        }

        if (splatEditor.HasPendingDepthPick() && m_HasPreprocessed)
            splatEditor.ExecuteDepthPick(cmd);

        if (splatEditor.ExecutePendingEdits(cmd, modelView, m_PushConstant.proj, m_PushConstant.viewport))
            m_HasPreprocessed = false;
    }

    CropUniformData curCropData;
    if (cropSettings.shape == CropShape::Box)
    {
        curCropData.cropMinShape = glm::vec4(cropSettings.boxMin, 1.0f);
        curCropData.cropMaxInvert = glm::vec4(cropSettings.boxMax, cropSettings.invert ? 1.0f : 0.0f);
    }
    else if (cropSettings.shape == CropShape::Sphere)
    {
        curCropData.cropMinShape = glm::vec4(cropSettings.sphereCenter, 2.0f);
        curCropData.cropMaxInvert = glm::vec4(cropSettings.sphereRadius, 0.0f, 0.0f, cropSettings.invert ? 1.0f : 0.0f);
    }

    if (forceCropUpdate || std::memcmp(&curCropData, &m_PrevCropData, sizeof(CropUniformData)) != 0)
    {
        cmd->writeBuffer(m_CropUniformBuffer, &curCropData, sizeof(CropUniformData));
        m_PrevCropData = curCropData;
        m_HasPreprocessed = false;
    }

    if (m_SceneLoaded && !m_Scene.gaussians.empty() &&
        (!m_HasPreprocessed || std::memcmp(&m_PushConstant, &m_PrevPushConstant, sizeof(PushConstant)) != 0))
    {
        const uint32_t initIndirect[14] = { 4u, 0u, 0u, 0u, 0u, 1u, 1u, 0u, 1u, 1u, 0u, 1u, 1u, 0u };
        cmd->writeBuffer(m_IndirectBuffer, initIndirect, sizeof(initIndirect));

        nvrhi::ComputeState prepState;
        prepState.pipeline = m_PreprocessPipeline;
        prepState.addBindingSet(m_PreprocessBindingSet);
        cmd->setComputeState(prepState);
        cmd->setPushConstants(&m_PushConstant, sizeof(PushConstant));
        cmd->dispatch((static_cast<uint32_t>(m_Scene.gaussians.size()) + 255u) / 256u);

        nvrhi::ComputeState sortPrepState;
        sortPrepState.pipeline = m_PrepareSortPipeline;
        sortPrepState.addBindingSet(m_PrepareSortBindingSet);
        cmd->setComputeState(sortPrepState);
        cmd->dispatch(1u);

        m_GPUSorter->SortIndirect(cmd, m_IndirectBuffer);
        m_PrevPushConstant = m_PushConstant;
        m_HasPreprocessed = true;
    }

    nvrhi::utils::ClearColorAttachment(cmd, hdrFramebuffer, 0, nvrhi::Color(0.0f, 0.0f, 0.0f, 0.0f));
    nvrhi::utils::ClearDepthStencilAttachment(cmd, hdrFramebuffer, 1.0f, 0);

    if (m_SceneLoaded && !m_Scene.gaussians.empty())
    {
        nvrhi::GraphicsState state;
        state.pipeline = m_GraphicsPipeline;
        state.framebuffer = hdrFramebuffer;
        state.addBindingSet(m_DrawBindingSet);
        state.setIndirectParams(m_IndirectBuffer);
        state.viewport.addViewportAndScissorRect(nvrhi::Viewport(static_cast<float>(vpWidth), static_cast<float>(vpHeight)));
        cmd->setGraphicsState(state);
        cmd->drawIndirect(0, 1);
    }

    nvrhi::GraphicsState blitState;
    blitState.pipeline = m_BlitPipeline;
    blitState.framebuffer = viewportFramebuffer;
    blitState.addBindingSet(blitBindingSet);
    blitState.viewport.addViewportAndScissorRect(nvrhi::Viewport(static_cast<float>(vpWidth), static_cast<float>(vpHeight)));
    cmd->setGraphicsState(blitState);

    nvrhi::DrawArguments blitArgs;
    blitArgs.vertexCount = 3;
    blitArgs.instanceCount = 1;
    cmd->draw(blitArgs);
}

} // namespace gs
