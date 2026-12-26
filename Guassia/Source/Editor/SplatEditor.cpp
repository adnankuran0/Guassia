#include "Editor/SplatEditor.h"
#include "PLYLoader.h"
#include "Utils.h"
#include "nvrhi/vulkan.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace gs::editor {

void SplatEditor::Initialize(nvrhi::IDevice* device, const std::filesystem::path& shaderDir)
{
    m_Device = device;

    m_EditShader = gs::utils::LoadShader(m_Device, shaderDir / "splat_edit.comp.spv", nvrhi::ShaderType::Compute);

    nvrhi::VulkanBindingOffsets zeroOffsets = nvrhi::VulkanBindingOffsets()
        .setShaderResourceOffset(0)
        .setSamplerOffset(0)
        .setConstantBufferOffset(0)
        .setUnorderedAccessViewOffset(0);

    nvrhi::BindingLayoutDesc layoutDesc;
    layoutDesc.visibility = nvrhi::ShaderType::Compute;
    layoutDesc.bindingOffsets = zeroOffsets;
    layoutDesc.addItem(nvrhi::BindingLayoutItem::PushConstants(0, sizeof(EditPushConstant)));
    layoutDesc.addItem(nvrhi::BindingLayoutItem::StructuredBuffer_SRV(0));
    layoutDesc.addItem(nvrhi::BindingLayoutItem::StructuredBuffer_UAV(1));
    layoutDesc.addItem(nvrhi::BindingLayoutItem::StructuredBuffer_SRV(2));
    layoutDesc.addItem(nvrhi::BindingLayoutItem::Texture_SRV(3));
    layoutDesc.addItem(nvrhi::BindingLayoutItem::Sampler(4));
    m_EditLayout = m_Device->createBindingLayout(layoutDesc);

    nvrhi::ComputePipelineDesc pipeDesc;
    pipeDesc.CS = m_EditShader;
    pipeDesc.addBindingLayout(m_EditLayout);
    m_EditPipeline = m_Device->createComputePipeline(pipeDesc);

    nvrhi::BufferDesc lassoDesc;
    lassoDesc.byteSize = MAX_LASSO_POINTS * sizeof(glm::vec2);
    lassoDesc.structStride = sizeof(glm::vec2);
    lassoDesc.initialState = nvrhi::ResourceStates::ShaderResource;
    lassoDesc.keepInitialState = true;
    m_LassoBuffer = m_Device->createBuffer(lassoDesc);

    m_PickShader = gs::utils::LoadShader(m_Device, shaderDir / "splat_pick.comp.spv", nvrhi::ShaderType::Compute);

    nvrhi::BindingLayoutDesc pickLayoutDesc;
    pickLayoutDesc.visibility = nvrhi::ShaderType::Compute;
    pickLayoutDesc.bindingOffsets = zeroOffsets;
    pickLayoutDesc.addItem(nvrhi::BindingLayoutItem::PushConstants(0, 16));
    pickLayoutDesc.addItem(nvrhi::BindingLayoutItem::StructuredBuffer_SRV(0));
    pickLayoutDesc.addItem(nvrhi::BindingLayoutItem::StructuredBuffer_SRV(1));
    pickLayoutDesc.addItem(nvrhi::BindingLayoutItem::StructuredBuffer_SRV(2));
    pickLayoutDesc.addItem(nvrhi::BindingLayoutItem::StructuredBuffer_UAV(3));
    m_PickLayout = m_Device->createBindingLayout(pickLayoutDesc);

    nvrhi::ComputePipelineDesc pickPipeDesc;
    pickPipeDesc.CS = m_PickShader;
    pickPipeDesc.addBindingLayout(m_PickLayout);
    m_PickPipeline = m_Device->createComputePipeline(pickPipeDesc);

    nvrhi::BufferDesc pickResultDesc;
    pickResultDesc.byteSize = 16;
    pickResultDesc.structStride = sizeof(float);
    pickResultDesc.canHaveUAVs = true;
    pickResultDesc.initialState = nvrhi::ResourceStates::UnorderedAccess;
    pickResultDesc.keepInitialState = true;
    m_PickResultBuffer = m_Device->createBuffer(pickResultDesc);

    nvrhi::BufferDesc pickStagingDesc;
    pickStagingDesc.byteSize = 16;
    pickStagingDesc.cpuAccess = nvrhi::CpuAccessMode::Read;
    pickStagingDesc.initialState = nvrhi::ResourceStates::CopyDest;
    pickStagingDesc.keepInitialState = true;
    m_PickStagingBuffer = m_Device->createBuffer(pickStagingDesc);

    m_PickQuery = m_Device->createEventQuery();
}

