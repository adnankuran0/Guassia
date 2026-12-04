#pragma once
#include <cstdint>
#include "nvrhi/nvrhi.h"
#include "glm/glm.hpp"

namespace gs
{

class GPUSorter
{
public:
    GPUSorter(nvrhi::IDevice* device, nvrhi::IBuffer* gaussianBuffer, uint32_t count);
    void Sort(nvrhi::ICommandList* cmd, const glm::mat4& modelView);
    nvrhi::IBuffer* GetSortedIndicesBuffer() const { return m_ValsA; }

private:
    uint32_t m_Count = 0;
    uint32_t m_NumBlocks = 0;
    uint32_t m_HistSize = 0;
    uint32_t m_ScanBlocksL1 = 0;
    uint32_t m_ScanBlocksL2 = 0;

    nvrhi::BufferHandle m_KeysA;
    nvrhi::BufferHandle m_KeysB;
    nvrhi::BufferHandle m_ValsA;
    nvrhi::BufferHandle m_ValsB;
    nvrhi::BufferHandle m_Histograms;
    nvrhi::BufferHandle m_BlockSumsL1;
    nvrhi::BufferHandle m_BlockSumsL2;
    nvrhi::BufferHandle m_DummyBuf;

    nvrhi::ComputePipelineHandle m_KeysPipeline;
    nvrhi::ComputePipelineHandle m_HistPipeline;
    nvrhi::ComputePipelineHandle m_ScanPipeline;
    nvrhi::ComputePipelineHandle m_ScanAddPipeline;
    nvrhi::ComputePipelineHandle m_ScatterPipeline;

    nvrhi::BindingSetHandle m_KeysBindingSet;
    nvrhi::BindingSetHandle m_HistBindingSets[2];
    nvrhi::BindingSetHandle m_ScanL0BindingSet;
    nvrhi::BindingSetHandle m_ScanL1BindingSet;
    nvrhi::BindingSetHandle m_ScanL2BindingSet;
    nvrhi::BindingSetHandle m_AddL1BindingSet;
    nvrhi::BindingSetHandle m_AddL0BindingSet;
    nvrhi::BindingSetHandle m_ScatterBindingSets[2];
};

}
