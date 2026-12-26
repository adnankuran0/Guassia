#include "ImGuiRenderer.h"
#include "UI/UITheme.h"
#include <backends/imgui_impl_glfw.h>
#include <filesystem>
#include <Utils.h>

using namespace gs;

struct ImGuiPushConstants 
{
    float scale[2];
    float translate[2];
};

ImGuiRenderer::ImGuiRenderer(GraphicsContext& context, Window& window) : m_Context(context), m_Window(window)
{
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();

    ImGuiIO& io = ImGui::GetIO();
    static std::string s_ImGuiIniPath = (gs::utils::GetAppDataDir() / "imgui.ini").string();
    io.IniFilename = s_ImGuiIniPath.c_str();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigDockingWithShift = false;
    io.ConfigWindowsMoveFromTitleBarOnly = true;

    ui::LoadFonts();
    ui::ApplyModernDarkTheme();

    ImGui_ImplGlfw_InitForVulkan(window.GetHandle(), true);
    CreateFontTexture();
    CreateDeviceResources();
}

ImGuiRenderer::~ImGuiRenderer()
{
    ClearTextureCache();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
}

void ImGuiRenderer::InvalidateTexture(nvrhi::ITexture* texture)
{
    if (texture)
        m_TextureBindingSets.erase(texture);
}

void ImGuiRenderer::ClearTextureCache()
{
    m_TextureBindingSets.clear();
}

nvrhi::IBindingSet* ImGuiRenderer::GetOrCreateBindingSet(nvrhi::ITexture* texture)
{
    if (!texture || texture == m_FontTexture.Get())
        return m_FontBindingSet.Get();

    auto it = m_TextureBindingSets.find(texture);
    if (it != m_TextureBindingSets.end())
        return it->second.Get();

    auto nvrhiDevice = m_Context.GetNVRHIDevice();
    nvrhi::BindingSetDesc setDesc;
    setDesc.addItem(nvrhi::BindingSetItem::PushConstants(0, sizeof(ImGuiPushConstants)));
    setDesc.addItem(nvrhi::BindingSetItem::Texture_SRV(0, texture));
    setDesc.addItem(nvrhi::BindingSetItem::Sampler(0, m_FontSampler));
    nvrhi::BindingSetHandle bindingSet = nvrhiDevice->createBindingSet(setDesc, m_BindingLayout);
    auto* rawPtr = bindingSet.Get();
    m_TextureBindingSets.emplace(texture, std::move(bindingSet));
    return rawPtr;
}

void ImGuiRenderer::BeginFrame()
{
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
}

void ImGuiRenderer::Render(nvrhi::ICommandList* commandList, nvrhi::IFramebuffer* framebuffer)
{
    ImGui::Render();
    ImDrawData* drawData = ImGui::GetDrawData();
    if (!drawData || drawData->TotalVtxCount == 0 || drawData->DisplaySize.x <= 0.0f || drawData->DisplaySize.y <= 0.0f)
        return;

    if (!m_Pipeline)
    {
        CreatePipeline(framebuffer->getFramebufferInfo());
    }

    UpdateBuffers(commandList, drawData);

    ImGuiPushConstants pushConstants;
    pushConstants.scale[0] = 2.0f / drawData->DisplaySize.x;
    pushConstants.scale[1] = -2.0f / drawData->DisplaySize.y;
    pushConstants.translate[0] = -1.0f - drawData->DisplayPos.x * pushConstants.scale[0];
    pushConstants.translate[1] = 1.0f - drawData->DisplayPos.y * pushConstants.scale[1];

    nvrhi::GraphicsState state;
    state.pipeline = m_Pipeline;
    state.framebuffer = framebuffer;
    state.addVertexBuffer(nvrhi::VertexBufferBinding().setBuffer(m_VertexBuffer));
    state.indexBuffer = nvrhi::IndexBufferBinding()
        .setBuffer(m_IndexBuffer)
        .setFormat(sizeof(ImDrawIdx) == 2 ? nvrhi::Format::R16_UINT : nvrhi::Format::R32_UINT);
    state.viewport.addViewport(nvrhi::Viewport(drawData->DisplaySize.x, drawData->DisplaySize.y));

    uint32_t globalVtxOffset = 0;
    uint32_t globalIdxOffset = 0;
    for (int n = 0; n < drawData->CmdListsCount; n++)
    {
        const ImDrawList* cmdList = drawData->CmdLists[n];
        for (int cmd_i = 0; cmd_i < cmdList->CmdBuffer.Size; cmd_i++)
        {
            const ImDrawCmd* pcmd = &cmdList->CmdBuffer[cmd_i];
            if (pcmd->UserCallback != nullptr)
            {
                pcmd->UserCallback(cmdList, pcmd);
                continue;
            }
            int minX = std::max(0, (int)(pcmd->ClipRect.x - drawData->DisplayPos.x));
            int minY = std::max(0, (int)(pcmd->ClipRect.y - drawData->DisplayPos.y));
            int maxX = std::min((int)drawData->DisplaySize.x, (int)(pcmd->ClipRect.z - drawData->DisplayPos.x));
            int maxY = std::min((int)drawData->DisplaySize.y, (int)(pcmd->ClipRect.w - drawData->DisplayPos.y));
            if (maxX <= minX || maxY <= minY)
                continue;

            auto* tex = reinterpret_cast<nvrhi::ITexture*>(pcmd->GetTexID());
            state.bindings = { GetOrCreateBindingSet(tex) };
            state.viewport.scissorRects = { nvrhi::Rect(minX, maxX, minY, maxY) };
            commandList->setGraphicsState(state);
            commandList->setPushConstants(&pushConstants, sizeof(pushConstants));
            nvrhi::DrawArguments drawArgs;
            drawArgs.vertexCount = pcmd->ElemCount;
            drawArgs.startIndexLocation = pcmd->IdxOffset + globalIdxOffset;
            drawArgs.startVertexLocation = pcmd->VtxOffset + globalVtxOffset;
            commandList->drawIndexed(drawArgs);
        }
        globalIdxOffset += cmdList->IdxBuffer.Size;
        globalVtxOffset += cmdList->VtxBuffer.Size;
    }
}

