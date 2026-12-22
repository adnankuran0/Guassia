#include "UI/Panels/ViewportPanel.h"
#include "UI/UITheme.h"
#include <algorithm>

namespace gs::ui {

void ViewportPanel::SetLoadingState(
    bool isLoading,
    float progress,
    const std::string& stage,
    const std::string& fileName,
    const std::string& errorMessage)
{
    m_IsLoading = isLoading;
    m_LoadProgress = progress;
    m_LoadStage = stage;
    m_LoadFileName = fileName;
    m_LoadError = errorMessage;
}

void ViewportPanel::OnRender()
{
    m_IsHovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows);
    m_IsFocused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);

    ImVec2 avail = ImGui::GetContentRegionAvail();
    m_Width = std::max<uint32_t>(1, static_cast<uint32_t>(avail.x));
    m_Height = std::max<uint32_t>(1, static_cast<uint32_t>(avail.y));

    if (m_Texture && avail.x > 0.0f && avail.y > 0.0f)
    {
        ImGui::Image(reinterpret_cast<ImTextureID>(m_Texture), avail);
    }
    else
    {
        ImVec2 textSize = ImGui::CalcTextSize("No viewport target");
        ImGui::SetCursorPos(ImVec2((avail.x - textSize.x) * 0.5f, (avail.y - textSize.y) * 0.5f));
        ImGui::TextColored(ThemeColors::TextMuted, "No viewport target");
    }

    if (m_IsLoading || !m_LoadError.empty())
    {
        ImVec2 winPos = ImGui::GetWindowPos();
        ImVec2 contentMin = ImGui::GetWindowContentRegionMin();
        ImVec2 contentMax = ImGui::GetWindowContentRegionMax();
        ImVec2 center(
            winPos.x + (contentMin.x + contentMax.x) * 0.5f,
            winPos.y + (contentMin.y + contentMax.y) * 0.5f);

        constexpr float cardWidth = 360.0f;
        ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(cardWidth, 0.0f), ImGuiCond_Always);

        ImGuiWindowFlags overlayFlags =
            ImGuiWindowFlags_NoTitleBar |
            ImGuiWindowFlags_NoResize |
            ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoScrollbar |
            ImGuiWindowFlags_NoSavedSettings |
            ImGuiWindowFlags_NoDocking;

        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f, 16.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.09f, 0.10f, 0.12f, 0.92f));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.24f, 0.52f, 0.96f, 0.45f));

        if (ImGui::Begin("##ViewportLoadingOverlay", nullptr, overlayFlags))
        {
            if (!m_LoadError.empty())
            {
                ImGui::TextColored(ThemeColors::Warning, "Failed to Load PLY");
                ImGui::Spacing();
                ImGui::TextWrapped("%s", m_LoadError.c_str());
            }
            else
            {
                ImGui::TextColored(ThemeColors::Accent, "Loading PLY Scene");
                if (!m_LoadFileName.empty())
                {
                    ImGui::SameLine();
                    ImGui::TextColored(ThemeColors::TextMuted, "- %s", m_LoadFileName.c_str());
                }
                ImGui::Spacing();

                ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ThemeColors::Accent);
                ImGui::ProgressBar(m_LoadProgress, ImVec2(-1.0f, 18.0f));
                ImGui::PopStyleColor();

                ImGui::Spacing();
                ImGui::TextColored(ThemeColors::TextMuted, "%s", m_LoadStage.empty() ? "Preparing..." : m_LoadStage.c_str());
            }
        }
        ImGui::End();

        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar(2);
    }
}

}