void SplatEditor::RebuildEditBindingSet()
{
    if (!m_Device || !m_EditLayout || !m_GaussianBuffer || !m_StateBuffer || !m_LassoBuffer || !m_DepthTexture || !m_DepthSampler)
    {
        m_EditBindingSet = nullptr;
        return;
    }

    nvrhi::BindingSetDesc setDesc;
    setDesc.addItem(nvrhi::BindingSetItem::PushConstants(0, sizeof(EditPushConstant)));
    setDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_SRV(0, m_GaussianBuffer));
    setDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_UAV(1, m_StateBuffer));
    setDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_SRV(2, m_LassoBuffer));
    setDesc.addItem(nvrhi::BindingSetItem::Texture_SRV(3, m_DepthTexture));
    setDesc.addItem(nvrhi::BindingSetItem::Sampler(4, m_DepthSampler));
    m_EditBindingSet = m_Device->createBindingSet(setDesc, m_EditLayout);
}

void SplatEditor::RebuildPickBindingSet()
{
    if (!m_Device || !m_PickLayout || !m_PickSplatDataBuffer || !m_PickSortedIndicesBuffer || !m_PickIndirectBuffer || !m_PickResultBuffer)
    {
        m_PickBindingSet = nullptr;
        return;
    }

    nvrhi::BindingSetDesc setDesc;
    setDesc.addItem(nvrhi::BindingSetItem::PushConstants(0, 16));
    setDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_SRV(0, m_PickSplatDataBuffer));
    setDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_SRV(1, m_PickSortedIndicesBuffer));
    setDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_SRV(2, m_PickIndirectBuffer));
    setDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_UAV(3, m_PickResultBuffer));
    m_PickBindingSet = m_Device->createBindingSet(setDesc, m_PickLayout);
}

void SplatEditor::SetPickSceneBuffers(nvrhi::IBuffer* splatDataBuffer, nvrhi::IBuffer* sortedIndicesBuffer, nvrhi::IBuffer* indirectBuffer)
{
    m_PickSplatDataBuffer = splatDataBuffer;
    m_PickSortedIndicesBuffer = sortedIndicesBuffer;
    m_PickIndirectBuffer = indirectBuffer;
    RebuildPickBindingSet();
}

void SplatEditor::OnSceneLoaded(nvrhi::IBuffer* gaussianBuffer, uint32_t gaussianCount)
{
    m_PendingEdits.clear();
    ClearHistory();
    m_FreeSnapshotBuffers.clear();
    m_CurrentPersistentVersion = 0;
    m_SavedPersistentVersion = 0;
    m_NextPersistentVersion = 0;
    m_DepthPickPending = false;
    m_DepthPickRecorded = false;
    m_DepthPickInFlight = false;
    m_GaussianBuffer = gaussianBuffer;
    m_GaussianCount = gaussianCount;

    m_StateByteSize = static_cast<uint64_t>(std::max<uint32_t>(1u, gaussianCount)) * sizeof(uint32_t);
    m_MaxHistory = std::clamp<size_t>(static_cast<size_t>(MAX_HISTORY_BYTES / m_StateByteSize), 8u, 64u);

    nvrhi::BufferDesc stateDesc;
    stateDesc.byteSize = m_StateByteSize;
    stateDesc.structStride = sizeof(uint32_t);
    stateDesc.canHaveUAVs = true;
    stateDesc.initialState = nvrhi::ResourceStates::ShaderResource;
    stateDesc.keepInitialState = true;
    m_StateBuffer = m_Device->createBuffer(stateDesc);

    nvrhi::CommandListHandle clearCmd = m_Device->createCommandList();
    clearCmd->open();
    clearCmd->clearBufferUInt(m_StateBuffer, 0u);
    clearCmd->close();
    m_Device->executeCommandList(clearCmd);
    m_Device->waitForIdle();

    RebuildEditBindingSet();
}