void ImGuiRenderer::CreateDeviceResources()
{
    auto nvrhiDevice = m_Context.GetNVRHIDevice();

    nvrhi::SamplerDesc samplerDesc;
    samplerDesc.addressU = nvrhi::SamplerAddressMode::Clamp;
    samplerDesc.addressV = nvrhi::SamplerAddressMode::Clamp;
    samplerDesc.addressW = nvrhi::SamplerAddressMode::Clamp;
    samplerDesc.minFilter = true;
    samplerDesc.magFilter = true;
    samplerDesc.mipFilter = true;
    m_FontSampler = nvrhiDevice->createSampler(samplerDesc);

    nvrhi::BindingLayoutDesc layoutDesc;
    layoutDesc.visibility = nvrhi::ShaderType::All;
    layoutDesc.setBindingOffsets(nvrhi::VulkanBindingOffsets().setShaderResourceOffset(0).setSamplerOffset(1));
    layoutDesc.addItem(nvrhi::BindingLayoutItem::PushConstants(0, sizeof(ImGuiPushConstants)));
    layoutDesc.addItem(nvrhi::BindingLayoutItem::Texture_SRV(0));
    layoutDesc.addItem(nvrhi::BindingLayoutItem::Sampler(0));
    m_BindingLayout = nvrhiDevice->createBindingLayout(layoutDesc);

    nvrhi::BindingSetDesc setDesc;
    setDesc.addItem(nvrhi::BindingSetItem::PushConstants(0, sizeof(ImGuiPushConstants)));
    setDesc.addItem(nvrhi::BindingSetItem::Texture_SRV(0, m_FontTexture));
    setDesc.addItem(nvrhi::BindingSetItem::Sampler(0, m_FontSampler));
    m_FontBindingSet = nvrhiDevice->createBindingSet(setDesc, m_BindingLayout);
}

void ImGuiRenderer::CreateFontTexture()
{
    ImGuiIO& io = ImGui::GetIO();
    unsigned char* pixels;
    int width, height;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);

    auto nvrhiDevice = m_Context.GetNVRHIDevice();

    nvrhi::TextureDesc desc;
    desc.width = width;
    desc.height = height;
    desc.format = nvrhi::Format::RGBA8_UNORM;
    desc.debugName = "ImGui_FontTexture";
    desc.initialState = nvrhi::ResourceStates::ShaderResource;
    desc.keepInitialState = true;

    m_FontTexture = nvrhiDevice->createTexture(desc);

    auto cmd = nvrhiDevice->createCommandList();
    cmd->open();
    cmd->writeTexture(m_FontTexture, 0, 0, pixels, width * 4);
    cmd->close();

    nvrhiDevice->executeCommandList(cmd);
    io.Fonts->SetTexID((ImTextureID)m_FontTexture.Get());
}

