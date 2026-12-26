project "Guassia"
   kind "ConsoleApp"
   language "C++"
   cppdialect "C++20"
   staticruntime "off"

   files { 
       "Source/**.h", 
       "Source/**.cpp",
       "Source/Shaders/**.vert",
       "Source/Shaders/**.frag",
       "Source/Shaders/**.comp",
   }

    includedirs
    {
        "Source",
        "../Vendor/GLFW/include",
        "../Vendor/GLM",
        "../Vendor/imgui",
        "../Vendor/nvrhi/include",
        "../Vendor/tinyply",
        "%{os.getenv('VULKAN_SDK')}/Include"
    }

    libdirs
    {
        "%{os.getenv('VULKAN_SDK')}/Lib"
    }

    links
    {
        "GLFW",
        "NVRHI",
        "ImGui",
        "vulkan-1.lib"
    }

    defines
    {
        "NVRHI_HAS_VULKAN",
        "VK_USE_PLATFORM_WIN32_KHR",
        "VULKAN_HPP_DISPATCH_LOADER_DYNAMIC=1",
        "NOMINMAX",
        "GLM_FORCE_RADIANS",
        "GLM_FORCE_DEPTH_ZERO_TO_ONE"
    }

   targetdir ("../Binaries/" .. OutputDir .. "/%{prj.name}")
   objdir ("../Binaries/Intermediates/" .. OutputDir .. "/%{prj.name}")
   debugdir ("../Binaries/" .. OutputDir .. "/%{prj.name}")

   postbuildcommands
   {
       '{MKDIR} "%{cfg.targetdir}/Shaders"',
       '{COPYFILE} "%{prj.location}/Source/Shaders/*.spv" "%{cfg.targetdir}/Shaders/"'
   }

   filter "system:windows"
       systemversion "latest"
       defines { "WINDOWS" }
       files { "Resources/Guassia.rc" }
       links { "dbghelp.lib", "shell32.lib", "ole32.lib" }
       linkoptions { "/MANIFEST:NO" }

   filter "configurations:Debug"
       defines { "DEBUG" }
       runtime "Debug"
       symbols "On"

   filter "configurations:Release"
       defines { "RELEASE" }
       runtime "Release"
       optimize "On"
       symbols "On"

   filter "configurations:Dist"
       kind "WindowedApp"
       entrypoint "mainCRTStartup"
       defines { "DIST" }
       runtime "Release"
       optimize "On"
       symbols "Off"