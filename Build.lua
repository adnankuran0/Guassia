-- premake5.lua
workspace "Guassia"
   architecture "x64"
   configurations { "Debug", "Release", "Dist" }
   startproject "Guassia"

   -- Workspace-wide build options for MSVC
   filter "system:windows"
      buildoptions { "/EHsc", "/Zc:preprocessor", "/Zc:__cplusplus" }

OutputDir = "%{cfg.system}-%{cfg.architecture}/%{cfg.buildcfg}"

group "Dependencies"
    include "Vendor/Premake/Build-GLFW.lua"
    include "Vendor/Premake/Build-NVRHI.lua"
    include "Vendor/Premake/Build-ImGui.lua"
group ""

include "Guassia/Build-Guassia.lua"