void ImGuiRenderer::UpdateBuffers(nvrhi::ICommandList* commandList, ImDrawData* drawData)
{
    auto nvrhiDevice = m_Context.GetNVRHIDevice();
    size_t vtxSize = drawData->TotalVtxCount * sizeof(ImDrawVert);
    size_t idxSize = drawData->TotalIdxCount * sizeof(ImDrawIdx);

    if (!m_VertexBuffer || m_VertexBufferSize < vtxSize)
    {
        nvrhi::BufferDesc desc;
        desc.byteSize = vtxSize + 4096;
        desc.isVertexBuffer = true;
        desc.initialState = nvrhi::ResourceStates::VertexBuffer;
        desc.keepInitialState = true;
        m_VertexBuffer = nvrhiDevice->createBuffer(desc);
        m_VertexBufferSize = desc.byteSize;
    }

    if (!m_IndexBuffer || m_IndexBufferSize < idxSize)
    {
        nvrhi::BufferDesc desc;
        desc.byteSize = idxSize + 4096;
        desc.isIndexBuffer = true;
        desc.initialState = nvrhi::ResourceStates::IndexBuffer;
        desc.keepInitialState = true;
        m_IndexBuffer = nvrhiDevice->createBuffer(desc);
        m_IndexBufferSize = desc.byteSize;
    }

    std::vector<ImDrawVert> vtxData(drawData->TotalVtxCount);
    std::vector<ImDrawIdx> idxData(drawData->TotalIdxCount);
    ImDrawVert* vtxDst = vtxData.data();
    ImDrawIdx* idxDst = idxData.data();
    for (int n = 0; n < drawData->CmdListsCount; n++)
    {
        const ImDrawList* cmdList = drawData->CmdLists[n];
        memcpy(vtxDst, cmdList->VtxBuffer.Data, cmdList->VtxBuffer.Size * sizeof(ImDrawVert));
        memcpy(idxDst, cmdList->IdxBuffer.Data, cmdList->IdxBuffer.Size * sizeof(ImDrawIdx));
        vtxDst += cmdList->VtxBuffer.Size;
        idxDst += cmdList->IdxBuffer.Size;
    }
    commandList->writeBuffer(m_VertexBuffer, vtxData.data(), vtxSize);
    commandList->writeBuffer(m_IndexBuffer, idxData.data(), idxSize);
}

void ImGuiRenderer::CreatePipeline(const nvrhi::FramebufferInfo& fbInfo)
{
    auto nvrhiDevice = m_Context.GetNVRHIDevice();
    std::filesystem::path shaderDir = gs::utils::GetExecutableDir() / "Shaders";
    nvrhi::ShaderHandle vs = gs::utils::LoadShader(nvrhiDevice, shaderDir / "imgui.vert.spv", nvrhi::ShaderType::Vertex);
    nvrhi::ShaderHandle ps = gs::utils::LoadShader(nvrhiDevice, shaderDir / "imgui.frag.spv", nvrhi::ShaderType::Pixel);

    nvrhi::VertexAttributeDesc attrs[] = {
        nvrhi::VertexAttributeDesc().setName("POSITION").setFormat(nvrhi::Format::RG32_FLOAT).setOffset(offsetof(ImDrawVert, pos)).setElementStride(sizeof(ImDrawVert)),
        nvrhi::VertexAttributeDesc().setName("TEXCOORD").setFormat(nvrhi::Format::RG32_FLOAT).setOffset(offsetof(ImDrawVert, uv)).setElementStride(sizeof(ImDrawVert)),
        nvrhi::VertexAttributeDesc().setName("COLOR").setFormat(nvrhi::Format::RGBA8_UNORM).setOffset(offsetof(ImDrawVert, col)).setElementStride(sizeof(ImDrawVert))
    };
    nvrhi::InputLayoutHandle inputLayout = nvrhiDevice->createInputLayout(attrs, 3, vs);

    nvrhi::GraphicsPipelineDesc pipelineDesc;
    pipelineDesc.VS = vs;
    pipelineDesc.PS = ps;
    pipelineDesc.inputLayout = inputLayout;
    pipelineDesc.primType = nvrhi::PrimitiveType::TriangleList;
    pipelineDesc.addBindingLayout(m_BindingLayout);
    pipelineDesc.renderState.blendState.targets[0]
        .setBlendEnable(true)
        .setSrcBlend(nvrhi::BlendFactor::SrcAlpha)
        .setDestBlend(nvrhi::BlendFactor::InvSrcAlpha)
        .setBlendOp(nvrhi::BlendOp::Add)
        .setSrcBlendAlpha(nvrhi::BlendFactor::One)
        .setDestBlendAlpha(nvrhi::BlendFactor::InvSrcAlpha)
        .setBlendOpAlpha(nvrhi::BlendOp::Add);
    pipelineDesc.renderState.depthStencilState.depthTestEnable = false;
    pipelineDesc.renderState.depthStencilState.depthWriteEnable = false;
    pipelineDesc.renderState.rasterState.cullMode = nvrhi::RasterCullMode::None;
    m_Pipeline = nvrhiDevice->createGraphicsPipeline(pipelineDesc, fbInfo);
}
