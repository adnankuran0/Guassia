#include "UI/Panels/ViewportPanel.h"
#include "UI/UITheme.h"
#include <algorithm>

namespace gs::ui {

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
}

}
