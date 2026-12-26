#include "Application.h"
#include "CrashHandler.h"
#include "Logger.h"
#include "Utils.h"
#include <exception>
#include <string>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>

namespace {
std::string GetInitialPathFromCommandLine()
{
    int argcW = 0;
    LPWSTR* argvW = CommandLineToArgvW(GetCommandLineW(), &argcW);
    std::string result;
    if (argvW && argcW > 1 && argvW[1])
    {
        const int needed = WideCharToMultiByte(CP_UTF8, 0, argvW[1], -1, nullptr, 0, nullptr, nullptr);
        if (needed > 1)
        {
            result.resize(static_cast<size_t>(needed - 1));
            WideCharToMultiByte(CP_UTF8, 0, argvW[1], -1, result.data(), needed, nullptr, nullptr);
        }
    }
    if (argvW)
        LocalFree(argvW);
    return result;
}
} // namespace
#endif

int main(int argc, char* argv[])
{
    gs::Logger::Init();
    gs::InstallCrashHandler();

    std::string initialPath;
#ifdef _WIN32
    initialPath = GetInitialPathFromCommandLine();
    (void)argc;
    (void)argv;
#else
    if (argc > 1)
        initialPath = argv[1];
#endif

    int exitCode = 0;
    try
    {
        gs::Application app(std::move(initialPath));
        exitCode = app.Run();
    }
    catch (const std::exception& e)
    {
        GS_LOG_ERROR(std::string("Fatal startup/runtime error: ") + e.what());
        gs::utils::ShowFatalMessageBox(
            "Gaussia - Fatal Error",
            std::string(e.what()) + "\n\nLog file:\n" + gs::Logger::GetLogPath().string());
        exitCode = 1;
    }

    gs::Logger::Shutdown();
    return exitCode;
}
