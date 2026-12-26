#pragma once
#include <cstdint>
#include <string>
#include "nvrhi/nvrhi.h"

namespace gs {

bool SaveTextureAsPNG(
    nvrhi::IDevice* device,
    nvrhi::ITexture* texture,
    uint32_t width,
    uint32_t height,
    const std::string& path,
    std::string& outError);

} // namespace gs
