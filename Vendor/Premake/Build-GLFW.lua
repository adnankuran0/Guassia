project "GLFW"
    kind "StaticLib"
    language "C"
    staticruntime "off"

    targetdir ("%{wks.location}/Binaries/" .. OutputDir .. "/%{prj.name}")
    objdir ("%{wks.location}/Binaries/Intermediates/" .. OutputDir .. "/%{prj.name}")

    files
    {
        "../GLFW/include/GLFW/glfw3.h",
        "../GLFW/include/GLFW/glfw3native.h",
        "../GLFW/src/context.c",
        "../GLFW/src/init.c",
        "../GLFW/src/input.c",
        "../GLFW/src/monitor.c",
        "../GLFW/src/null_init.c",
        "../GLFW/src/null_joystick.c",
        "../GLFW/src/null_monitor.c",
        "../GLFW/src/null_window.c",
        "../GLFW/src/platform.c",
        "../GLFW/src/vulkan.c",
        "../GLFW/src/window.c"
    }

    filter "system:windows"
        systemversion "latest"

        files
        {
            "../GLFW/src/win32_init.c",
            "../GLFW/src/win32_joystick.c",
            "../GLFW/src/win32_module.c",
            "../GLFW/src/win32_monitor.c",
            "../GLFW/src/win32_time.c",
            "../GLFW/src/win32_thread.c",
            "../GLFW/src/win32_window.c",
            "../GLFW/src/wgl_context.c",
            "../GLFW/src/egl_context.c",
            "../GLFW/src/osmesa_context.c"
        }

        defines
        {
            "_GLFW_WIN32",
            "_CRT_SECURE_NO_WARNINGS"
        }

    filter "configurations:Debug"
        runtime "Debug"
        symbols "on"

    filter "configurations:Release"
        runtime "Release"
        optimize "on"

    filter "configurations:Dist"
        runtime "Release"
        optimize "on"
        symbols "off"