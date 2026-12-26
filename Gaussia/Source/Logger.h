#pragma once
#include <filesystem>
#include <string>

namespace gs {

enum class LogLevel
{
    Info = 0,
    Warn,
    Error
};

class Logger
{
public:
    static void Init();
    static void Shutdown();
    static void Flush();
    static void Log(LogLevel level, const std::string& message);
    static std::filesystem::path GetLogPath();
};

} // namespace gs

#define GS_LOG_INFO(msg)  ::gs::Logger::Log(::gs::LogLevel::Info, (msg))
#define GS_LOG_WARN(msg)  ::gs::Logger::Log(::gs::LogLevel::Warn, (msg))
#define GS_LOG_ERROR(msg) ::gs::Logger::Log(::gs::LogLevel::Error, (msg))
