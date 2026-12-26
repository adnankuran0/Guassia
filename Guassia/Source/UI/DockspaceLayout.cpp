#include "UI/DockspaceLayout.h"
#include "UI/UITheme.h"
#include "imgui_internal.h"

namespace gs::ui {

void DockspaceLayout::RequestUnsavedChangesModal(
    std::string promptText,
    std::function<void()> onSave,
    std::function<void()> onDontSave,
    std::function<void()> onCancel)
{
    m_UnsavedPromptText = std::move(promptText);
    m_UnsavedOnSave = std::move(onSave);
    m_UnsavedOnDontSave = std::move(onDontSave);
    m_UnsavedOnCancel = std::move(onCancel);
    m_ShowUnsavedModal = true;
}

void DockspaceLayout::BeginDockspace(
    const std::vector<std::unique_ptr<IPanel>>& panels,
    const FileMenuCallbacks& fileCallbacks,
    const EditMenuCallbacks& editCallbacks)
{
    ImGuiIO& io = ImGui::GetIO();
    const bool hasScene = fileCallbacks.hasScene && fileCallbacks.hasScene();
    const bool isBusy = fileCallbacks.isBusy && fileCallbacks.isBusy();

    if (!io.WantTextInput && io.KeyCtrl && !isBusy)
    {
        if (ImGui::IsKeyPressed(ImGuiKey_O, false))
        {
            if (io.KeyShift)
            {
                if (fileCallbacks.onOpenProject)
                    fileCallbacks.onOpenProject();
            }
            else
            {
                if (fileCallbacks.onOpenPLY)
                    fileCallbacks.onOpenPLY();
            }
        }
        else if (ImGui::IsKeyPressed(ImGuiKey_S, false) && hasScene)
        {
            if (io.KeyShift)
            {
                if (fileCallbacks.onSaveProjectAs)
                    fileCallbacks.onSaveProjectAs();
            }
            else
            {
                if (fileCallbacks.onSaveProject)
                    fileCallbacks.onSaveProject();
            }
        }
        else if (ImGui::IsKeyPressed(ImGuiKey_E, false) && hasScene)
        {
            if (fileCallbacks.onExportPLY)
                fileCallbacks.onExportPLY();
        }
    }

    if (!io.WantTextInput && io.KeyCtrl)
    {
        if (ImGui::IsKeyPressed(ImGuiKey_Z, false))
        {
            if (io.KeyShift)
            {
                if (editCallbacks.canRedo && editCallbacks.canRedo() && editCallbacks.onRedo)
                    editCallbacks.onRedo();
            }
            else
            {
                if (editCallbacks.canUndo && editCallbacks.canUndo() && editCallbacks.onUndo)
                    editCallbacks.onUndo();
            }
        }
        else if (ImGui::IsKeyPressed(ImGuiKey_Y, false))
        {
            if (editCallbacks.canRedo && editCallbacks.canRedo() && editCallbacks.onRedo)
                editCallbacks.onRedo();
        }
    }

    const ImGuiViewport* viewport = ImGui::GetMainViewport();

    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(ImVec2(viewport->WorkSize.x, viewport->WorkSize.y - m_StatusBarHeight));
    ImGui::SetNextWindowViewport(viewport->ID);

    ImGuiWindowFlags hostFlags =
        ImGuiWindowFlags_MenuBar |
        ImGuiWindowFlags_NoDocking |
        ImGuiWindowFlags_NoTitleBar |
        ImGuiWindowFlags_NoCollapse |
        ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoBringToFrontOnFocus |
        ImGuiWindowFlags_NoNavFocus;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::Begin("##GuassiaDockspaceHost", nullptr, hostFlags);
    ImGui::PopStyleVar(3);

    RenderMenuBar(panels, fileCallbacks, editCallbacks);

    ImGuiID dockspaceId = ImGui::GetID("GuassiaMainDockspace");
    ImVec2 dockspaceSize = ImGui::GetContentRegionAvail();

    ImGuiDockNodeFlags dockFlags = ImGuiDockNodeFlags_None;
    ImGui::DockSpace(dockspaceId, dockspaceSize, dockFlags);

    if (!m_LayoutInitialized || m_ResetLayout)
    {
        BuildDefaultLayout(dockspaceId, dockspaceSize, panels);
        m_LayoutInitialized = true;
        m_ResetLayout = false;
    }
}

void DockspaceLayout::EndDockspace(const StatusBarInfo& statusInfo)
{
    if (m_ShowAboutModal)
    {
        ImGui::OpenPopup("About Guassia");
        m_ShowAboutModal = false;
    }

    ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal("About Guassia", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::TextColored(ThemeColors::Accent, "Guassia");
        ImGui::Separator();
        ImGui::TextUnformatted("3D Gaussian Splatting Viewer & Engine");
        ImGui::TextColored(ThemeColors::TextMuted, "NVRHI / Vulkan + Dear ImGui Docking");
        ImGui::Spacing();
        if (ImGui::Button("Close", ImVec2(120.0f, 0.0f)))
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    if (m_ShowUnsavedModal)
    {
        ImGui::OpenPopup("Unsaved Changes");
        m_ShowUnsavedModal = false;
    }

    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal("Unsaved Changes", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        if (m_UnsavedPromptText.empty())
            ImGui::TextUnformatted("You have unsaved changes. Save before continuing?");
        else
            ImGui::TextUnformatted(m_UnsavedPromptText.c_str());

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        if (ImGui::Button("Save", ImVec2(100.0f, 0.0f)))
        {
            auto cb = std::move(m_UnsavedOnSave);
            m_UnsavedOnSave = nullptr;
            m_UnsavedOnDontSave = nullptr;
            m_UnsavedOnCancel = nullptr;
            ImGui::CloseCurrentPopup();
            if (cb)
                cb();
        }
        ImGui::SameLine();
        if (ImGui::Button("Don't Save", ImVec2(100.0f, 0.0f)))
        {
            auto cb = std::move(m_UnsavedOnDontSave);
            m_UnsavedOnSave = nullptr;
            m_UnsavedOnDontSave = nullptr;
            m_UnsavedOnCancel = nullptr;
            ImGui::CloseCurrentPopup();
            if (cb)
                cb();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(100.0f, 0.0f)))
        {
            auto cb = std::move(m_UnsavedOnCancel);
            m_UnsavedOnSave = nullptr;
            m_UnsavedOnDontSave = nullptr;
            m_UnsavedOnCancel = nullptr;
            ImGui::CloseCurrentPopup();
            if (cb)
                cb();
        }
        ImGui::EndPopup();
    }

    ImGui::End(); // ##GuassiaDockspaceHost

    RenderStatusBar(statusInfo);
}

void DockspaceLayout::BuildDefaultLayout(
    ImGuiID dockspaceId,
    ImVec2 dockspaceSize,
    const std::vector<std::unique_ptr<IPanel>>& panels)
{
    ImGui::DockBuilderRemoveNode(dockspaceId);
    ImGui::DockBuilderAddNode(dockspaceId, ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodeSize(dockspaceId, dockspaceSize);

    ImGuiID dockCenter = dockspaceId;
    ImGuiID dockRight  = ImGui::DockBuilderSplitNode(dockCenter, ImGuiDir_Right, 0.23f, nullptr, &dockCenter);
    ImGuiID dockLeft   = ImGui::DockBuilderSplitNode(dockCenter, ImGuiDir_Left,  0.19f, nullptr, &dockCenter);
    ImGuiID dockBottom = ImGui::DockBuilderSplitNode(dockCenter, ImGuiDir_Down,  0.22f, nullptr, &dockCenter);

    for (const auto& panel : panels)
    {
        std::string windowName = panel->GetImGuiWindowName();
        switch (panel->GetDefaultDockSlot())
        {
        case DockSlot::Center:
            ImGui::DockBuilderDockWindow(windowName.c_str(), dockCenter);
            break;
        case DockSlot::Left:
            ImGui::DockBuilderDockWindow(windowName.c_str(), dockLeft);
            break;
        case DockSlot::Right:
            ImGui::DockBuilderDockWindow(windowName.c_str(), dockRight);
            break;
        case DockSlot::Bottom:
            ImGui::DockBuilderDockWindow(windowName.c_str(), dockBottom);
            break;
        }
    }

    ImGui::DockBuilderFinish(dockspaceId);
}

void DockspaceLayout::RenderMenuBar(
    const std::vector<std::unique_ptr<IPanel>>& panels,
    const FileMenuCallbacks& fileCallbacks,
    const EditMenuCallbacks& editCallbacks)
{
    if (!ImGui::BeginMenuBar())
        return;

    if (ImGui::BeginMenu("File"))
    {
        const bool hasScene = fileCallbacks.hasScene && fileCallbacks.hasScene();
        const bool isBusy = fileCallbacks.isBusy && fileCallbacks.isBusy();

        if (ImGui::MenuItem("Open PLY...", "Ctrl+O", false, !isBusy))
        {
            if (fileCallbacks.onOpenPLY)
                fileCallbacks.onOpenPLY();
        }
        if (ImGui::MenuItem("Open Project...", "Ctrl+Shift+O", false, !isBusy))
        {
            if (fileCallbacks.onOpenProject)
                fileCallbacks.onOpenProject();
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Save Project", "Ctrl+S", false, hasScene && !isBusy))
        {
            if (fileCallbacks.onSaveProject)
                fileCallbacks.onSaveProject();
        }
        if (ImGui::MenuItem("Save Project As...", "Ctrl+Shift+S", false, hasScene && !isBusy))
        {
            if (fileCallbacks.onSaveProjectAs)
                fileCallbacks.onSaveProjectAs();
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Export PLY...", "Ctrl+E", false, hasScene && !isBusy))
        {
            if (fileCallbacks.onExportPLY)
                fileCallbacks.onExportPLY();
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Exit", "Alt+F4"))
        {
            if (fileCallbacks.onExit)
                fileCallbacks.onExit();
        }
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Edit"))
    {
        const bool canUndo = editCallbacks.canUndo && editCallbacks.canUndo();
        const bool canRedo = editCallbacks.canRedo && editCallbacks.canRedo();
        if (ImGui::MenuItem("Undo", "Ctrl+Z", false, canUndo))
        {
            if (editCallbacks.onUndo)
                editCallbacks.onUndo();
        }
        if (ImGui::MenuItem("Redo", "Ctrl+Y", false, canRedo))
        {
            if (editCallbacks.onRedo)
                editCallbacks.onRedo();
        }
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("View"))
    {
        for (const auto& panel : panels)
        {
            bool open = panel->IsOpen();
            if (ImGui::MenuItem(std::string(panel->GetTitle()).c_str(), nullptr, &open))
                panel->SetOpen(open);
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Reset Layout"))
            m_ResetLayout = true;

        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Help"))
    {
        if (ImGui::MenuItem("About Guassia"))
            m_ShowAboutModal = true;
        ImGui::EndMenu();
    }

    ImGui::EndMenuBar();
}

void DockspaceLayout::RenderStatusBar(const StatusBarInfo& statusInfo)
{
    const ImGuiViewport* viewport = ImGui::GetMainViewport();

    ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x, viewport->WorkPos.y + viewport->WorkSize.y - m_StatusBarHeight));
    ImGui::SetNextWindowSize(ImVec2(viewport->WorkSize.x, m_StatusBarHeight));
    ImGui::SetNextWindowViewport(viewport->ID);

    ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoDocking |
        ImGuiWindowFlags_NoTitleBar |
        ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoScrollbar |
        ImGuiWindowFlags_NoSavedSettings;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f, 4.0f));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.075f, 0.082f, 0.094f, 1.00f));

    if (ImGui::Begin("##GuassiaStatusBar", nullptr, flags))
    {
        ImGui::TextColored(ThemeColors::Accent, "GUASSIA");
        ImGui::SameLine(0.0f, 16.0f);
        ImGui::TextColored(ThemeColors::TextMuted, "|");
        ImGui::SameLine(0.0f, 16.0f);
        ImGui::Text("Gaussians: %zu", statusInfo.gaussianCount);
        ImGui::SameLine(0.0f, 16.0f);
        ImGui::TextColored(ThemeColors::TextMuted, "|");
        ImGui::SameLine(0.0f, 16.0f);
        ImGui::Text("Viewport: %ux%u", statusInfo.viewportWidth, statusInfo.viewportHeight);
        ImGui::SameLine(0.0f, 16.0f);
        ImGui::TextColored(ThemeColors::TextMuted, "|");
        ImGui::SameLine(0.0f, 16.0f);
        ImGui::Text("FPS: %.1f (%.2f ms)", statusInfo.fps, statusInfo.frameTimeMs);

        if (statusInfo.isDirty)
        {
            ImGui::SameLine(0.0f, 16.0f);
            ImGui::TextColored(ThemeColors::TextMuted, "|");
            ImGui::SameLine(0.0f, 16.0f);
            ImGui::TextColored(ThemeColors::Warning, "Unsaved*");
        }

        if (statusInfo.isLoading)
        {
            ImGui::SameLine(0.0f, 16.0f);
            ImGui::TextColored(ThemeColors::TextMuted, "|");
            ImGui::SameLine(0.0f, 16.0f);
            ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ThemeColors::Accent);
            ImGui::ProgressBar(statusInfo.loadProgress, ImVec2(140.0f, 16.0f));
            ImGui::PopStyleColor();
            if (!statusInfo.loadStage.empty())
            {
                ImGui::SameLine(0.0f, 8.0f);
                ImGui::TextColored(ThemeColors::TextMuted, "%s", statusInfo.loadStage.c_str());
            }
        }
        else if (!statusInfo.statusMessage.empty())
        {
            ImGui::SameLine(0.0f, 16.0f);
            ImGui::TextColored(ThemeColors::TextMuted, "|");
            ImGui::SameLine(0.0f, 16.0f);
            const ImVec4 msgColor = statusInfo.statusIsError ? ImVec4(0.95f, 0.35f, 0.35f, 1.00f) : ThemeColors::Accent;
            ImGui::TextColored(msgColor, "%s", statusInfo.statusMessage.c_str());
        }
    }
    ImGui::End();

    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);
}

}
