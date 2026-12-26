#include "AppConfig.h"
#include "Logger.h"
#include "Utils.h"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <locale>
#include <sstream>

namespace gs {

namespace {

std::string Trim(const std::string& s)
{
    size_t start = 0;
    while (start < s.size() && (s[start] == ' ' || s[start] == '\t' || s[start] == '\r' || s[start] == '\n'))
        ++start;
    size_t end = s.size();
    while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\r' || s[end - 1] == '\n'))
        --end;
    return s.substr(start, end - start);
}

std::string ToLowerCopy(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

std::filesystem::path GetConfigPath()
{
    return utils::GetAppDataDir() / "config.ini";
}

} // namespace

void AppConfig::AddRecentFile(const std::string& path)
{
    if (path.empty())
        return;

    const std::string lowerNew = ToLowerCopy(path);
    recentFiles.erase(
        std::remove_if(recentFiles.begin(), recentFiles.end(), [&](const std::string& existing) {
            return ToLowerCopy(existing) == lowerNew;
        }),
        recentFiles.end());

    recentFiles.insert(recentFiles.begin(), path);
    if (recentFiles.size() > MAX_RECENT_FILES)
        recentFiles.resize(MAX_RECENT_FILES);

    std::error_code ec;
    const std::filesystem::path p(path);
    if (p.has_parent_path() && std::filesystem::exists(p.parent_path(), ec) && !ec)
        lastDirectory = p.parent_path().string();
}

AppConfig AppConfig::Load()
{
    AppConfig cfg;
    const std::filesystem::path path = GetConfigPath();
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs.is_open())
        return cfg;

    std::string line;
    while (std::getline(ifs, line))
    {
        line = Trim(line);
        if (line.empty() || line[0] == '#')
            continue;

        const size_t eq = line.find('=');
        if (eq == std::string::npos)
            continue;

        const std::string key = Trim(line.substr(0, eq));
        const std::string val = Trim(line.substr(eq + 1));

        std::istringstream iss(val);
        iss.imbue(std::locale::classic());

        if (key == "window_width")
        {
            int w = cfg.windowWidth;
            if (iss >> w)
                cfg.windowWidth = std::clamp(w, 640, 7680);
        }
        else if (key == "window_height")
        {
            int h = cfg.windowHeight;
            if (iss >> h)
                cfg.windowHeight = std::clamp(h, 480, 4320);
        }
        else if (key == "window_maximized")
        {
            int m = 0;
            if (iss >> m)
                cfg.windowMaximized = (m != 0);
        }
        else if (key == "theme")
        {
            cfg.theme = (ToLowerCopy(val) == "light") ? ThemeMode::Light : ThemeMode::Dark;
        }
        else if (key == "camera_speed")
        {
            float s = cfg.cameraSpeed;
            if (iss >> s)
                cfg.cameraSpeed = std::clamp(s, 0.1f, 50.0f);
        }
        else if (key == "camera_sensitivity")
        {
            float s = cfg.cameraSensitivity;
            if (iss >> s)
                cfg.cameraSensitivity = std::clamp(s, 0.01f, 1.0f);
        }
        else if (key == "last_directory")
        {
            cfg.lastDirectory = val;
        }
        else if (key == "recent")
        {
            if (!val.empty() && cfg.recentFiles.size() < MAX_RECENT_FILES)
                cfg.recentFiles.push_back(val);
        }
    }

    return cfg;
}

bool AppConfig::Save() const
{
    const std::filesystem::path destPath = GetConfigPath();
    const std::filesystem::path tmpPath = destPath.string() + ".tmp";

    std::error_code ec;
    std::filesystem::create_directories(destPath.parent_path(), ec);

    std::ofstream ofs(tmpPath, std::ios::binary | std::ios::trunc);
    if (!ofs.is_open())
    {
        GS_LOG_WARN("Failed to open config file for writing: " + destPath.string());
        return false;
    }

    ofs.imbue(std::locale::classic());
    ofs << "# Gaussia configuration\n";
    ofs << "window_width=" << windowWidth << "\n";
    ofs << "window_height=" << windowHeight << "\n";
    ofs << "window_maximized=" << (windowMaximized ? 1 : 0) << "\n";
    ofs << "theme=" << (theme == ThemeMode::Light ? "light" : "dark") << "\n";
    ofs << "camera_speed=" << cameraSpeed << "\n";
    ofs << "camera_sensitivity=" << cameraSensitivity << "\n";
    ofs << "last_directory=" << lastDirectory << "\n";
    for (const auto& rf : recentFiles)
        ofs << "recent=" << rf << "\n";

    ofs.flush();
    if (!ofs.good())
    {
        ofs.close();
        std::filesystem::remove(tmpPath, ec);
        return false;
    }
    ofs.close();

    std::filesystem::remove(destPath, ec);
    ec.clear();
    std::filesystem::rename(tmpPath, destPath, ec);
    if (ec)
    {
        std::filesystem::remove(tmpPath, ec);
        GS_LOG_WARN("Failed to finalize config file: " + ec.message());
        return false;
    }
    return true;
}

} // namespace gs
