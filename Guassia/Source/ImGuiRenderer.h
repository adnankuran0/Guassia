#pragma once
#include <memory>
#include <vector>
#include "GraphicsContext.h"
#include "Window.h"
#include "imgui.h"

namespace gs {

class ImGuiRenderer
{
public:
    ImGuiRenderer(GraphicsContext& context, Window& window);
    ~ImGuiRenderer();

    void BeginFrame();

    void Render(nvrhi::ICommandList* commandList, nvrhi::IFramebuffer* framebuffer);

private:
    void CreateDeviceResources();
    void CreateFontTexture();
    void UpdateBuffers(nvrhi::ICommandList* commandList, ImDrawData* drawData);
    void CreatePipeline(const nvrhi::FramebufferInfo& fbInfo);

private:
    GraphicsContext& m_Context;
    Window& m_Window;

    nvrhi::GraphicsPipelineHandle m_Pipeline;
    nvrhi::BindingLayoutHandle m_BindingLayout;
    nvrhi::BindingSetHandle m_BindingSet;
    nvrhi::SamplerHandle m_FontSampler;
    nvrhi::TextureHandle m_FontTexture;

    nvrhi::BufferHandle m_VertexBuffer;
    nvrhi::BufferHandle m_IndexBuffer;
    size_t m_VertexBufferSize = 0;
    size_t m_IndexBufferSize = 0;
};

}