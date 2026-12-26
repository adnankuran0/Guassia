#include "Logger.h"
#include "Utils.h"
#include <chrono>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <mutex>
#include <sstream>

namespace gs {

namespace {
std::mutex g_LogMutex;
std::ofstream g_LogFile;
std::filesystem::path g_LogPath;

std::string CurrentTimestamp()
{
    const auto now = std::chrono::system_clock::now();
    const std::time_t tt = std::chrono::system_clock::to_time_t(now);
    std::tm tmBuf{};
#ifdef _WIN32
    localtime_s(&tmBuf, &tt);
#else
    localtime_r(&tt, &tmBuf);
#endif
    std::ostringstream oss;
    oss << std::put_time(&tmBuf, "%Y-%m-%d %H:%M:%S");
    return oss.str();
}

const char* LevelTag(LogLevel level)
{
    switch (level)
    {
    case LogLevel::Info:  return "INFO";
    case LogLevel::Warn:  return "WARN";
    case LogLevel::Error: return "ERROR";
    default:              return "INFO";
    }
}
} // namespace

void Logger::Init()
{
    std::lock_guard<std::mutex> lock(g_LogMutex);
    if (g_LogFile.is_open())
        return;

    const std::filesystem::path logDir = utils::GetAppDataDir() / "logs";
    std::error_code ec;
    std::filesystem::create_directories(logDir, ec);

    g_LogPath = logDir / "gaussia.log";
    const std::filesystem::path prevPath = logDir / "gaussia.prev.log";
    if (std::filesystem::exists(g_LogPath, ec) && !ec)
    {
        std::filesystem::remove(prevPath, ec);
        ec.clear();
        std::filesystem::rename(g_LogPath, prevPath, ec);
    }

    g_LogFile.open(g_LogPath, std::ios::out | std::ios::trunc);
    if (g_LogFile.is_open())
    {
        g_LogFile << "[" << CurrentTimestamp() << "] [INFO] Gaussia logger initialized: " << g_LogPath.string() << "\n";
        g_LogFile.flush();
    }
}

void Logger::Shutdown()
{
    std::lock_guard<std::mutex> lock(g_LogMutex);
    if (g_LogFile.is_open())
    {
        g_LogFile << "[" << CurrentTimestamp() << "] [INFO] Gaussia logger shutdown.\n";
        g_LogFile.flush();
        g_LogFile.close();
    }
}

void Logger::Flush()
{
    std::lock_guard<std::mutex> lock(g_LogMutex);
    if (g_LogFile.is_open())
        g_LogFile.flush();
}

void Logger::Log(LogLevel level, const std::string& message)
{
    const std::string line = "[" + CurrentTimestamp() + "] [" + LevelTag(level) + "] " + message + "\n";
    std::lock_guard<std::mutex> lock(g_LogMutex);
    if (g_LogFile.is_open())
    {
        g_LogFile << line;
        if (level == LogLevel::Error || level == LogLevel::Warn)
            g_LogFile.flush();
    }
#ifndef DIST
    std::cerr << line;
#endif
}

std::filesystem::path Logger::GetLogPath()
{
    std::lock_guard<std::mutex> lock(g_LogMutex);
    return g_LogPath;
}

} // namespace gs
