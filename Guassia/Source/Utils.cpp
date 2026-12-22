#include "Utils.h"
#ifdef _WIN32
#include <commdlg.h>
#pragma comment(lib, "comdlg32.lib")
#endif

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

std::string gs::utils::OpenPLYFileDialog()
{
#ifdef _WIN32
    wchar_t filePath[MAX_PATH] = {};

    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.lpstrFilter = L"PLY Files (*.ply)\0*.ply\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = filePath;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;

    if (GetOpenFileNameW(&ofn))
        return std::filesystem::path(filePath).string();
#endif
    return "";
}

nvrhi::ShaderHandle gs::utils::LoadShader(nvrhi::IDevice* nvrhiDevice, const std::filesystem::path& path, nvrhi::ShaderType type)
{
    auto binary = gs::utils::ReadFile(path.string());

    nvrhi::ShaderDesc shaderDesc;
    shaderDesc.shaderType = type;
    return nvrhiDevice->createShader(shaderDesc, binary.data(), binary.size());

}