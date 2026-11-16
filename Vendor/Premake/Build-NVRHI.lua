project "NVRHI"
    kind "StaticLib"
    language "C++"
    cppdialect "C++20"
    staticruntime "off"

    targetdir ("%{wks.location}/Binaries/" .. OutputDir .. "/%{prj.name}")
    objdir ("%{wks.location}/Binaries/Intermediates/" .. OutputDir .. "/%{prj.name}")

    files
    {
        "../nvrhi/include/nvrhi/nvrhi.h",
        "../nvrhi/include/nvrhi/nvrhiHLSL.h",
        "../nvrhi/include/nvrhi/utils.h",
        "../nvrhi/include/nvrhi/vulkan.h",
        "../nvrhi/include/nvrhi/common/**.h",
        "../nvrhi/src/common/**.h",
        "../nvrhi/src/common/**.cpp",
        "../nvrhi/src/validation/**.h",
        "../nvrhi/src/validation/**.cpp",
        "../nvrhi/src/vulkan/**.h",
        "../nvrhi/src/vulkan/**.cpp"
    }

    includedirs
    {
        "../nvrhi/include",
        "%{os.getenv('VULKAN_SDK')}/Include"
    }

    defines
    {
        "NVRHI_HAS_VULKAN",
        "VULKAN_HPP_DISPATCH_LOADER_DYNAMIC=1",
        "NOMINMAX",
        "_CRT_SECURE_NO_WARNINGS"
    }

    buildoptions { "/utf-8" }

    filter "system:windows"
        systemversion "latest"
        defines { "VK_USE_PLATFORM_WIN32_KHR" }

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