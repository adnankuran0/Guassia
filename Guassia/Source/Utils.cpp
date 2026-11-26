#include "Utils.h"

std::filesystem::path gs::utils::GetExecutableDir()
{
#ifdef _WIN32
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    return std::filesystem::path(path).parent_path();
#else
    return std::filesystem::canonical("/proc/self/exe").parent_path();
#endif
}


std::vector<uint8_t> gs::utils::ReadFile(const std::string& filename)
{
    std::ifstream file(filename, std::ios::ate | std::ios::binary);
    if (!file.is_open())
        throw std::runtime_error("Failed to open file: " + filename);

    size_t fileSize = static_cast<size_t>(file.tellg());
    file.seekg(0);
    std::vector<uint8_t> buffer(fileSize);
    file.read(reinterpret_cast<char*>(buffer.data()), fileSize);
    return buffer;
}

nvrhi::ShaderHandle gs::utils::LoadShader(nvrhi::IDevice* nvrhiDevice, const std::filesystem::path& path, nvrhi::ShaderType type)
{
    auto binary = gs::utils::ReadFile(path.string());

    nvrhi::ShaderDesc shaderDesc;
    shaderDesc.shaderType = type;
    return nvrhiDevice->createShader(shaderDesc, binary.data(), binary.size());

}