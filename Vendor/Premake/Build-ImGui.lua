project "ImGui"
    kind "StaticLib"
    language "C++"
    cppdialect "C++20"
    staticruntime "off"

    targetdir ("%{wks.location}/Binaries/" .. OutputDir .. "/%{prj.name}")
    objdir ("%{wks.location}/Binaries/Intermediates/" .. OutputDir .. "/%{prj.name}")

    files
    {
        "../imgui/imconfig.h",
        "../imgui/imgui.h",
        "../imgui/imgui.cpp",
        "../imgui/imgui_draw.cpp",
        "../imgui/imgui_internal.h",
        "../imgui/imgui_tables.cpp",
        "../imgui/imgui_widgets.cpp",
        "../imgui/imgui_demo.cpp",
        "../imgui/imstb_rectpack.h",
        "../imgui/imstb_textedit.h",
        "../imgui/imstb_truetype.h",

        "../imgui/backends/imgui_impl_glfw.h",
        "../imgui/backends/imgui_impl_glfw.cpp"
    }

    includedirs
    {
        "../imgui",
        "../glfw/include",
        "%{os.getenv('VULKAN_SDK')}/Include"
    }

    defines
    {
        "NOMINMAX",
        "_CRT_SECURE_NO_WARNINGS"
    }

    buildoptions { "/utf-8" }

    filter "system:windows"
        systemversion "latest"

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