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
    include "Vendor/GLFW/Build-GLFW.lua"
    include "Vendor/nvrhi/Build-NVRHI.lua"
group ""

include "Guassia/Build-Guassia.lua"