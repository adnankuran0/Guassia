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
};

struct EditMenuCallbacks
{
    std::function<void()> onUndo;
    std::function<void()> onRedo;
    std::function<bool()> canUndo;
    std::function<bool()> canRedo;
};

class DockspaceLayout
{
public:
    void BeginDockspace(
        const std::vector<std::unique_ptr<IPanel>>& panels,
        const std::function<void()>& onOpenRequested,
        const std::function<void()>& onExitRequested,
        const EditMenuCallbacks& editCallbacks);

    void EndDockspace(const StatusBarInfo& statusInfo);

    void RequestResetLayout() { m_ResetLayout = true; }

private:
    void BuildDefaultLayout(ImGuiID dockspaceId, ImVec2 dockspaceSize, const std::vector<std::unique_ptr<IPanel>>& panels);
    void RenderMenuBar(
        const std::vector<std::unique_ptr<IPanel>>& panels,
        const std::function<void()>& onOpenRequested,
        const std::function<void()>& onExitRequested,
        const EditMenuCallbacks& editCallbacks);
    void RenderStatusBar(const StatusBarInfo& statusInfo);

private:
    bool m_LayoutInitialized = false;
    bool m_ResetLayout = false;
    bool m_ShowAboutModal = false;
    float m_StatusBarHeight = 26.0f;
};

}
