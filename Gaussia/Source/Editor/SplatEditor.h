#pragma once
#include <cstdint>
#include <deque>
#include <filesystem>
#include <vector>
#include "nvrhi/nvrhi.h"
#include "glm/glm.hpp"
#include "Editor/SplatState.h"

namespace gs { struct CropSettings; }

namespace gs::editor {

class SplatEditor
{
public:
    static constexpr uint32_t MAX_LASSO_POINTS = 4096u;

    void Initialize(nvrhi::IDevice* device, const std::filesystem::path& shaderDir);
    void OnSceneLoaded(nvrhi::IBuffer* gaussianBuffer, uint32_t gaussianCount);
    void SetDepthTexture(nvrhi::ITexture* depthTex, nvrhi::ISampler* sampler);
    void SetPickSceneBuffers(nvrhi::IBuffer* splatDataBuffer, nvrhi::IBuffer* sortedIndicesBuffer, nvrhi::IBuffer* indirectBuffer);
    void Shutdown();

    nvrhi::IBuffer* GetStateBuffer() const { return m_StateBuffer.Get(); }
    uint32_t GetGaussianCount() const { return m_GaussianCount; }
    bool HasScene() const { return m_GaussianCount > 0 && m_StateBuffer != nullptr; }

    bool IsXRay() const { return m_XRay; }
    void SetXRay(bool xray) { m_XRay = xray; }
    bool HasPendingSpatialEditsRequiringDepth() const;

    void RequestDepthPick(uint32_t x, uint32_t y, const glm::mat4& modelView, const glm::mat4& proj, const glm::vec2& viewport);
    bool HasPendingDepthPick() const { return m_DepthPickPending; }
    void ExecuteDepthPick(nvrhi::ICommandList* cmd);
    void NotifyDepthPickSubmitted();
    bool ConsumeDepthPickResult(glm::vec3& outLocalPos);

    void QueueEdit(const EditCommand& cmd);
    void QueueSelectAll();
    void QueueInvertSelection();
    void QueueClearSelection();
    void QueueDeleteSelected();
    void QueueDeleteOutsideCrop(const gs::CropSettings& crop);

    void QueueUndo();
    void QueueRedo();
    bool CanUndo() const;
    bool CanRedo() const;
    size_t GetUndoCount() const { return m_UndoStack.size(); }
    size_t GetRedoCount() const { return m_RedoStack.size(); }
    void BeginEditGroup();
    void EndEditGroup();

    bool ReadbackState(std::vector<uint32_t>& outStates) const;
    bool UploadState(const std::vector<uint32_t>& states);
    bool IsDirty() const { return m_CurrentPersistentVersion != m_SavedPersistentVersion; }
    void MarkSaved() { m_SavedPersistentVersion = m_CurrentPersistentVersion; }

    bool ExecutePendingEdits(
        nvrhi::ICommandList* cmd,
        const glm::mat4& modelView,
        const glm::vec4& proj,
        const glm::vec2& viewport);

private:
    enum class HistoryAction : uint8_t
    {
        Undo,
        Redo,
    };

    struct HistoryEntry
    {
        nvrhi::BufferHandle buffer;
        uint64_t persistentVersion = 0;
    };

    static constexpr size_t MAX_HISTORY_BYTES = 256u * 1024u * 1024u;

    void RebuildEditBindingSet();
    void RebuildPickBindingSet();
    nvrhi::BufferHandle AcquireSnapshotBuffer();
    void ReleaseSnapshotBuffer(nvrhi::BufferHandle&& buf);
    void PushUndoSnapshot(nvrhi::ICommandList* cmd);
    void ClearHistory();

    struct EditPushConstant
    {
        glm::mat4 modelView;
        glm::vec4 proj;
        glm::vec2 viewport;
        uint32_t flags = 1u;
        float depthBias = 0.05f;
        glm::vec4 shapeParams = glm::vec4(0.0f);
        uint32_t count = 0;
        uint32_t op = 0;
        uint32_t mode = 0;
        uint32_t lassoCount = 0;
    };
    static_assert(sizeof(EditPushConstant) == 128, "EditPushConstant must be 128 bytes");

    static constexpr uint32_t FLAG_XRAY = 1u;

    nvrhi::IDevice* m_Device = nullptr;
    nvrhi::ShaderHandle m_EditShader;
    nvrhi::BindingLayoutHandle m_EditLayout;
    nvrhi::ComputePipelineHandle m_EditPipeline;
    nvrhi::BindingSetHandle m_EditBindingSet;

    nvrhi::IBuffer* m_GaussianBuffer = nullptr;
    nvrhi::ITexture* m_DepthTexture = nullptr;
    nvrhi::ISampler* m_DepthSampler = nullptr;
    nvrhi::BufferHandle m_StateBuffer;
    nvrhi::BufferHandle m_LassoBuffer;
    nvrhi::ShaderHandle m_PickShader;
    nvrhi::BindingLayoutHandle m_PickLayout;
    nvrhi::ComputePipelineHandle m_PickPipeline;
    nvrhi::BindingSetHandle m_PickBindingSet;
    nvrhi::IBuffer* m_PickSplatDataBuffer = nullptr;
    nvrhi::IBuffer* m_PickSortedIndicesBuffer = nullptr;
    nvrhi::IBuffer* m_PickIndirectBuffer = nullptr;
    nvrhi::BufferHandle m_PickResultBuffer;
    nvrhi::BufferHandle m_PickStagingBuffer;
    nvrhi::EventQueryHandle m_PickQuery;
    uint32_t m_GaussianCount = 0;
    bool m_XRay = true;

    bool m_DepthPickPending = false;
    bool m_DepthPickRecorded = false;
    bool m_DepthPickInFlight = false;
    uint32_t m_PickX = 0;
    uint32_t m_PickY = 0;
    glm::mat4 m_PickModelView = glm::mat4(1.0f);
    glm::mat4 m_PickProj = glm::mat4(1.0f);
    glm::vec2 m_PickViewport = glm::vec2(1.0f);

    std::vector<EditCommand> m_PendingEdits;
    std::vector<HistoryAction> m_PendingHistoryActions;
    std::deque<HistoryEntry> m_UndoStack;
    std::vector<HistoryEntry> m_RedoStack;
    std::vector<nvrhi::BufferHandle> m_FreeSnapshotBuffers;
    uint64_t m_StateByteSize = 0;
    uint64_t m_CurrentPersistentVersion = 0;
    uint64_t m_SavedPersistentVersion = 0;
    uint64_t m_NextPersistentVersion = 0;
    size_t m_MaxHistory = 32;
    bool m_InEditGroup = false;
    bool m_GroupSnapshotTaken = false;
};

} // namespace gs::editor