void SplatEditor::SetDepthTexture(nvrhi::ITexture* depthTex, nvrhi::ISampler* sampler)
{
    m_DepthTexture = depthTex;
    m_DepthSampler = sampler;
    RebuildEditBindingSet();
}

bool SplatEditor::HasPendingSpatialEditsRequiringDepth() const
{
    if (m_XRay)
        return false;
    for (const auto& edit : m_PendingEdits)
    {
        if (edit.op == EditOp::BoxSelect || edit.op == EditOp::BrushSelect || edit.op == EditOp::LassoSelect)
            return true;
    }
    return false;
}

void SplatEditor::RequestDepthPick(uint32_t x, uint32_t y, const glm::mat4& modelView, const glm::mat4& proj, const glm::vec2& viewport)
{
    if (!HasScene() || m_DepthPickInFlight)
        return;

    m_DepthPickPending = true;
    m_PickX = x;
    m_PickY = y;
    m_PickModelView = modelView;
    m_PickProj = proj;
    m_PickViewport = viewport;
}

void SplatEditor::ExecuteDepthPick(nvrhi::ICommandList* cmd)
{
    if (!m_DepthPickPending || !m_PickPipeline || !m_PickBindingSet || !m_PickResultBuffer || !m_PickStagingBuffer || !m_PickQuery)
        return;

    const float ndcX = ((static_cast<float>(m_PickX) + 0.5f) / m_PickViewport.x) * 2.0f - 1.0f;
    const float ndcY = 1.0f - ((static_cast<float>(m_PickY) + 0.5f) / m_PickViewport.y) * 2.0f;
    const float pc[4] = { ndcX, ndcY, 0.0f, 0.0f };

    nvrhi::ComputeState state;
    state.pipeline = m_PickPipeline;
    state.addBindingSet(m_PickBindingSet);
    cmd->setComputeState(state);
    cmd->setPushConstants(pc, sizeof(pc));
    cmd->dispatch(1u);

    cmd->copyBuffer(m_PickStagingBuffer, 0, m_PickResultBuffer, 0, 16);
    m_DepthPickPending = false;
    m_DepthPickRecorded = true;
}

void SplatEditor::NotifyDepthPickSubmitted()
{
    if (!m_DepthPickRecorded || !m_Device || !m_PickQuery)
        return;

    m_Device->setEventQuery(m_PickQuery, nvrhi::CommandQueue::Graphics);
    m_DepthPickRecorded = false;
    m_DepthPickInFlight = true;
}

bool SplatEditor::ConsumeDepthPickResult(glm::vec3& outLocalPos)
{
    if (!m_DepthPickInFlight || !m_Device || !m_PickStagingBuffer || !m_PickQuery)
        return false;

    if (!m_Device->pollEventQuery(m_PickQuery))
        return false;

    m_Device->resetEventQuery(m_PickQuery);
    m_DepthPickInFlight = false;

    void* mapped = m_Device->mapBuffer(m_PickStagingBuffer, nvrhi::CpuAccessMode::Read);
    if (!mapped)
        return false;

    float data[4] = { 1.0f, 0.0f, 0.0f, 1.0f };
    std::memcpy(data, mapped, sizeof(data));
    m_Device->unmapBuffer(m_PickStagingBuffer);

    const float depth = data[0];
    const float totalAlpha = data[1];
    if (totalAlpha < 0.1f || depth <= 0.0f || depth >= 0.99999f || m_PickViewport.x <= 0.0f || m_PickViewport.y <= 0.0f)
        return false;

    const float ndcX = ((static_cast<float>(m_PickX) + 0.5f) / m_PickViewport.x) * 2.0f - 1.0f;
    const float ndcY = 1.0f - ((static_cast<float>(m_PickY) + 0.5f) / m_PickViewport.y) * 2.0f;
    const glm::vec4 ndc(ndcX, ndcY, depth, 1.0f);
    const glm::mat4 invViewProj = glm::inverse(m_PickProj * m_PickModelView);
    glm::vec4 world = invViewProj * ndc;
    if (std::fabs(world.w) <= 1e-6f)
        return false;

    outLocalPos = glm::vec3(world) / world.w;
    return true;
}

