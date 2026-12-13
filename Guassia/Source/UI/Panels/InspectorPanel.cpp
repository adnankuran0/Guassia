#include "UI/Panels/InspectorPanel.h"
#include "UI/UITheme.h"

namespace gs::ui {

InspectorPanel::InspectorPanel(RenderSettings& settings, const Camera& camera)
    : m_Settings(settings), m_Camera(camera)
{
}

void InspectorPanel::OnRender()
{
    if (ImGui::CollapsingHeader("Model Transform", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::PushItemWidth(-1.0f);
        ImGui::TextColored(ThemeColors::TextMuted, "Rotation Speed");
        ImGui::SliderFloat("##RotationSpeed", &m_Settings.rotationSpeed, 0.0f, 10.0f, "%.2f rad/s");

        ImGui::TextColored(ThemeColors::TextMuted, "Model Scale");
        ImGui::SliderFloat("##ModelScale", &m_Settings.modelScale, 0.01f, 20.0f, "%.2fx");
        ImGui::PopItemWidth();
        ImGui::Spacing();
    }

    if (ImGui::CollapsingHeader("Gaussian Splatting", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::PushItemWidth(-1.0f);
        ImGui::TextColored(ThemeColors::TextMuted, "Gaussian Scale");
        ImGui::SliderFloat("##GaussianScale", &m_Settings.gaussianScale, 0.1f, 5.0f, "%.2fx");

        if (m_Settings.maxShDegree > 0)
        {
            ImGui::TextColored(ThemeColors::TextMuted, "SH Degree");
            ImGui::SliderInt("##SHDegree", &m_Settings.shDegree, 0, m_Settings.maxShDegree);
        }
        ImGui::PopItemWidth();
        ImGui::Spacing();

        if (ImGui::Button("Reset Defaults", ImVec2(-1.0f, 0.0f)))
        {
            m_Settings.rotationSpeed = 1.0f;
            m_Settings.modelScale = 1.0f;
            m_Settings.gaussianScale = 1.0f;
            m_Settings.shDegree = m_Settings.maxShDegree;
        }
        ImGui::Spacing();
    }

    if (ImGui::CollapsingHeader("Camera", ImGuiTreeNodeFlags_DefaultOpen))
    {
        glm::vec3 pos = m_Camera.GetPosition();
        ImGui::TextColored(ThemeColors::TextMuted, "Position");
        ImGui::Text("X: %.2f   Y: %.2f   Z: %.2f", pos.x, pos.y, pos.z);
        ImGui::Spacing();
        ImGui::TextColored(ThemeColors::TextMuted, "Controls: RMB + WASD / Q E, Shift to sprint, Scroll for speed");
    }
}

}
