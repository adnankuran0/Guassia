#pragma once
#include <filesystem>
#include <fstream>
#ifdef _WIN32
#include <windows.h>
#endif
#include "GraphicsContext.h"

namespace gs::utils {

std::filesystem::path GetExecutableDir();
std::filesystem::path GetAppDataDir();
std::vector<uint8_t> ReadFile(const std::string& filename);
void ShowFatalMessageBox(const std::string& title, const std::string& message);
void OpenDirectoryInExplorer(const std::filesystem::path& dir);
std::string OpenPLYFileDialog(const std::string& initialDir = "");
std::string OpenProjectFileDialog(const std::string& initialDir = "");
std::string SaveProjectFileDialog(const std::string& defaultName = "", const std::string& initialDir = "");
std::string SavePLYFileDialog(const std::string& defaultName = "", const std::string& initialDir = "");
std::string SavePNGFileDialog(const std::string& defaultName = "", const std::string& initialDir = "");

// Renderer utils
nvrhi::ShaderHandle LoadShader(nvrhi::IDevice* nvrhiDevice, const std::filesystem::path& path, nvrhi::ShaderType type);
nvrhi::BufferHandle CreateStorageBuffer(GraphicsContext&, const void* data, size_t size, size_t stride);
nvrhi::BufferHandle CreateUniformBuffer(GraphicsContext&, size_t size);

};