void SplatEditor::Shutdown()
{
    m_PendingEdits.clear();
    ClearHistory();
    m_FreeSnapshotBuffers.clear();
    m_StateByteSize = 0;
    m_CurrentPersistentVersion = 0;
    m_SavedPersistentVersion = 0;
    m_NextPersistentVersion = 0;
    m_DepthPickPending = false;
    m_DepthPickRecorded = false;
    m_DepthPickInFlight = false;
    m_PickQuery = nullptr;
    m_PickStagingBuffer = nullptr;
    m_PickResultBuffer = nullptr;
    m_PickBindingSet = nullptr;
    m_PickSplatDataBuffer = nullptr;
    m_PickSortedIndicesBuffer = nullptr;
    m_PickIndirectBuffer = nullptr;
    m_PickPipeline = nullptr;
    m_PickLayout = nullptr;
    m_PickShader = nullptr;
    m_EditBindingSet = nullptr;
    m_GaussianBuffer = nullptr;
    m_DepthTexture = nullptr;
    m_DepthSampler = nullptr;
    m_LassoBuffer = nullptr;
    m_StateBuffer = nullptr;
    m_EditPipeline = nullptr;
    m_EditLayout = nullptr;
    m_EditShader = nullptr;
    m_GaussianCount = 0;
    m_Device = nullptr;
}

void SplatEditor::QueueEdit(const EditCommand& cmd)
{
    if (!HasScene())
        return;
    m_PendingEdits.push_back(cmd);
}

void SplatEditor::QueueSelectAll()
{
    EditCommand cmd;
    cmd.op = EditOp::SelectAll;
    QueueEdit(cmd);
}

void SplatEditor::QueueInvertSelection()
{
    EditCommand cmd;
    cmd.op = EditOp::InvertSelection;
    QueueEdit(cmd);
}

void SplatEditor::QueueClearSelection()
{
    EditCommand cmd;
    cmd.op = EditOp::ClearSelection;
    QueueEdit(cmd);
}

void SplatEditor::QueueDeleteSelected()
{
    EditCommand cmd;
    cmd.op = EditOp::DeleteSelected;
    QueueEdit(cmd);
}

void SplatEditor::QueueDeleteOutsideCrop(const gs::CropSettings& crop)
{
    if (crop.shape == gs::CropShape::None)
        return;

    EditCommand cmd;
    if (crop.shape == gs::CropShape::Box)
    {
        cmd.op = EditOp::DeleteCropBox;
        cmd.cropMin = crop.boxMin;
        cmd.cropMax = crop.boxMax;
    }
    else
    {
        cmd.op = EditOp::DeleteCropSphere;
        cmd.cropMin = crop.sphereCenter;
        cmd.cropMax = glm::vec3(crop.sphereRadius, 0.0f, 0.0f);
    }
    cmd.cropInvert = crop.invert;
    QueueEdit(cmd);
}

nvrhi::BufferHandle SplatEditor::AcquireSnapshotBuffer()
{
    if (!m_FreeSnapshotBuffers.empty())
    {
        nvrhi::BufferHandle buf = std::move(m_FreeSnapshotBuffers.back());
        m_FreeSnapshotBuffers.pop_back();
        return buf;
    }

    nvrhi::BufferDesc desc;
    desc.byteSize = m_StateByteSize;
    desc.structStride = sizeof(uint32_t);
    desc.initialState = nvrhi::ResourceStates::CopySource;
    desc.keepInitialState = true;
    return m_Device->createBuffer(desc);
}

void SplatEditor::ReleaseSnapshotBuffer(nvrhi::BufferHandle&& buf)
{
    if (buf && m_FreeSnapshotBuffers.size() < m_MaxHistory + 4)
        m_FreeSnapshotBuffers.push_back(std::move(buf));
}

void SplatEditor::PushUndoSnapshot(nvrhi::ICommandList* cmd)
{
    if (!m_Device || !m_StateBuffer || m_StateByteSize == 0)
        return;

    nvrhi::BufferHandle snap = AcquireSnapshotBuffer();
    cmd->copyBuffer(snap, 0, m_StateBuffer, 0, m_StateByteSize);
    m_UndoStack.push_back({ std::move(snap), m_CurrentPersistentVersion });

    while (m_UndoStack.size() > m_MaxHistory)
    {
        ReleaseSnapshotBuffer(std::move(m_UndoStack.front().buffer));
        m_UndoStack.pop_front();
    }

    while (!m_RedoStack.empty())
    {
        ReleaseSnapshotBuffer(std::move(m_RedoStack.back().buffer));
        m_RedoStack.pop_back();
    }
}

