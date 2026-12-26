#pragma once
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include "UI/IPanel.h"

namespace gs::ui {

struct StatusBarInfo
{
    float fps = 0.0f;
    float frameTimeMs = 0.0f;
    size_t gaussianCount = 0;
    uint32_t viewportWidth = 0;
    uint32_t viewportHeight = 0;
    bool isLoading = false;
    float loadProgress = 0.0f;
    std::string loadStage;
    std::string statusMessage;
    bool statusIsError = false;
    bool isDirty = false;
};

struct FileMenuCallbacks
{
    std::function<void()> onOpenPLY;
    std::function<void()> onOpenProject;
    std::function<void()> onSaveProject;
    std::function<void()> onSaveProjectAs;
    std::function<void()> onExportPLY;
    std::function<void()> onSaveScreenshot;
    std::function<void()> onExit;
    std::function<bool()> hasScene;
    std::function<bool()> isBusy;
    std::function<const std::vector<std::string>&()> getRecentFiles;
    std::function<void(const std::string&)> onOpenRecent;
    std::function<void()> onClearRecent;
};

struct EditMenuCallbacks
{
    std::function<void()> onUndo;
    std::function<void()> onRedo;
    std::function<bool()> canUndo;
    std::function<bool()> canRedo;
};

struct PreferencesCallbacks
{
    std::function<bool()> getLightTheme;
    std::function<void(bool)> setLightTheme;
    std::function<float()> getCameraSpeed;
    std::function<void(float)> setCameraSpeed;
    std::function<float()> getCameraSensitivity;
    std::function<void(float)> setCameraSensitivity;
    std::function<void()> onOpenLogsFolder;
};

struct AboutInfo
{
    std::string version = "1.0.0";
    std::string gpuName = "Unknown GPU";
    double vramGB = 0.0;
    std::string vulkanVersion = "1.3";
};

class DockspaceLayout
{
public:
    void BeginDockspace(
        const std::vector<std::unique_ptr<IPanel>>& panels,
        const FileMenuCallbacks& fileCallbacks,
        const EditMenuCallbacks& editCallbacks,
        const PreferencesCallbacks& prefCallbacks);

    void EndDockspace(
        const StatusBarInfo& statusInfo,
        const PreferencesCallbacks& prefCallbacks,
        const AboutInfo& aboutInfo);

    void RequestResetLayout() { m_ResetLayout = true; }
    void RequestUnsavedChangesModal(
        std::string promptText,
        std::function<void()> onSave,
        std::function<void()> onDontSave,
        std::function<void()> onCancel = nullptr);
    void RequestErrorModal(std::string title, std::string message);
    void RequestConfirmModal(
        std::string title,
        std::string message,
        std::string confirmLabel,
        std::function<void()> onConfirm,
        std::function<void()> onCancel = nullptr);

private:
    void BuildDefaultLayout(ImGuiID dockspaceId, ImVec2 dockspaceSize, const std::vector<std::unique_ptr<IPanel>>& panels);
    void RenderMenuBar(
        const std::vector<std::unique_ptr<IPanel>>& panels,
        const FileMenuCallbacks& fileCallbacks,
        const EditMenuCallbacks& editCallbacks);
    void RenderModals(const PreferencesCallbacks& prefCallbacks, const AboutInfo& aboutInfo);
    void RenderStatusBar(const StatusBarInfo& statusInfo);

private:
    bool m_LayoutInitialized = false;
    bool m_ResetLayout = false;
    bool m_ShowAboutModal = false;
    bool m_ShowShortcutsModal = false;
    bool m_ShowPreferencesModal = false;

    bool m_ShowUnsavedModal = false;
    std::string m_UnsavedPromptText;
    std::function<void()> m_UnsavedOnSave;
    std::function<void()> m_UnsavedOnDontSave;
    std::function<void()> m_UnsavedOnCancel;

    bool m_ShowErrorModal = false;
    std::string m_ErrorTitle;
    std::string m_ErrorMessage;

    bool m_ShowConfirmModal = false;
    std::string m_ConfirmTitle;
    std::string m_ConfirmMessage;
    std::string m_ConfirmLabel = "Confirm";
    std::function<void()> m_ConfirmOnOk;
    std::function<void()> m_ConfirmOnCancel;

    float m_StatusBarHeight = 26.0f;
};

} // namespace gs::ui
