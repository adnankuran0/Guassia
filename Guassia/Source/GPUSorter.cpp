#include "GPUSorter.h"
#include "Utils.h"
#include <algorithm>

namespace gs
{

struct RadixPushConstant
{
    uint32_t shift;
};

struct ScanPushConstant
{
    uint32_t level;
    uint32_t writeSums;
};

struct ScanAddPushConstant
{
    uint32_t level;
};

static nvrhi::VulkanBindingOffsets ZeroBindingOffsets()
{
    return nvrhi::VulkanBindingOffsets()
        .setShaderResourceOffset(0)
        .setSamplerOffset(0)
        .setConstantBufferOffset(0)
        .setUnorderedAccessViewOffset(0);
}

static nvrhi::BufferHandle CreateUIntBuffer(nvrhi::IDevice* device, uint32_t elementCount)
{
    nvrhi::BufferDesc desc;
    desc.byteSize = static_cast<uint64_t>(std::max(1u, elementCount)) * sizeof(uint32_t);
    desc.structStride = sizeof(uint32_t);
    desc.canHaveUAVs = true;
    desc.initialState = nvrhi::ResourceStates::UnorderedAccess;
    desc.keepInitialState = true;
    return device->createBuffer(desc);
}

GPUSorter::GPUSorter(nvrhi::IDevice* device, uint32_t maxCount, nvrhi::IBuffer* indirectBuffer)
    : m_Count(maxCount)
{
    m_NumBlocks = std::max(1u, (m_Count + 255u) / 256u);
    m_HistSize = 16u * m_NumBlocks;
    m_ScanBlocksL1 = std::max(1u, (m_HistSize + 511u) / 512u);
    m_ScanBlocksL2 = std::max(1u, (m_ScanBlocksL1 + 511u) / 512u);

    m_KeysA = CreateUIntBuffer(device, m_Count);
    m_KeysB = CreateUIntBuffer(device, m_Count);
    m_ValsA = CreateUIntBuffer(device, m_Count);
    m_ValsB = CreateUIntBuffer(device, m_Count);
    m_Histograms = CreateUIntBuffer(device, m_HistSize);
    m_BlockSumsL1 = CreateUIntBuffer(device, m_ScanBlocksL1);
    m_BlockSumsL2 = CreateUIntBuffer(device, m_ScanBlocksL2);
    m_DummyBuf = CreateUIntBuffer(device, 1u);

    std::filesystem::path shaderDir = utils::GetExecutableDir() / "Shaders";
    nvrhi::ShaderHandle histShader = utils::LoadShader(device, shaderDir / "radix_histogram.comp.spv", nvrhi::ShaderType::Compute);
    nvrhi::ShaderHandle scanShader = utils::LoadShader(device, shaderDir / "radix_scan.comp.spv", nvrhi::ShaderType::Compute);
    nvrhi::ShaderHandle scanAddShader = utils::LoadShader(device, shaderDir / "radix_scan_add.comp.spv", nvrhi::ShaderType::Compute);
    nvrhi::ShaderHandle scatterShader = utils::LoadShader(device, shaderDir / "radix_scatter.comp.spv", nvrhi::ShaderType::Compute);

    nvrhi::VulkanBindingOffsets zeroOffsets = ZeroBindingOffsets();

    nvrhi::BindingLayoutDesc histLayoutDesc;
    histLayoutDesc.visibility = nvrhi::ShaderType::Compute;
    histLayoutDesc.bindingOffsets = zeroOffsets;
    histLayoutDesc.addItem(nvrhi::BindingLayoutItem::PushConstants(0, sizeof(RadixPushConstant)));
    histLayoutDesc.addItem(nvrhi::BindingLayoutItem::StructuredBuffer_SRV(0));
    histLayoutDesc.addItem(nvrhi::BindingLayoutItem::StructuredBuffer_UAV(1));
    histLayoutDesc.addItem(nvrhi::BindingLayoutItem::StructuredBuffer_SRV(2));
    nvrhi::BindingLayoutHandle histLayout = device->createBindingLayout(histLayoutDesc);

    nvrhi::ComputePipelineDesc histPipeDesc;
    histPipeDesc.CS = histShader;
    histPipeDesc.addBindingLayout(histLayout);
    m_HistPipeline = device->createComputePipeline(histPipeDesc);

    for (uint32_t i = 0; i < 2; ++i)
    {
        nvrhi::BindingSetDesc setDesc;
        setDesc.addItem(nvrhi::BindingSetItem::PushConstants(0, sizeof(RadixPushConstant)));
        setDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_SRV(0, i == 0 ? m_KeysA.Get() : m_KeysB.Get()));
        setDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_UAV(1, m_Histograms));
        setDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_SRV(2, indirectBuffer));
        m_HistBindingSets[i] = device->createBindingSet(setDesc, histLayout);
    }

    nvrhi::BindingLayoutDesc scanLayoutDesc;
    scanLayoutDesc.visibility = nvrhi::ShaderType::Compute;
    scanLayoutDesc.bindingOffsets = zeroOffsets;
    scanLayoutDesc.addItem(nvrhi::BindingLayoutItem::PushConstants(0, sizeof(ScanPushConstant)));
    scanLayoutDesc.addItem(nvrhi::BindingLayoutItem::StructuredBuffer_UAV(0));
    scanLayoutDesc.addItem(nvrhi::BindingLayoutItem::StructuredBuffer_UAV(1));
    scanLayoutDesc.addItem(nvrhi::BindingLayoutItem::StructuredBuffer_SRV(2));
    nvrhi::BindingLayoutHandle scanLayout = device->createBindingLayout(scanLayoutDesc);

    nvrhi::ComputePipelineDesc scanPipeDesc;
    scanPipeDesc.CS = scanShader;
    scanPipeDesc.addBindingLayout(scanLayout);
    m_ScanPipeline = device->createComputePipeline(scanPipeDesc);

    {
        nvrhi::BindingSetDesc setDesc;
        setDesc.addItem(nvrhi::BindingSetItem::PushConstants(0, sizeof(ScanPushConstant)));
        setDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_UAV(0, m_Histograms));
        setDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_UAV(1, m_BlockSumsL1));
        setDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_SRV(2, indirectBuffer));
        m_ScanL0BindingSet = device->createBindingSet(setDesc, scanLayout);
    }
    {
        nvrhi::BindingSetDesc setDesc;
        setDesc.addItem(nvrhi::BindingSetItem::PushConstants(0, sizeof(ScanPushConstant)));
        setDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_UAV(0, m_BlockSumsL1));
        setDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_UAV(1, m_BlockSumsL2));
        setDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_SRV(2, indirectBuffer));
        m_ScanL1BindingSet = device->createBindingSet(setDesc, scanLayout);
    }
    {
        nvrhi::BindingSetDesc setDesc;
        setDesc.addItem(nvrhi::BindingSetItem::PushConstants(0, sizeof(ScanPushConstant)));
        setDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_UAV(0, m_BlockSumsL2));
        setDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_UAV(1, m_DummyBuf));
        setDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_SRV(2, indirectBuffer));
        m_ScanL2BindingSet = device->createBindingSet(setDesc, scanLayout);
    }

    nvrhi::BindingLayoutDesc addLayoutDesc;
    addLayoutDesc.visibility = nvrhi::ShaderType::Compute;
    addLayoutDesc.bindingOffsets = zeroOffsets;
    addLayoutDesc.addItem(nvrhi::BindingLayoutItem::PushConstants(0, sizeof(ScanAddPushConstant)));
    addLayoutDesc.addItem(nvrhi::BindingLayoutItem::StructuredBuffer_UAV(0));
    addLayoutDesc.addItem(nvrhi::BindingLayoutItem::StructuredBuffer_SRV(1));
    addLayoutDesc.addItem(nvrhi::BindingLayoutItem::StructuredBuffer_SRV(2));
    nvrhi::BindingLayoutHandle addLayout = device->createBindingLayout(addLayoutDesc);

    nvrhi::ComputePipelineDesc addPipeDesc;
    addPipeDesc.CS = scanAddShader;
    addPipeDesc.addBindingLayout(addLayout);
    m_ScanAddPipeline = device->createComputePipeline(addPipeDesc);

    {
        nvrhi::BindingSetDesc setDesc;
        setDesc.addItem(nvrhi::BindingSetItem::PushConstants(0, sizeof(ScanAddPushConstant)));
        setDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_UAV(0, m_BlockSumsL1));
        setDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_SRV(1, m_BlockSumsL2));
        setDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_SRV(2, indirectBuffer));
        m_AddL1BindingSet = device->createBindingSet(setDesc, addLayout);
    }
    {
        nvrhi::BindingSetDesc setDesc;
        setDesc.addItem(nvrhi::BindingSetItem::PushConstants(0, sizeof(ScanAddPushConstant)));
        setDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_UAV(0, m_Histograms));
        setDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_SRV(1, m_BlockSumsL1));
        setDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_SRV(2, indirectBuffer));
        m_AddL0BindingSet = device->createBindingSet(setDesc, addLayout);
    }

    nvrhi::BindingLayoutDesc scatterLayoutDesc;
    scatterLayoutDesc.visibility = nvrhi::ShaderType::Compute;
    scatterLayoutDesc.bindingOffsets = zeroOffsets;
    scatterLayoutDesc.addItem(nvrhi::BindingLayoutItem::PushConstants(0, sizeof(RadixPushConstant)));
    scatterLayoutDesc.addItem(nvrhi::BindingLayoutItem::StructuredBuffer_SRV(0));
    scatterLayoutDesc.addItem(nvrhi::BindingLayoutItem::StructuredBuffer_SRV(1));
    scatterLayoutDesc.addItem(nvrhi::BindingLayoutItem::StructuredBuffer_SRV(2));
    scatterLayoutDesc.addItem(nvrhi::BindingLayoutItem::StructuredBuffer_UAV(3));
    scatterLayoutDesc.addItem(nvrhi::BindingLayoutItem::StructuredBuffer_UAV(4));
    scatterLayoutDesc.addItem(nvrhi::BindingLayoutItem::StructuredBuffer_SRV(5));
    nvrhi::BindingLayoutHandle scatterLayout = device->createBindingLayout(scatterLayoutDesc);

    nvrhi::ComputePipelineDesc scatterPipeDesc;
    scatterPipeDesc.CS = scatterShader;
    scatterPipeDesc.addBindingLayout(scatterLayout);
    m_ScatterPipeline = device->createComputePipeline(scatterPipeDesc);

    for (uint32_t i = 0; i < 2; ++i)
    {
        nvrhi::IBuffer* kIn = (i == 0) ? m_KeysA.Get() : m_KeysB.Get();
        nvrhi::IBuffer* vIn = (i == 0) ? m_ValsA.Get() : m_ValsB.Get();
        nvrhi::IBuffer* kOut = (i == 0) ? m_KeysB.Get() : m_KeysA.Get();
        nvrhi::IBuffer* vOut = (i == 0) ? m_ValsB.Get() : m_ValsA.Get();

        nvrhi::BindingSetDesc setDesc;
        setDesc.addItem(nvrhi::BindingSetItem::PushConstants(0, sizeof(RadixPushConstant)));
        setDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_SRV(0, kIn));
        setDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_SRV(1, vIn));
        setDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_SRV(2, m_Histograms));
        setDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_UAV(3, kOut));
        setDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_UAV(4, vOut));
        setDesc.addItem(nvrhi::BindingSetItem::StructuredBuffer_SRV(5, indirectBuffer));
        m_ScatterBindingSets[i] = device->createBindingSet(setDesc, scatterLayout);
    }
}