void SplatEditor::ClearHistory()
{
    while (!m_UndoStack.empty())
    {
        ReleaseSnapshotBuffer(std::move(m_UndoStack.front().buffer));
        m_UndoStack.pop_front();
    }
    while (!m_RedoStack.empty())
    {
        ReleaseSnapshotBuffer(std::move(m_RedoStack.back().buffer));
        m_RedoStack.pop_back();
    }
    m_PendingHistoryActions.clear();
    m_InEditGroup = false;
    m_GroupSnapshotTaken = false;
}

void SplatEditor::QueueUndo()
{
    if (!HasScene())
        return;
    m_PendingHistoryActions.push_back(HistoryAction::Undo);
}

void SplatEditor::QueueRedo()
{
    if (!HasScene())
        return;
    m_PendingHistoryActions.push_back(HistoryAction::Redo);
}

bool SplatEditor::CanUndo() const
{
    return HasScene() && !m_UndoStack.empty();
}

bool SplatEditor::CanRedo() const
{
    return HasScene() && !m_RedoStack.empty();
}

void SplatEditor::BeginEditGroup()
{
    m_InEditGroup = true;
    m_GroupSnapshotTaken = false;
}

void SplatEditor::EndEditGroup()
{
    m_InEditGroup = false;
    m_GroupSnapshotTaken = false;
}

bool SplatEditor::ReadbackState(std::vector<uint32_t>& outStates) const
{
    outStates.clear();
    if (!HasScene() || !m_Device || !m_StateBuffer || m_GaussianCount == 0)
        return false;

    const uint64_t byteSize = static_cast<uint64_t>(m_GaussianCount) * sizeof(uint32_t);
    nvrhi::BufferDesc stagingDesc;
    stagingDesc.byteSize = byteSize;
    stagingDesc.cpuAccess = nvrhi::CpuAccessMode::Read;
    stagingDesc.initialState = nvrhi::ResourceStates::CopyDest;
    stagingDesc.keepInitialState = true;
    nvrhi::BufferHandle stagingBuffer = m_Device->createBuffer(stagingDesc);
    if (!stagingBuffer)
        return false;

    nvrhi::CommandListHandle cmd = m_Device->createCommandList();
    cmd->open();
    cmd->copyBuffer(stagingBuffer, 0, m_StateBuffer, 0, byteSize);
    cmd->close();
    m_Device->executeCommandList(cmd);
    m_Device->waitForIdle();

    void* mapped = m_Device->mapBuffer(stagingBuffer, nvrhi::CpuAccessMode::Read);
    if (!mapped)
        return false;

    outStates.resize(m_GaussianCount);
    std::memcpy(outStates.data(), mapped, static_cast<size_t>(byteSize));
    m_Device->unmapBuffer(stagingBuffer);
    return true;
}

bool SplatEditor::UploadState(const std::vector<uint32_t>& states)
{
    if (!HasScene() || !m_Device || !m_StateBuffer || states.size() != m_GaussianCount)
        return false;

    const uint64_t byteSize = static_cast<uint64_t>(m_GaussianCount) * sizeof(uint32_t);
    nvrhi::CommandListHandle cmd = m_Device->createCommandList();
    cmd->open();
    cmd->writeBuffer(m_StateBuffer, states.data(), static_cast<size_t>(byteSize));
    cmd->close();
    m_Device->executeCommandList(cmd);
    m_Device->waitForIdle();

    m_PendingEdits.clear();
    ClearHistory();
    m_CurrentPersistentVersion = 0;
    m_SavedPersistentVersion = 0;
    m_NextPersistentVersion = 0;
    return true;
}

