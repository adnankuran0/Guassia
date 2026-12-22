#include "Editor/MeasureTool.h"
#include "Editor/SplatEditor.h"
#include "UI/UITheme.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace gs::editor {

namespace {
    constexpr const char* kUnitLabels[] = { "u", "m", "cm", "mm" };
    constexpr int kUnitCount = 4;

    void DrawLabelPill(ImDrawList* drawList, const ImVec2& center, const char* text, ImU32 textColor, ImU32 bgColor, ImU32 borderColor)
    {
        const ImVec2 textSize = ImGui::CalcTextSize(text);
        const ImVec2 pad(6.0f, 3.0f);
        const ImVec2 minPos(center.x - textSize.x * 0.5f - pad.x, center.y - textSize.y * 0.5f - pad.y);
        const ImVec2 maxPos(center.x + textSize.x * 0.5f + pad.x, center.y + textSize.y * 0.5f + pad.y);
        drawList->AddRectFilled(minPos, maxPos, bgColor, 4.0f);
        drawList->AddRect(minPos, maxPos, borderColor, 4.0f, 0, 1.0f);
        drawList->AddText(ImVec2(center.x - textSize.x * 0.5f, center.y - textSize.y * 0.5f), textColor, text);
    }

    void DrawDashedLine(ImDrawList* drawList, const ImVec2& a, const ImVec2& b, ImU32 color, float thickness, float dashLen = 6.0f, float gapLen = 4.0f)
    {
        const float dx = b.x - a.x;
        const float dy = b.y - a.y;
        const float len = std::sqrt(dx * dx + dy * dy);
        if (len < 1e-3f)
            return;

        const float nx = dx / len;
        const float ny = dy / len;
        const float step = dashLen + gapLen;
        for (float t = 0.0f; t < len; t += step)
        {
            const float tEnd = std::min(t + dashLen, len);
            drawList->AddLine(
                ImVec2(a.x + nx * t, a.y + ny * t),
                ImVec2(a.x + nx * tEnd, a.y + ny * tEnd),
                color,
                thickness);
        }
    }
}

void MeasureTool::OnCancel()
{
    m_HasPendingA = false;
}

void MeasureTool::ClearMeasurements()
{
    m_Measurements.clear();
    m_HasPendingA = false;
}

const char* MeasureTool::GetUnitLabel() const
{
    if (m_UnitIndex >= 0 && m_UnitIndex < kUnitCount)
        return kUnitLabels[m_UnitIndex];
    return kUnitLabels[0];
}

bool MeasureTool::ProjectToScreen(const glm::vec3& localPos, const ViewportInput& input, ImVec2& outScreen) const
{
    const glm::vec4 clip = input.proj * input.modelView * glm::vec4(localPos, 1.0f);
    if (clip.w <= 0.0001f)
        return false;

    const glm::vec3 ndc = glm::vec3(clip) / clip.w;
    if (ndc.z < 0.0f || ndc.z > 1.0f)
        return false;

    const float px = (ndc.x * 0.5f + 0.5f) * input.viewportSize.x;
    const float py = (0.5f - ndc.y * 0.5f) * input.viewportSize.y;
    outScreen = ImVec2(input.imageMin.x + px, input.imageMin.y + py);
    return true;
}

void MeasureTool::OnInput(const ViewportInput& input, SplatEditor& editor)
{
    glm::vec3 pickedPos(0.0f);
    if (editor.ConsumeDepthPickResult(pickedPos))
    {
        if (!m_HasPendingA)
        {
            m_PendingA = pickedPos;
            m_HasPendingA = true;
        }
        else
        {
            m_Measurements.push_back({ m_PendingA, pickedPos });
            m_HasPendingA = false;
        }
    }

    if (!input.isHovered || !input.leftClicked || !editor.HasScene())
        return;

    if (input.viewportSize.x < 1.0f || input.viewportSize.y < 1.0f)
        return;

    const uint32_t maxX = static_cast<uint32_t>(input.viewportSize.x) - 1u;
    const uint32_t maxY = static_cast<uint32_t>(input.viewportSize.y) - 1u;
    const uint32_t px = std::clamp<uint32_t>(static_cast<uint32_t>(std::max(0.0f, input.mousePos.x)), 0u, maxX);
    const uint32_t py = std::clamp<uint32_t>(static_cast<uint32_t>(std::max(0.0f, input.mousePos.y)), 0u, maxY);

    editor.RequestDepthPick(px, py, input.modelView, input.proj, input.viewportSize);
}

