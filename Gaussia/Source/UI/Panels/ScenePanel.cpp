#include "UI/Panels/ScenePanel.h"
#include "UI/UITheme.h"

namespace gs::ui {

ScenePanel::ScenePanel(const SceneInfo& sceneInfo)
    : m_SceneInfo(sceneInfo)
{
}

void ScenePanel::OnRender()
{
    ImGuiTreeNodeFlags rootFlags = ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;

    if (ImGui::TreeNodeEx("Gaussian Scene", rootFlags))
    {
        ImGuiTreeNodeFlags leafFlags = ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_Selected | ImGuiTreeNodeFlags_SpanAvailWidth;
        ImGui::TreeNodeEx(m_SceneInfo.fileName.empty() ? "No scene loaded" : m_SceneInfo.fileName.c_str(), leafFlags);
        ImGui::TreePop();
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::TextColored(ThemeColors::TextMuted, "Asset Details");
    if (m_SceneInfo.isLoading)
    {
        ImGui::TextColored(ThemeColors::Accent, "Loading... (%.0f%%)", m_SceneInfo.loadProgress * 100.0f);
    }
    else
    {
        ImGui::Text("Gaussians: %zu", m_SceneInfo.gaussianCount);
        ImGui::Text("SH Degree: %d", m_SceneInfo.shDegree);
    }
    ImGui::TextColored(ThemeColors::TextMuted, "Path:");
    ImGui::TextWrapped("%s", m_SceneInfo.filePath.empty() ? "None" : m_SceneInfo.filePath.c_str());
}

}