bool SplatEditor::ExecutePendingEdits(
    nvrhi::ICommandList* cmd,
    const glm::mat4& modelView,
    const glm::vec4& proj,
    const glm::vec2& viewport)
{
    if (!HasScene())
    {
        m_PendingEdits.clear();
        m_PendingHistoryActions.clear();
        return false;
    }

    bool stateChanged = false;

    if (!m_PendingHistoryActions.empty())
    {
        for (HistoryAction action : m_PendingHistoryActions)
        {
            if (action == HistoryAction::Undo && !m_UndoStack.empty())
            {
                nvrhi::BufferHandle redoBuf = AcquireSnapshotBuffer();
                cmd->copyBuffer(redoBuf, 0, m_StateBuffer, 0, m_StateByteSize);
                m_RedoStack.push_back({ std::move(redoBuf), m_CurrentPersistentVersion });

                HistoryEntry undoEntry = std::move(m_UndoStack.back());
                m_UndoStack.pop_back();
                cmd->copyBuffer(m_StateBuffer, 0, undoEntry.buffer, 0, m_StateByteSize);
                m_CurrentPersistentVersion = undoEntry.persistentVersion;
                ReleaseSnapshotBuffer(std::move(undoEntry.buffer));
                stateChanged = true;
            }
            else if (action == HistoryAction::Redo && !m_RedoStack.empty())
            {
                nvrhi::BufferHandle undoBuf = AcquireSnapshotBuffer();
                cmd->copyBuffer(undoBuf, 0, m_StateBuffer, 0, m_StateByteSize);
                m_UndoStack.push_back({ std::move(undoBuf), m_CurrentPersistentVersion });

                HistoryEntry redoEntry = std::move(m_RedoStack.back());
                m_RedoStack.pop_back();
                cmd->copyBuffer(m_StateBuffer, 0, redoEntry.buffer, 0, m_StateByteSize);
                m_CurrentPersistentVersion = redoEntry.persistentVersion;
                ReleaseSnapshotBuffer(std::move(redoEntry.buffer));
                stateChanged = true;
            }
        }
        m_PendingHistoryActions.clear();
    }

    if (m_PendingEdits.empty() || !m_EditPipeline || !m_EditBindingSet)
    {
        m_PendingEdits.clear();
        return stateChanged;
    }

    const uint32_t groups = (m_GaussianCount + 255u) / 256u;
    bool snapshotTakenThisCall = false;

    for (const auto& edit : m_PendingEdits)
    {
        uint32_t lassoCount = 0u;
        if (edit.op == EditOp::LassoSelect)
        {
            lassoCount = static_cast<uint32_t>(std::min<size_t>(edit.lassoPoints.size(), MAX_LASSO_POINTS));
            if (lassoCount < 3u)
                continue;
        }

        if (!snapshotTakenThisCall)
        {
            if (!m_InEditGroup || !m_GroupSnapshotTaken)
            {
                PushUndoSnapshot(cmd);
                if (m_InEditGroup)
                    m_GroupSnapshotTaken = true;
            }
            snapshotTakenThisCall = true;
        }

        if (edit.op == EditOp::LassoSelect)
            cmd->writeBuffer(m_LassoBuffer, edit.lassoPoints.data(), lassoCount * sizeof(glm::vec2));

        EditPushConstant pc;
        pc.modelView = modelView;
        pc.proj = proj;
        pc.viewport = viewport;
        pc.flags = m_XRay ? FLAG_XRAY : 0u;
        pc.depthBias = 0.05f;
        pc.shapeParams = edit.shapeParams;
        pc.count = m_GaussianCount;
        pc.op = static_cast<uint32_t>(edit.op);
        pc.mode = static_cast<uint32_t>(edit.mode);
        pc.lassoCount = lassoCount;

        if (edit.op == EditOp::DeleteCropBox)
        {
            pc.modelView[0] = glm::vec4(edit.cropMin, 0.0f);
            pc.modelView[1] = glm::vec4(edit.cropMax, 0.0f);
            pc.shapeParams.x = edit.cropInvert ? 1.0f : 0.0f;
        }
        else if (edit.op == EditOp::DeleteCropSphere)
        {
            pc.shapeParams = glm::vec4(edit.cropMin, edit.cropMax.x);
            pc.proj.x = edit.cropInvert ? 1.0f : 0.0f;
        }

        nvrhi::ComputeState state;
        state.pipeline = m_EditPipeline;
        state.addBindingSet(m_EditBindingSet);
        cmd->setComputeState(state);
        cmd->setPushConstants(&pc, sizeof(EditPushConstant));
        cmd->dispatch(groups);
        if (edit.op == EditOp::DeleteSelected || edit.op == EditOp::DeleteCropBox || edit.op == EditOp::DeleteCropSphere)
            m_CurrentPersistentVersion = ++m_NextPersistentVersion;
        stateChanged = true;
    }

    m_PendingEdits.clear();
    return stateChanged;
}

} // namespace gs::editor
