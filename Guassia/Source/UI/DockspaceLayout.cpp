#include "UI/DockspaceLayout.h"
#include "UI/UITheme.h"
#include "imgui_internal.h"
#include <filesystem>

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

void DockspaceLayout::RequestErrorModal(std::string title, std::string message)
{
    m_ErrorTitle = std::move(title);
    m_ErrorMessage = std::move(message);
    m_ShowErrorModal = true;
}

void DockspaceLayout::RequestConfirmModal(
    std::string title,
    std::string message,
    std::string confirmLabel,
    std::function<void()> onConfirm,
    std::function<void()> onCancel)
{
    m_ConfirmTitle = std::move(title);
    m_ConfirmMessage = std::move(message);
    m_ConfirmLabel = confirmLabel.empty() ? "Confirm" : std::move(confirmLabel);
    m_ConfirmOnOk = std::move(onConfirm);
    m_ConfirmOnCancel = std::move(onCancel);
    m_ShowConfirmModal = true;
}

void DockspaceLayout::BeginDockspace(
    const std::vector<std::unique_ptr<IPanel>>& panels,
    const FileMenuCallbacks& fileCallbacks,
    const EditMenuCallbacks& editCallbacks,
    const PreferencesCallbacks& /*prefCallbacks*/)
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
        if (ImGui::IsKeyPressed(ImGuiKey_Comma, false))
        {
            m_ShowPreferencesModal = true;
        }
        else if (ImGui::IsKeyPressed(ImGuiKey_Z, false))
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

    if (!io.WantTextInput && !isBusy && ImGui::IsKeyPressed(ImGuiKey_F12, false))
    {
        if (fileCallbacks.onSaveScreenshot)
            fileCallbacks.onSaveScreenshot();
    }

    if (!io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_F1, false))
    {
        m_ShowShortcutsModal = true;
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

void DockspaceLayout::EndDockspace(
    const StatusBarInfo& statusInfo,
    const PreferencesCallbacks& prefCallbacks,
    const AboutInfo& aboutInfo)
{
    RenderModals(prefCallbacks, aboutInfo);
    ImGui::End(); // ##GuassiaDockspaceHost
    RenderStatusBar(statusInfo);
}

void DockspaceLayout::RenderModals(const PreferencesCallbacks& prefCallbacks, const AboutInfo& aboutInfo)
{
    const ImVec2 center = ImGui::GetMainViewport()->GetCenter();

    // About Modal
    if (m_ShowAboutModal)
    {
        ImGui::OpenPopup("About Guassia");
        m_ShowAboutModal = false;
    }
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal("About Guassia", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::TextColored(ThemeColors::Accent, "Guassia v%s", aboutInfo.version.c_str());
        ImGui::Separator();
        ImGui::TextUnformatted("3D Gaussian Splatting Editor & Viewer");
        ImGui::TextDisabled("NVRHI / Vulkan + Dear ImGui Docking");
        ImGui::Spacing();
        ImGui::Text("GPU: %s", aboutInfo.gpuName.c_str());
        ImGui::Text("Vulkan API: %s", aboutInfo.vulkanVersion.c_str());
        if (aboutInfo.vramGB > 0.0)
            ImGui::Text("VRAM: %.2f GB", aboutInfo.vramGB);
        ImGui::Spacing();
        if (ImGui::Button("Close", ImVec2(120.0f, 0.0f)))
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    // Keyboard Shortcuts Modal
    if (m_ShowShortcutsModal)
    {
        ImGui::OpenPopup("Keyboard Shortcuts");
        m_ShowShortcutsModal = false;
    }
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(500.0f, 0.0f), ImGuiCond_Appearing);
    if (ImGui::BeginPopupModal("Keyboard Shortcuts", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        auto section = [](const char* title)
        {
            ImGui::Spacing();
            ImGui::TextColored(ThemeColors::Accent, "%s", title);
            ImGui::Separator();
        };
        auto row = [](const char* key, const char* desc)
        {
            ImGui::Text("%-18s", key);
            ImGui::SameLine(180.0f);
            ImGui::TextDisabled("%s", desc);
        };

        section("File & Project");
        row("Ctrl+O", "Open PLY file");
        row("Ctrl+Shift+O", "Open .guassia project");
        row("Ctrl+S", "Save project");
        row("Ctrl+Shift+S", "Save project as...");
        row("Ctrl+E", "Export edited PLY");
        row("F12", "Save PNG screenshot");

        section("Edit");
        row("Ctrl+Z / Ctrl+Y", "Undo / Redo");
        row("Ctrl+A / Ctrl+I", "Select All / Invert Selection");
        row("Del / Backspace", "Delete selected splats");
        row("Ctrl+,", "Preferences");

        section("Viewport Tools");
        row("B / 1", "Box Select");
        row("R / 2", "Brush Select");
        row("L / 3", "Lasso Select");
        row("M / 4", "3D Measure Tool");
        row("F / 5", "Focus Camera Tool");
        row("T / 6", "Transform Gizmo (Move/Rotate/Scale)");

        section("Navigation & FPS");
        row("RMB + WASD / QE", "Fly camera (Shift to sprint)");
        row("Alt+LMB / MMB", "Orbit focused target");
        row("Tab / ESC", "Enter / Exit FPS voxel walk mode");
        row("F1", "Show this shortcut reference");

        ImGui::Spacing();
        if (ImGui::Button("Close", ImVec2(120.0f, 0.0f)))
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    // Preferences Modal
    if (m_ShowPreferencesModal)
    {
        ImGui::OpenPopup("Preferences");
        m_ShowPreferencesModal = false;
    }
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(400.0f, 0.0f), ImGuiCond_Appearing);
    if (ImGui::BeginPopupModal("Preferences", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::TextColored(ThemeColors::Accent, "Appearance");
        ImGui::Separator();
        bool isLight = prefCallbacks.getLightTheme && prefCallbacks.getLightTheme();
        int themeIdx = isLight ? 1 : 0;
        const char* themes[] = { "Modern Dark", "Modern Light" };
        if (ImGui::Combo("Theme", &themeIdx, themes, 2))
        {
            if (prefCallbacks.setLightTheme)
                prefCallbacks.setLightTheme(themeIdx == 1);
        }

        ImGui::Spacing();
        ImGui::TextColored(ThemeColors::Accent, "Camera");
        ImGui::Separator();
        float speed = prefCallbacks.getCameraSpeed ? prefCallbacks.getCameraSpeed() : 3.0f;
        if (ImGui::SliderFloat("Fly Speed", &speed, 0.2f, 30.0f, "%.1f"))
        {
            if (prefCallbacks.setCameraSpeed)
                prefCallbacks.setCameraSpeed(speed);
        }
        float sens = prefCallbacks.getCameraSensitivity ? prefCallbacks.getCameraSensitivity() : 0.1f;
        if (ImGui::SliderFloat("Mouse Sensitivity", &sens, 0.02f, 0.6f, "%.2f"))
        {
            if (prefCallbacks.setCameraSensitivity)
                prefCallbacks.setCameraSensitivity(sens);
        }

        ImGui::Spacing();
        ImGui::TextColored(ThemeColors::Accent, "Diagnostics");
        ImGui::Separator();
        if (prefCallbacks.onOpenLogsFolder && ImGui::Button("Open Config & Logs Folder", ImVec2(-1.0f, 0.0f)))
            prefCallbacks.onOpenLogsFolder();

        ImGui::Spacing();
        if (ImGui::Button("Close", ImVec2(120.0f, 0.0f)))
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    // Unsaved Changes Modal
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

    // Error Modal
    if (m_ShowErrorModal)
    {
        ImGui::OpenPopup("Error##GuassiaErrorModal");
        m_ShowErrorModal = false;
    }
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(440.0f, 0.0f), ImGuiCond_Appearing);
    if (ImGui::BeginPopupModal("Error##GuassiaErrorModal", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::TextColored(ImVec4(0.95f, 0.35f, 0.35f, 1.00f), "%s", m_ErrorTitle.empty() ? "Error" : m_ErrorTitle.c_str());
        ImGui::Separator();
        ImGui::Spacing();
        ImGui::TextWrapped("%s", m_ErrorMessage.c_str());
        ImGui::Spacing();
        if (ImGui::Button("OK", ImVec2(120.0f, 0.0f)))
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    // Confirm Modal (e.g. VRAM budget warning)
    if (m_ShowConfirmModal)
    {
        ImGui::OpenPopup("Confirm##GuassiaConfirmModal");
        m_ShowConfirmModal = false;
    }
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(460.0f, 0.0f), ImGuiCond_Appearing);
    if (ImGui::BeginPopupModal("Confirm##GuassiaConfirmModal", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::TextColored(ThemeColors::Warning, "%s", m_ConfirmTitle.empty() ? "Confirm" : m_ConfirmTitle.c_str());
        ImGui::Separator();
        ImGui::Spacing();
        ImGui::TextWrapped("%s", m_ConfirmMessage.c_str());
        ImGui::Spacing();
        if (ImGui::Button(m_ConfirmLabel.c_str(), ImVec2(130.0f, 0.0f)))
        {
            auto cb = std::move(m_ConfirmOnOk);
            m_ConfirmOnOk = nullptr;
            m_ConfirmOnCancel = nullptr;
            ImGui::CloseCurrentPopup();
            if (cb)
                cb();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(100.0f, 0.0f)))
        {
            auto cb = std::move(m_ConfirmOnCancel);
            m_ConfirmOnOk = nullptr;
            m_ConfirmOnCancel = nullptr;
            ImGui::CloseCurrentPopup();
            if (cb)
                cb();
        }
        ImGui::EndPopup();
    }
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

        if (ImGui::BeginMenu("Open Recent", !isBusy))
        {
            const bool hasProvider = static_cast<bool>(fileCallbacks.getRecentFiles);
            if (!hasProvider || fileCallbacks.getRecentFiles().empty())
            {
                ImGui::MenuItem("(Empty)", nullptr, false, false);
            }
            else
            {
                const auto& recents = fileCallbacks.getRecentFiles();
                for (size_t i = 0; i < recents.size(); ++i)
                {
                    const std::string& fullPath = recents[i];
                    const std::string label = std::filesystem::path(fullPath).filename().string() + "##recent_" + std::to_string(i);
                    if (ImGui::MenuItem(label.c_str()))
                    {
                        if (fileCallbacks.onOpenRecent)
                            fileCallbacks.onOpenRecent(fullPath);
                    }
                    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
                        ImGui::SetTooltip("%s", fullPath.c_str());
                }
                ImGui::Separator();
                if (ImGui::MenuItem("Clear Recent"))
                {
                    if (fileCallbacks.onClearRecent)
                        fileCallbacks.onClearRecent();
                }
            }
            ImGui::EndMenu();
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
        if (ImGui::MenuItem("Save Screenshot (PNG)...", "F12", false, !isBusy))
        {
            if (fileCallbacks.onSaveScreenshot)
                fileCallbacks.onSaveScreenshot();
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
        ImGui::Separator();
        if (ImGui::MenuItem("Preferences...", "Ctrl+,"))
            m_ShowPreferencesModal = true;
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
        if (ImGui::MenuItem("Keyboard Shortcuts", "F1"))
            m_ShowShortcutsModal = true;
        ImGui::Separator();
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
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImGui::GetStyleColorVec4(ImGuiCol_MenuBarBg));

    if (ImGui::Begin("##GuassiaStatusBar", nullptr, flags))
    {
        ImGui::TextColored(ThemeColors::Accent, "GUASSIA");
        ImGui::SameLine(0.0f, 16.0f);
        ImGui::TextDisabled("|");
        ImGui::SameLine(0.0f, 16.0f);
        ImGui::Text("Gaussians: %zu", statusInfo.gaussianCount);
        ImGui::SameLine(0.0f, 16.0f);
        ImGui::TextDisabled("|");
        ImGui::SameLine(0.0f, 16.0f);
        ImGui::Text("Viewport: %ux%u", statusInfo.viewportWidth, statusInfo.viewportHeight);
        ImGui::SameLine(0.0f, 16.0f);
        ImGui::TextDisabled("|");
        ImGui::SameLine(0.0f, 16.0f);
        ImGui::Text("FPS: %.1f (%.2f ms)", statusInfo.fps, statusInfo.frameTimeMs);

        if (statusInfo.isDirty)
        {
            ImGui::SameLine(0.0f, 16.0f);
            ImGui::TextDisabled("|");
            ImGui::SameLine(0.0f, 16.0f);
            ImGui::TextColored(ThemeColors::Warning, "Unsaved*");
        }

        if (statusInfo.isLoading)
        {
            ImGui::SameLine(0.0f, 16.0f);
            ImGui::TextDisabled("|");
            ImGui::SameLine(0.0f, 16.0f);
            ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ThemeColors::Accent);
            ImGui::ProgressBar(statusInfo.loadProgress, ImVec2(140.0f, 16.0f));
            ImGui::PopStyleColor();
            if (!statusInfo.loadStage.empty())
            {
                ImGui::SameLine(0.0f, 8.0f);
                ImGui::TextDisabled("%s", statusInfo.loadStage.c_str());
            }
        }
        else if (!statusInfo.statusMessage.empty())
        {
            ImGui::SameLine(0.0f, 16.0f);
            ImGui::TextDisabled("|");
            ImGui::SameLine(0.0f, 16.0f);
            const ImVec4 msgColor = statusInfo.statusIsError ? ImVec4(0.95f, 0.35f, 0.35f, 1.00f) : ThemeColors::Accent;
            ImGui::TextColored(msgColor, "%s", statusInfo.statusMessage.c_str());
        }
    }
    ImGui::End();

    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);
}

} // namespace gs::ui
