#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include "AppConfig.h"
#include "Camera.h"
#include "CameraController.h"
#include "GraphicsContext.h"
#include "ImGuiRenderer.h"
#include "ProjectFile.h"
#include "Renderer.h"
#include "SceneManager.h"
#include "Swapchain.h"
#include "Window.h"
#include "Editor/MeasureTool.h"
#include "Editor/SplatEditor.h"
#include "Editor/ToolManager.h"
#include "Physics/FPSController.h"
#include "Physics/VoxelGrid.h"
#include "UI/UIManager.h"
#include "UI/Panels/InspectorPanel.h"
#include "UI/Panels/ScenePanel.h"
#include "UI/Panels/StatsPanel.h"
#include "UI/Panels/ViewportPanel.h"

namespace gs {

class Application
{
public:
    explicit Application(std::string initialPath = {});
    ~Application();

    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;

    int Run();

private:
    void CreateViewportTargets(uint32_t w, uint32_t h);
    void SetupUI();
    void SetStatus(const std::string& msg, bool isError = false, float duration = 5.0f);
    bool HasUnsavedChanges() const;
    void RequestWithUnsavedGuard(const std::string& prompt, std::function<void()> action);
    void RequestExit();
    void OpenPathWithVramCheck(const std::string& path);
    void OpenPLYInternal(const std::string& path);
    void OpenProjectInternal(const std::string& projectPath);
    bool SaveProject(bool forceSaveAs);
    void UpdateWindowTitle();
    glm::mat4 ComputeStaticModel() const;
    bool HasNonIdentityTransform() const;
    void CenterModelToOrigin();
    void FitCropToBounds();
    void SaveConfigState();

    static bool IsProjectPath(const std::string& path);
    static bool IsPlyPath(const std::string& path);

    AppConfig m_Config;
    std::string m_InitialPath;

    std::unique_ptr<Window> m_Window;
    std::unique_ptr<GraphicsContext> m_Context;
    std::unique_ptr<Swapchain> m_Swapchain;
    std::unique_ptr<Renderer> m_Renderer;
    std::unique_ptr<ImGuiRenderer> m_ImGuiRenderer;

    Camera m_Camera;
    std::unique_ptr<CameraController> m_CameraController;
    physics::VoxelBuildSettings m_VoxelSettings{};
    physics::VoxelGrid m_VoxelGrid;
    std::unique_ptr<physics::FPSController> m_FPSController;

    editor::SplatEditor m_SplatEditor;
    editor::ToolManager m_ToolManager;
    editor::MeasureTool* m_MeasureTool = nullptr;

    SceneManager m_SceneManager;
    ui::UIManager m_UIManager;
    ui::ViewportPanel* m_ViewportPanel = nullptr;
    ui::InspectorPanel* m_InspectorPanel = nullptr;
    ui::StatsPanel* m_StatsPanel = nullptr;

    ui::RenderSettings m_RenderSettings{};
    ui::SceneInfo m_SceneInfo{};
    CropSettings m_CropSettings{};
    bool m_CropDirty = true;

    std::vector<ui::CameraBookmark> m_CameraBookmarks;
    uint64_t m_BookmarkRevision = 0;
    uint64_t m_SavedBookmarkRevision = 0;
    uint64_t m_SavedMeasureRevision = 0;

    std::string m_CurrentProjectPath;
    std::optional<ProjectData> m_PendingProjectData;

    uint32_t m_VpWidth = 0;
    uint32_t m_VpHeight = 0;
    nvrhi::TextureHandle m_HdrColor;
    nvrhi::TextureHandle m_ViewportDepth;
    nvrhi::TextureHandle m_ViewportColor;
    nvrhi::FramebufferHandle m_HdrFramebuffer;
    nvrhi::FramebufferHandle m_DepthOnlyFramebuffer;
    nvrhi::FramebufferHandle m_ViewportFramebuffer;
    nvrhi::BindingSetHandle m_BlitBindingSet;

    bool m_OpenFileDialogRequested = false;
    bool m_OpenProjectDialogRequested = false;
    bool m_ExportPlyDialogRequested = false;
    bool m_ScreenshotDialogRequested = false;
    bool m_SaveProjectRequested = false;
    bool m_SaveProjectAsRequested = false;
    bool m_ForceClose = false;
    std::string m_PendingScreenshotPath;

    std::string m_StatusMessage;
    bool m_StatusIsError = false;
    float m_StatusMessageTimer = 0.0f;
    std::string m_LastWindowTitle;
    glm::mat4 m_CurrentModel = glm::mat4(1.0f);
    glm::mat4 m_StaticModel = glm::mat4(1.0f);
};

} // namespace gs