void GPUSorter::SortIndirect(nvrhi::ICommandList* cmd, nvrhi::IBuffer* indirectBuffer)
{
    if (m_Count == 0)
        return;

    constexpr uint32_t kOffsetNumBlocks = 16u;
    constexpr uint32_t kOffsetScanL1 = 28u;
    constexpr uint32_t kOffsetScanL2 = 40u;

    for (uint32_t pass = 0; pass < 8u; ++pass)
    {
        uint32_t ping = pass & 1u;
        RadixPushConstant radixPc{ pass * 4u };

        nvrhi::ComputeState histState;
        histState.pipeline = m_HistPipeline;
        histState.addBindingSet(m_HistBindingSets[ping]);
        histState.setIndirectParams(indirectBuffer);
        cmd->setComputeState(histState);
        cmd->setPushConstants(&radixPc, sizeof(RadixPushConstant));
        cmd->dispatchIndirect(kOffsetNumBlocks);

        ScanPushConstant scanPc0{ 0u, 1u };
        nvrhi::ComputeState scanState0;
        scanState0.pipeline = m_ScanPipeline;
        scanState0.addBindingSet(m_ScanL0BindingSet);
        scanState0.setIndirectParams(indirectBuffer);
        cmd->setComputeState(scanState0);
        cmd->setPushConstants(&scanPc0, sizeof(ScanPushConstant));
        cmd->dispatchIndirect(kOffsetScanL1);

        ScanPushConstant scanPc1{ 1u, 1u };
        nvrhi::ComputeState scanState1;
        scanState1.pipeline = m_ScanPipeline;
        scanState1.addBindingSet(m_ScanL1BindingSet);
        scanState1.setIndirectParams(indirectBuffer);
        cmd->setComputeState(scanState1);
        cmd->setPushConstants(&scanPc1, sizeof(ScanPushConstant));
        cmd->dispatchIndirect(kOffsetScanL2);

        ScanPushConstant scanPc2{ 2u, 0u };
        nvrhi::ComputeState scanState2;
        scanState2.pipeline = m_ScanPipeline;
        scanState2.addBindingSet(m_ScanL2BindingSet);
        cmd->setComputeState(scanState2);
        cmd->setPushConstants(&scanPc2, sizeof(ScanPushConstant));
        cmd->dispatch(1u);

        ScanAddPushConstant addPc1{ 1u };
        nvrhi::ComputeState addState1;
        addState1.pipeline = m_ScanAddPipeline;
        addState1.addBindingSet(m_AddL1BindingSet);
        addState1.setIndirectParams(indirectBuffer);
        cmd->setComputeState(addState1);
        cmd->setPushConstants(&addPc1, sizeof(ScanAddPushConstant));
        cmd->dispatchIndirect(kOffsetScanL2);

        ScanAddPushConstant addPc0{ 0u };
        nvrhi::ComputeState addState0;
        addState0.pipeline = m_ScanAddPipeline;
        addState0.addBindingSet(m_AddL0BindingSet);
        addState0.setIndirectParams(indirectBuffer);
        cmd->setComputeState(addState0);
        cmd->setPushConstants(&addPc0, sizeof(ScanAddPushConstant));
        cmd->dispatchIndirect(kOffsetScanL1);

        nvrhi::ComputeState scatterState;
        scatterState.pipeline = m_ScatterPipeline;
        scatterState.addBindingSet(m_ScatterBindingSets[ping]);
        scatterState.setIndirectParams(indirectBuffer);
        cmd->setComputeState(scatterState);
        cmd->setPushConstants(&radixPc, sizeof(RadixPushConstant));
        cmd->dispatchIndirect(kOffsetNumBlocks);
    }
}

}
