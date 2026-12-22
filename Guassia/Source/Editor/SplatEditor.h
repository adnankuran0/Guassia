#pragma once
#include <cstdint>
#include <filesystem>
#include <vector>
#include "nvrhi/nvrhi.h"
#include "glm/glm.hpp"
#include "Editor/SplatState.h"

namespace gs::editor {

class SplatEditor
{
public:
    static constexpr uint32_t MAX_LASSO_POINTS = 4096u;

    void Initialize(nvrhi::IDevice* device, const std::filesystem::path& shaderDir);
    void OnSceneLoaded(nvrhi::IBuffer* gaussianBuffer, uint32_t gaussianCount);
    void SetDepthTexture(nvrhi::ITexture* depthTex, nvrhi::ISampler* sampler);
    void Shutdown();

    nvrhi::IBuffer* GetStateBuffer() const { return m_StateBuffer.Get(); }
    uint32_t GetGaussianCount() const { return m_GaussianCount; }
    bool HasScene() const { return m_GaussianCount > 0 && m_StateBuffer != nullptr; }

    bool IsXRay() const { return m_XRay; }
    void SetXRay(bool xray) { m_XRay = xray; }
    bool HasPendingSpatialEditsRequiringDepth() const;

    void QueueEdit(const EditCommand& cmd);
    void QueueSelectAll();
    void QueueInvertSelection();
    void QueueClearSelection();
    void QueueDeleteSelected();

    bool ExecutePendingEdits(
        nvrhi::ICommandList* cmd,
        const glm::mat4& modelView,
        const glm::vec4& proj,
        const glm::vec2& viewport);

private:
    void RebuildEditBindingSet();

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
    uint32_t m_GaussianCount = 0;
    bool m_XRay = true;

    std::vector<EditCommand> m_PendingEdits;
};

} // namespace gs::editor
