#include "UI/Panels/ViewportPanel.h"
#include "UI/UITheme.h"
#include "Editor/SplatEditor.h"
#include "Editor/ToolManager.h"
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

    ImVec2 imageMin(0.0f, 0.0f);
    ImVec2 imageSize(avail.x, avail.y);
    bool imageHovered = false;

    if (m_Texture && avail.x > 0.0f && avail.y > 0.0f)
    {
        ImGui::Image(reinterpret_cast<ImTextureID>(m_Texture), avail);
        imageMin = ImGui::GetItemRectMin();
        imageSize = ImGui::GetItemRectSize();
        imageHovered = ImGui::IsItemHovered();
    }
    else
    {
        ImVec2 textSize = ImGui::CalcTextSize("No viewport target");
        ImGui::SetCursorPos(ImVec2((avail.x - textSize.x) * 0.5f, (avail.y - textSize.y) * 0.5f));
        ImGui::TextColored(ThemeColors::TextMuted, "No viewport target");
    }

    if (m_Editor && m_ToolManager && !m_IsLoading && m_LoadError.empty() && m_Texture && imageSize.x > 0.0f && imageSize.y > 0.0f)
    {
        // Floating toolbar overlay (top-left of viewport)
        ImVec2 toolbarPos(imageMin.x + 12.0f, imageMin.y + 12.0f);
        ImGui::SetNextWindowPos(toolbarPos, ImGuiCond_Always);
        ImGuiWindowFlags toolbarFlags =
            ImGuiWindowFlags_NoTitleBar |
            ImGuiWindowFlags_NoResize |
            ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoScrollbar |
            ImGuiWindowFlags_NoSavedSettings |
            ImGuiWindowFlags_NoDocking |
            ImGuiWindowFlags_AlwaysAutoResize;

        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6.0f, 5.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 6.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f, 0.0f));
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.08f, 0.09f, 0.11f, 0.88f));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.24f, 0.27f, 0.34f, 0.65f));

        bool toolbarHovered = false;
        if (ImGui::Begin("##ViewportToolbar", nullptr, toolbarFlags))
        {
            toolbarHovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
            const size_t activeIdx = m_ToolManager->GetActiveIndex();
            for (size_t i = 0; i < m_ToolManager->GetToolCount(); ++i)
            {
                auto* tool = m_ToolManager->GetTool(i);
                if (!tool)
                    continue;
                if (i > 0)
                    ImGui::SameLine();

                const bool isActive = (i == activeIdx);
                if (isActive)
                    ImGui::PushStyleColor(ImGuiCol_Button, ThemeColors::Accent);
                std::string label = std::string(tool->GetName()) + " [" + std::string(tool->GetShortcutHint()) + "]";
                if (ImGui::Button(label.c_str()))
                    m_ToolManager->SetActiveTool(i);
                if (isActive)
                    ImGui::PopStyleColor();
            }

            ImGui::SameLine();
            ImGui::TextDisabled("|");
            ImGui::SameLine();

            const bool xray = m_Editor->IsXRay();
            if (xray)
                ImGui::PushStyleColor(ImGuiCol_Button, ThemeColors::Accent);
            if (ImGui::Button("X-Ray"))
                m_Editor->SetXRay(!xray);
            if (xray)
                ImGui::PopStyleColor();

            ImGui::SameLine();
            ImGui::TextDisabled("|");
            ImGui::SameLine();

            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.55f, 0.18f, 0.18f, 0.85f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.75f, 0.24f, 0.24f, 0.95f));
            if (ImGui::Button("Delete [Del]"))
                m_Editor->QueueDeleteSelected();
            ImGui::PopStyleColor(2);
        }
        ImGui::End();

        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar(3);

        ImGuiIO& io = ImGui::GetIO();
        gs::editor::ViewportInput input;
        input.mousePos = glm::vec2(io.MousePos.x - imageMin.x, io.MousePos.y - imageMin.y);
        input.imageMin = glm::vec2(imageMin.x, imageMin.y);
        input.viewportSize = glm::vec2(imageSize.x, imageSize.y);
        input.model = m_Model;
        input.modelView = m_ModelView;
        input.proj = m_Proj;
        input.isHovered = imageHovered && !toolbarHovered && !io.MouseDown[1] && !io.MouseDown[2] && !io.KeyAlt;
        input.leftDown = io.MouseDown[0] && !io.MouseDown[1] && !io.MouseDown[2] && !io.KeyAlt;
        input.leftClicked = ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !io.MouseDown[1] && !io.MouseDown[2] && !io.KeyAlt;
        input.leftReleased = ImGui::IsMouseReleased(ImGuiMouseButton_Left);
        input.shiftDown = io.KeyShift;
        input.ctrlDown = io.KeyCtrl;
        input.scrollDelta = io.MouseWheel;

        m_ToolManager->HandleGlobalShortcuts(m_IsHovered || m_IsFocused, *m_Editor);
        m_ToolManager->HandleViewportInput(input, *m_Editor);

        ImDrawList* drawList = ImGui::GetWindowDrawList();
        drawList->PushClipRect(imageMin, ImVec2(imageMin.x + imageSize.x, imageMin.y + imageSize.y), true);
        m_ToolManager->DrawActiveOverlay(drawList, input);
        drawList->PopClipRect();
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