void MeasureTool::OnDrawOverlay(ImDrawList* drawList, const ViewportInput& input) const
{
    const ImU32 lineColor = IM_COL32(250, 204, 21, 235);
    const ImU32 lineShadow = IM_COL32(0, 0, 0, 150);
    const ImU32 pointFill = IM_COL32(250, 204, 21, 255);
    const ImU32 pointRing = IM_COL32(15, 23, 42, 240);
    const ImU32 pillBg = IM_COL32(15, 18, 24, 220);
    const ImU32 pillBorder = IM_COL32(250, 204, 21, 180);
    const ImU32 textColor = IM_COL32(248, 250, 252, 255);
    const char* unit = GetUnitLabel();

    for (size_t i = 0; i < m_Measurements.size(); ++i)
    {
        const auto& m = m_Measurements[i];
        ImVec2 screenA, screenB;
        const bool visA = ProjectToScreen(m.pointA, input, screenA);
        const bool visB = ProjectToScreen(m.pointB, input, screenB);
        if (!visA || !visB)
            continue;

        drawList->AddLine(screenA, screenB, lineShadow, 4.0f);
        drawList->AddLine(screenA, screenB, lineColor, 2.0f);

        drawList->AddCircleFilled(screenA, 5.0f, pointFill);
        drawList->AddCircle(screenA, 5.5f, pointRing, 0, 1.5f);
        drawList->AddCircleFilled(screenB, 5.0f, pointFill);
        drawList->AddCircle(screenB, 5.5f, pointRing, 0, 1.5f);

        const glm::vec3 diff = (m.pointB - m.pointA) * m_UnitScale;
        const float dist = glm::length(diff);
        char labelBuf[64];
        std::snprintf(labelBuf, sizeof(labelBuf), "#%zu  %.3f %s", i + 1, dist, unit);

        const ImVec2 mid((screenA.x + screenB.x) * 0.5f, (screenA.y + screenB.y) * 0.5f - 14.0f);
        DrawLabelPill(drawList, mid, labelBuf, textColor, pillBg, pillBorder);
    }

    if (m_HasPendingA)
    {
        ImVec2 screenA;
        if (ProjectToScreen(m_PendingA, input, screenA))
        {
            const ImVec2 cursor(input.imageMin.x + input.mousePos.x, input.imageMin.y + input.mousePos.y);
            DrawDashedLine(drawList, screenA, cursor, IM_COL32(250, 204, 21, 190), 1.8f);
            drawList->AddCircleFilled(screenA, 5.5f, pointFill);
            drawList->AddCircle(screenA, 6.0f, pointRing, 0, 1.5f);
            DrawLabelPill(drawList, ImVec2(screenA.x, screenA.y - 18.0f), "A", textColor, pillBg, pillBorder);
        }
    }

    if (input.isHovered)
    {
        const ImVec2 cursor(input.imageMin.x + input.mousePos.x, input.imageMin.y + input.mousePos.y);
        const ImU32 crossColor = IM_COL32(250, 204, 21, 200);
        drawList->AddLine(ImVec2(cursor.x - 8.0f, cursor.y), ImVec2(cursor.x - 3.0f, cursor.y), crossColor, 1.2f);
        drawList->AddLine(ImVec2(cursor.x + 3.0f, cursor.y), ImVec2(cursor.x + 8.0f, cursor.y), crossColor, 1.2f);
        drawList->AddLine(ImVec2(cursor.x, cursor.y - 8.0f), ImVec2(cursor.x, cursor.y - 3.0f), crossColor, 1.2f);
        drawList->AddLine(ImVec2(cursor.x, cursor.y + 3.0f), ImVec2(cursor.x, cursor.y + 8.0f), crossColor, 1.2f);
    }
}

void MeasureTool::OnRenderInspector()
{
    ImGui::TextDisabled("Click point A then point B to measure.");
    ImGui::TextDisabled("Esc cancels the active point A.");
    ImGui::Spacing();

    ImGui::DragFloat("Scale", &m_UnitScale, 0.01f, 0.0001f, 100000.0f, "%.4f");
    ImGui::Combo("Unit", &m_UnitIndex, kUnitLabels, kUnitCount);
    ImGui::Checkbox("Show dX/dY/dZ", &m_ShowComponents);

    ImGui::Spacing();
    if (m_HasPendingA)
    {
        ImGui::TextColored(gs::ui::ThemeColors::Warning, "Pending A: (%.2f, %.2f, %.2f)", m_PendingA.x, m_PendingA.y, m_PendingA.z);
        if (ImGui::SmallButton("Cancel A"))
            OnCancel();
        ImGui::Spacing();
    }

    ImGui::Separator();
    ImGui::Text("Measurements (%zu)", m_Measurements.size());
    if (!m_Measurements.empty())
    {
        ImGui::SameLine();
        if (ImGui::SmallButton("Clear All"))
        {
            ClearMeasurements();
            return;
        }
    }

    const char* unit = GetUnitLabel();
    size_t removeIdx = m_Measurements.size();
    for (size_t i = 0; i < m_Measurements.size(); ++i)
    {
        const auto& m = m_Measurements[i];
        const glm::vec3 diff = (m.pointB - m.pointA) * m_UnitScale;
        const float dist = glm::length(diff);

        ImGui::PushID(static_cast<int>(i));
        ImGui::Text("#%zu  %.3f %s", i + 1, dist, unit);
        ImGui::SameLine();
        if (ImGui::SmallButton("X"))
            removeIdx = i;

        if (m_ShowComponents)
        {
            ImGui::TextDisabled("   dX %.3f  dY %.3f  dZ %.3f", std::fabs(diff.x), std::fabs(diff.y), std::fabs(diff.z));
        }
        ImGui::PopID();
    }

    if (removeIdx < m_Measurements.size())
        m_Measurements.erase(m_Measurements.begin() + static_cast<ptrdiff_t>(removeIdx));
}

} // namespace gs::editor
