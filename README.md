# Gaussia

Gaussia is a 3D Gaussian Splatting viewer and editor written in C++20 using Vulkan, NVRHI, GLFW, and Dear ImGui.

![Gaussia](Screenshot.png)

## Features

- GPU-accelerated 3DGS rendering with frustum culling and radix sort
- Asynchronous `.ply` loading (SH0-SH3, with fallback support for common property types) and binary `.ply` export
- `.gaussia` project files saving source path, edit mask, transform, crop settings, camera pose, bookmarks, and measurements
- Splat selection (Box, Brush, Lasso), deletion, X-Ray toggle, and GPU Undo/Redo stack
- Interactive 3D Transform gizmo (Move, Rotate, Scale) with static transform baking on export
- Real-time GPU Crop Volume (Box / Sphere, Invert, Wireframe preview) and permanent crop delete
- 3D measurement tools (distance, polyline/area, angle, scale calibration)
- Camera bookmarks with smooth transitions and PNG screenshot capture
- Voxel-based collision and FPS walkthrough mode
- Drag-and-drop file loading, recent files menu, Dark/Light themes, and persistent settings in `%APPDATA%\Gaussia\`
- File logging (`gaussia.log`), crash minidumps (`.dmp`), Vulkan 1.3 GPU validation, and pre-load VRAM warning

## Requirements

- Windows 10/11 (x64)
- GPU and drivers with Vulkan 1.3 support (Dynamic Rendering and Synchronization2)

Additional requirements for building from source:

- Visual Studio 2022 (Desktop development with C++)
- Vulkan SDK (with `VULKAN_SDK` environment variable set)

## Build

1. Clone the repository with submodules:

   ```powershell
   git clone --recursive https://github.com/adnankuran0/Gaussia.git
   cd Gaussia
   ```

2. Generate Visual Studio 2022 solution files:

   ```powershell
   Scripts\Setup-Windows.bat
   ```

3. Open `Gaussia.sln` in Visual Studio 2022 and build the `Debug`, `Release`, or `Dist` (x64) configuration.

To build the `Dist` configuration and produce a portable `.zip` archive under `Dist\`:

```powershell
powershell -ExecutionPolicy Bypass -File Scripts\Package-Dist.ps1
```

An Inno Setup 6 installer script is available at `Scripts\Gaussia-Installer.iss`.

## Keyboard Shortcuts

| Shortcut | Action |
| --- | --- |
| `Ctrl+O` | Open PLY file |
| `Ctrl+Shift+O` | Open `.gaussia` project |
| `Ctrl+S` | Save project |
| `Ctrl+Shift+S` | Save project as |
| `Ctrl+E` | Export edited PLY |
| `F12` | Save PNG screenshot |
| `Ctrl+Z` / `Ctrl+Y` | Undo / Redo |
| `Ctrl+A` / `Ctrl+I` | Select All / Invert Selection |
| `Del` / `Backspace` | Delete selected splats |
| `Ctrl+,` | Preferences |
| `B` / `1` | Box Select |
| `R` / `2` | Brush Select |
| `L` / `3` | Lasso Select |
| `M` / `4` | Measure Tool |
| `F` / `5` | Focus Tool |
| `T` / `6` | Transform Gizmo |
| `RMB + WASD / QE` | Fly camera (`Shift` to sprint) |
| `Alt+LMB` / `MMB` | Orbit focused target |
| `Tab` / `ESC` | Enter / Exit FPS walkthrough mode |
| `F1` | Show shortcuts window |
