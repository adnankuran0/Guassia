#pragma once
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>
#include "nvrhi/nvrhi.h"
#include "glm/glm.hpp"
#include "GPUSorter.h"
#include "PLYLoader.h"
#include "ProjectFile.h"
#include "Physics/VoxelGrid.h"
#include "Editor/SplatEditor.h"

namespace gs {

class GraphicsContext;

struct ExportCompletion
{
    bool hasError = false;
    std::string errorMessage;
    std::string outputPath;
    ExportStats stats{};
};

struct LoadStatusSnapshot
{
    bool isLoading = false;
    bool isExporting = false;
    float progress = 0.0f;
    std::string stage;
    std::string errorMessage;
    bool hasLoadError = false;
};

class SceneManager
{
public:
    void Initialize(
        GraphicsContext& context,
        const std::filesystem::path& shaderDir,
        const nvrhi::FramebufferInfo& hdrFbInfo,
        const nvrhi::FramebufferInfo& depthFbInfo,
        const nvrhi::FramebufferInfo& viewportFbInfo);

    void Shutdown();

    void StartAsyncLoad(
        const std::string& path,
        const physics::VoxelBuildSettings& voxelSettings,
        editor::SplatEditor& /*editor*/);

    bool StartAsyncExport(
        const std::string& path,
        const std::vector<uint32_t>& states,
        const ExportOptions& options,
        std::string& outError);

    bool PollAsyncLoad(
        GraphicsContext& context,
        editor::SplatEditor& splatEditor,
        physics::VoxelGrid& outVoxelGrid,
        std::string& outFilePath,
        std::string& outFileName,
        bool& outHasError,
        std::string& outErrorMsg);

    std::optional<ExportCompletion> PollAsyncExport();

    LoadStatusSnapshot GetStatusSnapshot() const;

    void RenderScene(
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
        bool forceCropUpdate);

    void CancelAllJobs();

    bool IsLoaded() const { return m_SceneLoaded; }
    bool IsLoading() const { return m_LoadState.isLoading.load(std::memory_order_acquire); }
    bool IsExporting() const { return m_ExportState.isExporting.load(std::memory_order_acquire); }
    bool IsBusy() const { return IsLoading() || IsExporting(); }

    const GaussianScene& GetScene() const { return m_Scene; }
    GaussianScene& GetScene() { return m_Scene; }
    bool HasBounds() const { return m_HasBounds; }
    const glm::vec3& GetBoundsMin() const { return m_BoundsMin; }
    const glm::vec3& GetBoundsMax() const { return m_BoundsMax; }
    nvrhi::ISampler* GetBlitSampler() const { return m_BlitSampler.Get(); }
    nvrhi::BindingLayoutHandle GetBlitBindingLayout() const { return m_BlitBindingLayout; }

    void InvalidatePreprocess() { m_HasPreprocessed = false; }

private:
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

    struct CropUniformData
    {
        glm::vec4 cropMinShape = glm::vec4(0.0f);
        glm::vec4 cropMaxInvert = glm::vec4(0.0f);
    };
    static_assert(sizeof(CropUniformData) == 32, "CropUniformData must be 32 bytes");

    struct AsyncLoadState
    {
        std::atomic<float> progress{ 0.0f };
        std::atomic<bool> isLoading{ false };
        std::atomic<bool> readyToUpload{ false };
        std::atomic<bool> hasError{ false };
        std::atomic<bool> cancelRequested{ false };
        mutable std::mutex mutex;
        std::string stage = "Starting...";
        std::string errorMessage;
        std::string filePath;
        GaussianScene scene;
        physics::VoxelGrid voxelGrid;
    };

    struct AsyncExportState
    {
        std::atomic<float> progress{ 0.0f };
        std::atomic<bool> isExporting{ false };
        std::atomic<bool> finished{ false };
        std::atomic<bool> hasError{ false };
        std::atomic<bool> cancelRequested{ false };
        mutable std::mutex mutex;
        std::string stage = "Exporting...";
        std::string errorMessage;
        std::string outputPath;
        ExportStats stats{};
    };

    nvrhi::IDevice* m_Device = nullptr;

    nvrhi::ShaderHandle m_VertexShader;
    nvrhi::ShaderHandle m_FragmentShader;
    nvrhi::ShaderHandle m_DepthFragShader;
    nvrhi::ShaderHandle m_BlitVS;
    nvrhi::ShaderHandle m_BlitPS;
    nvrhi::ShaderHandle m_PreprocessShader;
    nvrhi::ShaderHandle m_PrepareSortShader;

    nvrhi::BindingLayoutHandle m_PreprocessLayout;
    nvrhi::ComputePipelineHandle m_PreprocessPipeline;
    nvrhi::BindingSetHandle m_PreprocessBindingSet;

    nvrhi::BindingLayoutHandle m_PrepareSortLayout;
    nvrhi::ComputePipelineHandle m_PrepareSortPipeline;
    nvrhi::BindingSetHandle m_PrepareSortBindingSet;

    nvrhi::BindingLayoutHandle m_DrawLayout;
    nvrhi::BindingSetHandle m_DrawBindingSet;
    nvrhi::GraphicsPipelineHandle m_GraphicsPipeline;
    nvrhi::GraphicsPipelineHandle m_DepthOnlyPipeline;

    nvrhi::SamplerHandle m_BlitSampler;
    nvrhi::BindingLayoutHandle m_BlitBindingLayout;
    nvrhi::GraphicsPipelineHandle m_BlitPipeline;

    nvrhi::BufferHandle m_GaussianBuffer;
    nvrhi::BufferHandle m_SHBuffer;
    nvrhi::BufferHandle m_SplatDataBuffer;
    nvrhi::BufferHandle m_IndirectBuffer;
    nvrhi::BufferHandle m_CropUniformBuffer;
    std::unique_ptr<GPUSorter> m_GPUSorter;

    GaussianScene m_Scene;
    bool m_SceneLoaded = false;
    bool m_HasBounds = false;
    glm::vec3 m_BoundsMin = glm::vec3(-5.0f);
    glm::vec3 m_BoundsMax = glm::vec3(5.0f);

    PushConstant m_PushConstant{};
    PushConstant m_PrevPushConstant{};
    CropUniformData m_PrevCropData{};
    bool m_HasPreprocessed = false;

    AsyncLoadState m_LoadState;
    std::thread m_LoadThread;
    AsyncExportState m_ExportState;
    std::thread m_ExportThread;
};

} // namespace gs
