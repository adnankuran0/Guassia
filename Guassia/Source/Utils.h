#pragma once
#include <filesystem>
#include <fstream>
#ifdef _WIN32
#include <windows.h>
#endif
#include "GraphicsContext.h"

namespace gs::utils {

std::filesystem::path GetExecutableDir();
std::vector<uint8_t> ReadFile(const std::string& filename);
std::string OpenPLYFileDialog();

// Renderer utils
nvrhi::ShaderHandle LoadShader(nvrhi::IDevice* nvrhiDevice, const std::filesystem::path& path, nvrhi::ShaderType type);
nvrhi::BufferHandle CreateStorageBuffer(GraphicsContext&, const void* data, size_t size, size_t stride);
nvrhi::BufferHandle CreateUniformBuffer(GraphicsContext&, size_t size);

};