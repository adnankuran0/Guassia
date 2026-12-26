#include "Editor/SelectionTools.h"
#include "Editor/SplatEditor.h"
#include "UI/UITheme.h"
#include <algorithm>
#include <cmath>

namespace gs::editor {

namespace {

ImU32 GetOverlayFillColor(SelectionMode mode)
{
    switch (mode)
    {
    case SelectionMode::Add:      return IM_COL32(70, 200, 120, 45);
    case SelectionMode::Subtract: return IM_COL32(235, 85, 85, 45);
    default:                      return IM_COL32(255, 185, 40, 45);
    }
}

ImU32 GetOverlayStrokeColor(SelectionMode mode)
{
    switch (mode)
    {
    case SelectionMode::Add:      return IM_COL32(70, 220, 130, 220);
    case SelectionMode::Subtract: return IM_COL32(245, 95, 95, 220);
    default:                      return IM_COL32(255, 195, 55, 220);
    }
}

} // namespace

// --- SelectBoxTool ---

void SelectBoxTool::OnCancel()
{
    m_IsDragging = false;
}

void SelectBoxTool::OnInput(const ViewportInput& input, SplatEditor& editor)
{
    if (input.isHovered && input.leftClicked)
    {
        m_IsDragging = true;
        m_StartPos = input.mousePos;
        m_CurrentPos = input.mousePos;
        m_ActiveMode = input.GetSelectionMode();
    }

    if (m_IsDragging)
    {
        m_CurrentPos = input.mousePos;

        if (input.leftReleased || !input.leftDown)
        {
            float minX = std::min(m_StartPos.x, m_CurrentPos.x);
            float minY = std::min(m_StartPos.y, m_CurrentPos.y);
            float maxX = std::max(m_StartPos.x, m_CurrentPos.x);
            float maxY = std::max(m_StartPos.y, m_CurrentPos.y);

            if ((maxX - minX) >= 2.0f || (maxY - minY) >= 2.0f)
            {
                EditCommand cmd;
                cmd.op = EditOp::BoxSelect;
                cmd.mode = m_ActiveMode;
                cmd.shapeParams = glm::vec4(minX, minY, maxX, maxY);
                editor.QueueEdit(cmd);
            }
            m_IsDragging = false;
        }
    }
}

void SelectBoxTool::OnDrawOverlay(ImDrawList* drawList, const ViewportInput& input) const
{
    if (!m_IsDragging)
        return;

    ImVec2 p0(
        input.imageMin.x + std::min(m_StartPos.x, m_CurrentPos.x),
        input.imageMin.y + std::min(m_StartPos.y, m_CurrentPos.y));
    ImVec2 p1(
        input.imageMin.x + std::max(m_StartPos.x, m_CurrentPos.x),
        input.imageMin.y + std::max(m_StartPos.y, m_CurrentPos.y));

    drawList->AddRectFilled(p0, p1, GetOverlayFillColor(m_ActiveMode));
    drawList->AddRect(p0, p1, GetOverlayStrokeColor(m_ActiveMode), 0.0f, 0, 1.5f);
}

void SelectBoxTool::OnRenderInspector()
{
    ImGui::TextColored(gs::ui::ThemeColors::TextMuted, "Drag a rectangle to select splats.");
    ImGui::TextColored(gs::ui::ThemeColors::TextMuted, "Shift: Add   Ctrl: Subtract");
}

// --- SelectBrushTool ---

void SelectBrushTool::OnCancel()
{
    m_IsPainting = false;
}

void SelectBrushTool::SetRadius(float r)
{
    m_Radius = std::clamp(r, 5.0f, 200.0f);
}

void SelectBrushTool::OnInput(const ViewportInput& input, SplatEditor& editor)
{
    if (input.isHovered)
    {
        if (ImGui::IsKeyPressed(ImGuiKey_LeftBracket))
            SetRadius(m_Radius - 5.0f);
        if (ImGui::IsKeyPressed(ImGuiKey_RightBracket))
            SetRadius(m_Radius + 5.0f);
    }

    if (input.isHovered && input.leftClicked)
    {
        m_IsPainting = true;
        m_ActiveMode = input.GetSelectionMode();
        m_LastPaintPos = glm::vec2(-10000.0f);

        editor.BeginEditGroup();
        if (m_ActiveMode == SelectionMode::Replace)
        {
            editor.QueueClearSelection();
        }
    }

    if (m_IsPainting)
    {
        if (!input.leftDown || input.leftReleased)
        {
            editor.EndEditGroup();
            m_IsPainting = false;
            return;
        }

        glm::vec2 delta = input.mousePos - m_LastPaintPos;
        float distSq = glm::dot(delta, delta);
        if (distSq >= 4.0f)
        {
            EditCommand cmd;
            cmd.op = EditOp::BrushSelect;
            cmd.mode = (m_ActiveMode == SelectionMode::Subtract) ? SelectionMode::Subtract : SelectionMode::Add;
            cmd.shapeParams = glm::vec4(input.mousePos.x, input.mousePos.y, m_Radius, 0.0f);
            editor.QueueEdit(cmd);
            m_LastPaintPos = input.mousePos;
        }
    }
}

void SelectBrushTool::OnDrawOverlay(ImDrawList* drawList, const ViewportInput& input) const
{
    if (!input.isHovered && !m_IsPainting)
        return;

    SelectionMode previewMode = m_IsPainting ? m_ActiveMode : input.GetSelectionMode();
    ImVec2 center(input.imageMin.x + input.mousePos.x, input.imageMin.y + input.mousePos.y);
    drawList->AddCircleFilled(center, m_Radius, GetOverlayFillColor(previewMode), 48);
    drawList->AddCircle(center, m_Radius, GetOverlayStrokeColor(previewMode), 48, 1.5f);
}

void SelectBrushTool::OnRenderInspector()
{
    ImGui::PushItemWidth(-1.0f);
    ImGui::TextColored(gs::ui::ThemeColors::TextMuted, "Brush Radius (px)");
    ImGui::SliderFloat("##BrushRadius", &m_Radius, 5.0f, 200.0f, "%.0f px");
    ImGui::PopItemWidth();
    ImGui::TextColored(gs::ui::ThemeColors::TextMuted, "[ / ] to resize. Shift: Add, Ctrl: Subtract");
}

// --- SelectLassoTool ---

void SelectLassoTool::OnCancel()
{
    m_IsDragging = false;
    m_Points.clear();
}

void SelectLassoTool::OnInput(const ViewportInput& input, SplatEditor& editor)
{
    if (input.isHovered && input.leftClicked)
    {
        m_IsDragging = true;
        m_Points.clear();
        m_Points.push_back(input.mousePos);
        m_ActiveMode = input.GetSelectionMode();
    }

    if (m_IsDragging)
    {
        if (!m_Points.empty() && m_Points.size() < SplatEditor::MAX_LASSO_POINTS)
        {
            glm::vec2 delta = input.mousePos - m_Points.back();
            if (glm::dot(delta, delta) >= 16.0f) // >= 4px apart
                m_Points.push_back(input.mousePos);
        }

        if (input.leftReleased || !input.leftDown)
        {
            if (m_Points.size() >= 3)
            {
                float minX = m_Points[0].x;
                float minY = m_Points[0].y;
                float maxX = m_Points[0].x;
                float maxY = m_Points[0].y;
                for (const auto& p : m_Points)
                {
                    minX = std::min(minX, p.x);
                    minY = std::min(minY, p.y);
                    maxX = std::max(maxX, p.x);
                    maxY = std::max(maxY, p.y);
                }

                EditCommand cmd;
                cmd.op = EditOp::LassoSelect;
                cmd.mode = m_ActiveMode;
                cmd.shapeParams = glm::vec4(minX, minY, maxX, maxY);
                cmd.lassoPoints = m_Points;
                editor.QueueEdit(cmd);
            }
            m_Points.clear();
            m_IsDragging = false;
        }
    }
}

void SelectLassoTool::OnDrawOverlay(ImDrawList* drawList, const ViewportInput& input) const
{
    if (!m_IsDragging || m_Points.size() < 2)
        return;

    std::vector<ImVec2> screenPts;
    screenPts.reserve(m_Points.size());
    for (const auto& p : m_Points)
        screenPts.emplace_back(input.imageMin.x + p.x, input.imageMin.y + p.y);

    ImU32 stroke = GetOverlayStrokeColor(m_ActiveMode);
    drawList->AddPolyline(screenPts.data(), static_cast<int>(screenPts.size()), stroke, ImDrawFlags_Closed, 1.5f);
}

void SelectLassoTool::OnRenderInspector()
{
    ImGui::TextColored(gs::ui::ThemeColors::TextMuted, "Draw a freehand loop to select splats.");
    ImGui::TextColored(gs::ui::ThemeColors::TextMuted, "Shift: Add   Ctrl: Subtract");
}

} // namespace gs::editor
