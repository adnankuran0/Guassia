#pragma once
#include <string>
#include <vector>

namespace gs {

enum class ThemeMode
{
    Dark = 0,
    Light = 1
};

struct AppConfig
{
    int windowWidth = 1280;
    int windowHeight = 720;
    bool windowMaximized = false;
    ThemeMode theme = ThemeMode::Dark;
    float cameraSpeed = 3.0f;
    float cameraSensitivity = 0.1f;
    std::string lastDirectory;
    std::vector<std::string> recentFiles;

    static constexpr size_t MAX_RECENT_FILES = 10;

    void AddRecentFile(const std::string& path);
    static AppConfig Load();
    bool Save() const;
};

} // namespace gs
