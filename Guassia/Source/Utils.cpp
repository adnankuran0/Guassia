#include "Utils.h"
#include <algorithm>
#ifdef _WIN32
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")
#endif

namespace {

#ifdef _WIN32
std::wstring Utf8ToWide(const std::string& str)
{
    if (str.empty())
        return {};
    const int sizeNeeded = MultiByteToWideChar(CP_UTF8, 0, str.c_str(), static_cast<int>(str.size()), nullptr, 0);
    if (sizeNeeded <= 0)
        return std::filesystem::path(str).wstring();
    std::wstring result(static_cast<size_t>(sizeNeeded), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, str.c_str(), static_cast<int>(str.size()), result.data(), sizeNeeded);
    return result;
}

std::string WideToUtf8(const std::wstring& wstr)
{
    if (wstr.empty())
        return {};
    const int sizeNeeded = WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), static_cast<int>(wstr.size()), nullptr, 0, nullptr, nullptr);
    if (sizeNeeded <= 0)
        return std::filesystem::path(wstr).string();
    std::string result(static_cast<size_t>(sizeNeeded), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), static_cast<int>(wstr.size()), result.data(), sizeNeeded, nullptr, nullptr);
    return result;
}

void CopyDefaultFileName(const std::string& defaultName, wchar_t* filePath, size_t maxChars)
{
    if (defaultName.empty() || maxChars == 0)
        return;
    const std::wstring wide = Utf8ToWide(defaultName);
    const size_t copyLen = std::min<size_t>(wide.size(), maxChars - 1);
    std::copy_n(wide.data(), copyLen, filePath);
    filePath[copyLen] = L'\0';
}
#endif

} // namespace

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

std::filesystem::path gs::utils::GetAppDataDir()
{
#ifdef _WIN32
    PWSTR appDataPath = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &appDataPath)) && appDataPath)
    {
        std::filesystem::path dir = std::filesystem::path(appDataPath) / L"Guassia";
        CoTaskMemFree(appDataPath);
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        if (!ec)
            return dir;
    }
#endif
    return GetExecutableDir();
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

void gs::utils::ShowFatalMessageBox(const std::string& title, const std::string& message)
{
#ifdef _WIN32
    const std::wstring wTitle = Utf8ToWide(title);
    const std::wstring wMsg = Utf8ToWide(message);
    MessageBoxW(nullptr, wMsg.c_str(), wTitle.c_str(), MB_OK | MB_ICONERROR | MB_TASKMODAL);
#else
    (void)title;
    (void)message;
#endif
}

void gs::utils::OpenDirectoryInExplorer(const std::filesystem::path& dir)
{
#ifdef _WIN32
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    ShellExecuteW(nullptr, L"explore", dir.wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#else
    (void)dir;
#endif
}

std::string gs::utils::OpenPLYFileDialog(const std::string& initialDir)
{
#ifdef _WIN32
    wchar_t filePath[MAX_PATH] = {};
    const std::wstring wInitDir = Utf8ToWide(initialDir);

    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.lpstrFilter = L"PLY Files (*.ply)\0*.ply\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = filePath;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrInitialDir = wInitDir.empty() ? nullptr : wInitDir.c_str();
    ofn.Flags = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;

    if (GetOpenFileNameW(&ofn))
        return WideToUtf8(filePath);
#else
    (void)initialDir;
#endif
    return "";
}

std::string gs::utils::OpenProjectFileDialog(const std::string& initialDir)
{
#ifdef _WIN32
    wchar_t filePath[MAX_PATH] = {};
    const std::wstring wInitDir = Utf8ToWide(initialDir);

    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.lpstrFilter = L"Guassia Project (*.guassia)\0*.guassia\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = filePath;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrInitialDir = wInitDir.empty() ? nullptr : wInitDir.c_str();
    ofn.Flags = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;

    if (GetOpenFileNameW(&ofn))
        return WideToUtf8(filePath);
#else
    (void)initialDir;
#endif
    return "";
}

std::string gs::utils::SaveProjectFileDialog(const std::string& defaultName, const std::string& initialDir)
{
#ifdef _WIN32
    wchar_t filePath[MAX_PATH] = {};
    CopyDefaultFileName(defaultName, filePath, MAX_PATH);
    const std::wstring wInitDir = Utf8ToWide(initialDir);

    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.lpstrFilter = L"Guassia Project (*.guassia)\0*.guassia\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = filePath;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrInitialDir = wInitDir.empty() ? nullptr : wInitDir.c_str();
    ofn.lpstrDefExt = L"guassia";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;

    if (GetSaveFileNameW(&ofn))
        return WideToUtf8(filePath);
#else
    (void)defaultName;
    (void)initialDir;
#endif
    return "";
}

std::string gs::utils::SavePLYFileDialog(const std::string& defaultName, const std::string& initialDir)
{
#ifdef _WIN32
    wchar_t filePath[MAX_PATH] = {};
    CopyDefaultFileName(defaultName, filePath, MAX_PATH);
    const std::wstring wInitDir = Utf8ToWide(initialDir);

    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.lpstrFilter = L"PLY Files (*.ply)\0*.ply\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = filePath;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrInitialDir = wInitDir.empty() ? nullptr : wInitDir.c_str();
    ofn.lpstrDefExt = L"ply";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;

    if (GetSaveFileNameW(&ofn))
        return WideToUtf8(filePath);
#else
    (void)defaultName;
    (void)initialDir;
#endif
    return "";
}

std::string gs::utils::SavePNGFileDialog(const std::string& defaultName, const std::string& initialDir)
{
#ifdef _WIN32
    wchar_t filePath[MAX_PATH] = {};
    CopyDefaultFileName(defaultName, filePath, MAX_PATH);
    const std::wstring wInitDir = Utf8ToWide(initialDir);

    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.lpstrFilter = L"PNG Image (*.png)\0*.png\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = filePath;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrInitialDir = wInitDir.empty() ? nullptr : wInitDir.c_str();
    ofn.lpstrDefExt = L"png";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;

    if (GetSaveFileNameW(&ofn))
        return WideToUtf8(filePath);
#else
    (void)defaultName;
    (void)initialDir;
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
