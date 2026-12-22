#include "Editor/SplatEditor.h"
#include "Utils.h"
#include "nvrhi/vulkan.h"
#include <algorithm>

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

void SplatEditor::OnSceneLoaded(nvrhi::IBuffer* gaussianBuffer, uint32_t gaussianCount)
{
    m_PendingEdits.clear();
    m_GaussianBuffer = gaussianBuffer;
    m_GaussianCount = gaussianCount;

    nvrhi::BufferDesc stateDesc;
    stateDesc.byteSize = std::max<uint32_t>(1u, gaussianCount) * sizeof(uint32_t);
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

void SplatEditor::Shutdown()
{
    m_PendingEdits.clear();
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

bool SplatEditor::ExecutePendingEdits(
    nvrhi::ICommandList* cmd,
    const glm::mat4& modelView,
    const glm::vec4& proj,
    const glm::vec2& viewport)
{
    if (m_PendingEdits.empty() || !HasScene() || !m_EditPipeline || !m_EditBindingSet)
    {
        m_PendingEdits.clear();
        return false;
    }

    const uint32_t groups = (m_GaussianCount + 255u) / 256u;

    for (const auto& edit : m_PendingEdits)
    {
        uint32_t lassoCount = 0u;
        if (edit.op == EditOp::LassoSelect)
        {
            lassoCount = static_cast<uint32_t>(std::min<size_t>(edit.lassoPoints.size(), MAX_LASSO_POINTS));
            if (lassoCount < 3u)
                continue;
            cmd->writeBuffer(m_LassoBuffer, edit.lassoPoints.data(), lassoCount * sizeof(glm::vec2));
        }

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

        nvrhi::ComputeState state;
        state.pipeline = m_EditPipeline;
        state.addBindingSet(m_EditBindingSet);
        cmd->setComputeState(state);
        cmd->setPushConstants(&pc, sizeof(EditPushConstant));
        cmd->dispatch(groups);
    }

    m_PendingEdits.clear();
    return true;
}

} // namespace gs::editor
