#include "UI/UIManager.h"

namespace gs::ui {

void UIManager::OnUpdate(float dt)
{
    for (auto& panel : m_Panels)
    {
        if (panel->IsOpen())
            panel->OnUpdate(dt);
    }
}

void UIManager::Render(const StatusBarInfo& statusInfo)
{
    m_Layout.BeginDockspace(m_Panels, m_OnOpenRequested, m_OnExitRequested, m_EditCallbacks);

    for (auto& panel : m_Panels)
    {
        if (!panel->IsOpen())
            continue;

        std::string windowName = panel->GetImGuiWindowName();
        bool isViewport = (panel->GetDefaultDockSlot() == DockSlot::Center);

        if (isViewport)
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));

        if (ImGui::Begin(windowName.c_str(), panel->GetOpenPtr(), panel->GetWindowFlags()))
        {
            panel->OnRender();
        }
        ImGui::End();

        if (isViewport)
            ImGui::PopStyleVar();
    }

    m_Layout.EndDockspace(statusInfo);
}

}
