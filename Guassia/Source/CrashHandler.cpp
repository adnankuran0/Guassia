#include "CrashHandler.h"
#include "Logger.h"
#include "Utils.h"

#ifdef _WIN32
#include <windows.h>
#include <dbghelp.h>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <iomanip>
#include <sstream>
#pragma comment(lib, "dbghelp.lib")

namespace {

LONG WINAPI GuassiaUnhandledExceptionFilter(EXCEPTION_POINTERS* exceptionPointers)
{
    const std::filesystem::path crashDir = gs::utils::GetAppDataDir() / "crashes";
    std::error_code ec;
    std::filesystem::create_directories(crashDir, ec);

    const auto now = std::chrono::system_clock::now();
    const std::time_t tt = std::chrono::system_clock::to_time_t(now);
    std::tm tmBuf{};
    localtime_s(&tmBuf, &tt);
    std::ostringstream nameStream;
    nameStream << "Guassia_" << std::put_time(&tmBuf, "%Y%m%d_%H%M%S") << ".dmp";
    const std::filesystem::path dumpPath = crashDir / nameStream.str();

    HANDLE hFile = CreateFileW(
        dumpPath.wstring().c_str(),
        GENERIC_WRITE,
        0,
        nullptr,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);

    bool wroteDump = false;
    if (hFile != INVALID_HANDLE_VALUE)
    {
        MINIDUMP_EXCEPTION_INFORMATION mei{};
        mei.ThreadId = GetCurrentThreadId();
        mei.ExceptionPointers = exceptionPointers;
        mei.ClientPointers = FALSE;

        wroteDump = MiniDumpWriteDump(
            GetCurrentProcess(),
            GetCurrentProcessId(),
            hFile,
            MiniDumpNormal,
            &mei,
            nullptr,
            nullptr) == TRUE;
        CloseHandle(hFile);
    }

    gs::Logger::Log(gs::LogLevel::Error, std::string("Unhandled exception caught! Dump: ") + (wroteDump ? dumpPath.string() : "failed"));
    gs::Logger::Flush();

    std::string msg = "Guassia encountered an unexpected error and needs to close.\n\n";
    if (wroteDump)
        msg += "Crash dump saved to:\n" + dumpPath.string() + "\n\n";
    const auto logPath = gs::Logger::GetLogPath();
    if (!logPath.empty())
        msg += "Log file:\n" + logPath.string();

    gs::utils::ShowFatalMessageBox("Guassia - Crash Report", msg);
    return EXCEPTION_EXECUTE_HANDLER;
}

} // namespace

void gs::InstallCrashHandler()
{
    SetUnhandledExceptionFilter(GuassiaUnhandledExceptionFilter);
}
#else
void gs::InstallCrashHandler()
{
}
#endif
