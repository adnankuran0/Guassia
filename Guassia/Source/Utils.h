#pragma once
#include <filesystem>
#include <fstream>
#ifdef _WIN32
#include <windows.h>
#endif

namespace gs::utils {

std::filesystem::path GetExecutableDir();
std::vector<uint8_t> ReadFile(const std::string& filename);

};