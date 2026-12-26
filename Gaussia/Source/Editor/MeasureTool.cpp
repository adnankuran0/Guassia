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

    void DrawAngleArc(ImDrawList* drawList, const ImVec2& a, const ImVec2& b, const ImVec2& c, ImU32 color, float radius = 26.0f)
    {
        const float a1 = std::atan2(a.y - b.y, a.x - b.x);
        const float a2 = std::atan2(c.y - b.y, c.x - b.x);
        float diff = a2 - a1;
        constexpr float kPi = 3.14159265358979323846f;
        while (diff > kPi) diff -= 2.0f * kPi;
        while (diff < -kPi) diff += 2.0f * kPi;

        constexpr int kSegments = 20;
        ImVec2 prev(b.x + std::cos(a1) * radius, b.y + std::sin(a1) * radius);
        for (int i = 1; i <= kSegments; ++i)
        {
            const float t = static_cast<float>(i) / static_cast<float>(kSegments);
            const float ang = a1 + diff * t;
            const ImVec2 cur(b.x + std::cos(ang) * radius, b.y + std::sin(ang) * radius);
            drawList->AddLine(prev, cur, color, 2.0f);
            prev = cur;
        }
    }
}

void MeasureTool::SetMode(MeasureMode mode)
{
    if (m_Mode == mode)
        return;
    OnCancel();
    m_Mode = mode;
}

void MeasureTool::OnCancel()
{
    switch (m_Mode)
    {
    case MeasureMode::Distance:
        m_HasPendingA = false;
        break;
    case MeasureMode::Polyline:
        m_PendingPoly.clear();
        break;
    case MeasureMode::Angle:
        m_PendingAngle.clear();
        break;
    case MeasureMode::Calibrate:
        m_HasCalibA = false;
        m_HasCalibB = false;
        break;
    }
}

void MeasureTool::ClearMeasurements()
{
    const bool hadData = !m_Measurements.empty() || !m_Polylines.empty() || !m_Angles.empty();
    m_Measurements.clear();
    m_HasPendingA = false;
    m_Polylines.clear();
    m_PendingPoly.clear();
    m_Angles.clear();
    m_PendingAngle.clear();
    m_HasCalibA = false;
    m_HasCalibB = false;
    if (hadData)
        ++m_Revision;
}

void MeasureTool::LoadSerializedData(
    std::vector<Measurement> distances,
    std::vector<PolylineMeasurement> polylines,
    std::vector<AngleMeasurement> angles,
    float unitScale,
    int unitIndex,
    bool showComponents)
{
    m_Measurements = std::move(distances);
    m_Polylines = std::move(polylines);
    m_Angles = std::move(angles);
    m_UnitScale = (unitScale > 0.0f) ? unitScale : 1.0f;
    m_UnitIndex = std::clamp(unitIndex, 0, kUnitCount - 1);
    m_ShowComponents = showComponents;
    m_HasPendingA = false;
    m_PendingPoly.clear();
    m_PendingAngle.clear();
    m_HasCalibA = false;
    m_HasCalibB = false;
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

float MeasureTool::ComputePolylineLength(const std::vector<glm::vec3>& pts, bool closed)
{
    if (pts.size() < 2)
        return 0.0f;

    float total = 0.0f;
    for (size_t i = 1; i < pts.size(); ++i)
        total += glm::length(pts[i] - pts[i - 1]);
    if (closed && pts.size() >= 3)
        total += glm::length(pts.front() - pts.back());
    return total;
}

float MeasureTool::ComputePolygonArea(const std::vector<glm::vec3>& pts)
{
    if (pts.size() < 3)
        return 0.0f;

    glm::vec3 sum(0.0f);
    const glm::vec3& p0 = pts[0];
    for (size_t i = 1; i + 1 < pts.size(); ++i)
        sum += glm::cross(pts[i] - p0, pts[i + 1] - p0);
    return 0.5f * glm::length(sum);
}

float MeasureTool::ComputeAngleDegrees(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c)
{
    const glm::vec3 v1 = a - b;
    const glm::vec3 v2 = c - b;
    const float l1 = glm::length(v1);
    const float l2 = glm::length(v2);
    if (l1 < 1e-6f || l2 < 1e-6f)
        return 0.0f;
    const float cosTheta = glm::clamp(glm::dot(v1 / l1, v2 / l2), -1.0f, 1.0f);
    return glm::degrees(std::acos(cosTheta));
}

void MeasureTool::OnInput(const ViewportInput& input, SplatEditor& editor)
{
    glm::vec3 pickedPos(0.0f);
    if (editor.ConsumeDepthPickResult(pickedPos))
    {
        switch (m_Mode)
        {
        case MeasureMode::Distance:
            if (!m_HasPendingA)
            {
                m_PendingA = pickedPos;
                m_HasPendingA = true;
            }
            else
            {
                m_Measurements.push_back({ m_PendingA, pickedPos });
                m_HasPendingA = false;
                ++m_Revision;
            }
            break;

        case MeasureMode::Polyline:
            m_PendingPoly.push_back(pickedPos);
            break;

        case MeasureMode::Angle:
            m_PendingAngle.push_back(pickedPos);
            if (m_PendingAngle.size() == 3)
            {
                m_Angles.push_back({ m_PendingAngle[0], m_PendingAngle[1], m_PendingAngle[2] });
                m_PendingAngle.clear();
                ++m_Revision;
            }
            break;

        case MeasureMode::Calibrate:
            if (!m_HasCalibA || m_HasCalibB)
            {
                m_CalibA = pickedPos;
                m_HasCalibA = true;
                m_HasCalibB = false;
            }
            else
            {
                m_CalibB = pickedPos;
                m_HasCalibB = true;
            }
            break;
        }
    }

    if (m_Mode == MeasureMode::Polyline && m_PendingPoly.size() >= 2 &&
        !ImGui::GetIO().WantTextInput && ImGui::IsKeyPressed(ImGuiKey_Enter, false))
    {
        m_Polylines.push_back({ std::move(m_PendingPoly), false });
        m_PendingPoly.clear();
        ++m_Revision;
        return;
    }

    if (!input.isHovered || !input.leftClicked || !editor.HasScene())
        return;

    if (input.viewportSize.x < 1.0f || input.viewportSize.y < 1.0f)
        return;

    // Close polygon if clicking near P0 with >= 3 pending points
    if (m_Mode == MeasureMode::Polyline && m_PendingPoly.size() >= 3)
    {
        ImVec2 screenP0;
        if (ProjectToScreen(m_PendingPoly[0], input, screenP0))
        {
            const ImVec2 cursor(input.imageMin.x + input.mousePos.x, input.imageMin.y + input.mousePos.y);
            const float dx = cursor.x - screenP0.x;
            const float dy = cursor.y - screenP0.y;
            if ((dx * dx + dy * dy) <= (12.0f * 12.0f))
            {
                m_Polylines.push_back({ std::move(m_PendingPoly), true });
                m_PendingPoly.clear();
                ++m_Revision;
                return;
            }
        }
    }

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

    const ImU32 polyFill = IM_COL32(250, 204, 21, 38);
    const ImU32 angleColor = IM_COL32(96, 165, 250, 240);
    const ImU32 angleBorder = IM_COL32(96, 165, 250, 190);
    const ImU32 calibColor = IM_COL32(52, 211, 153, 240);
    const ImU32 calibBorder = IM_COL32(52, 211, 153, 190);

    const char* unit = GetUnitLabel();
    const ImVec2 cursor(input.imageMin.x + input.mousePos.x, input.imageMin.y + input.mousePos.y);

    // 1. Completed distance measurements
    for (size_t i = 0; i < m_Measurements.size(); ++i)
    {
        const auto& m = m_Measurements[i];
        ImVec2 screenA, screenB;
        if (!ProjectToScreen(m.pointA, input, screenA) || !ProjectToScreen(m.pointB, input, screenB))
            continue;

        drawList->AddLine(screenA, screenB, lineShadow, 4.0f);
        drawList->AddLine(screenA, screenB, lineColor, 2.0f);

        drawList->AddCircleFilled(screenA, 5.0f, pointFill);
        drawList->AddCircle(screenA, 5.5f, pointRing, 0, 1.5f);
        drawList->AddCircleFilled(screenB, 5.0f, pointFill);
        drawList->AddCircle(screenB, 5.5f, pointRing, 0, 1.5f);

        const float dist = glm::length((m.pointB - m.pointA) * m_UnitScale);
        char labelBuf[64];
        std::snprintf(labelBuf, sizeof(labelBuf), "#%zu  %.3f %s", i + 1, dist, unit);

        const ImVec2 mid((screenA.x + screenB.x) * 0.5f, (screenA.y + screenB.y) * 0.5f - 14.0f);
        DrawLabelPill(drawList, mid, labelBuf, textColor, pillBg, pillBorder);
    }

    // 2. Completed polyline / polygon measurements
    for (size_t i = 0; i < m_Polylines.size(); ++i)
    {
        const auto& poly = m_Polylines[i];
        if (poly.points.size() < 2)
            continue;

        std::vector<ImVec2> screenPts;
        screenPts.reserve(poly.points.size());
        bool allVisible = true;
        ImVec2 centroid(0.0f, 0.0f);
        for (const auto& p : poly.points)
        {
            ImVec2 sp;
            if (!ProjectToScreen(p, input, sp))
            {
                allVisible = false;
                break;
            }
            screenPts.push_back(sp);
            centroid.x += sp.x;
            centroid.y += sp.y;
        }
        if (!allVisible)
            continue;

        centroid.x /= static_cast<float>(screenPts.size());
        centroid.y /= static_cast<float>(screenPts.size());

        if (poly.closed && screenPts.size() >= 3)
        {
            for (size_t k = 1; k + 1 < screenPts.size(); ++k)
                drawList->AddTriangleFilled(screenPts[0], screenPts[k], screenPts[k + 1], polyFill);
        }

        for (size_t k = 1; k < screenPts.size(); ++k)
        {
            drawList->AddLine(screenPts[k - 1], screenPts[k], lineShadow, 4.0f);
            drawList->AddLine(screenPts[k - 1], screenPts[k], lineColor, 2.0f);
        }
        if (poly.closed && screenPts.size() >= 3)
        {
            drawList->AddLine(screenPts.back(), screenPts.front(), lineShadow, 4.0f);
            drawList->AddLine(screenPts.back(), screenPts.front(), lineColor, 2.0f);
        }

        for (const auto& sp : screenPts)
        {
            drawList->AddCircleFilled(sp, 4.5f, pointFill);
            drawList->AddCircle(sp, 5.0f, pointRing, 0, 1.5f);
        }

        char labelBuf[64];
        if (poly.closed && poly.points.size() >= 3)
        {
            const float area = ComputePolygonArea(poly.points) * m_UnitScale * m_UnitScale;
            std::snprintf(labelBuf, sizeof(labelBuf), "P%zu  %.3f %s^2", i + 1, area, unit);
        }
        else
        {
            const float len = ComputePolylineLength(poly.points, false) * m_UnitScale;
            std::snprintf(labelBuf, sizeof(labelBuf), "P%zu  %.3f %s", i + 1, len, unit);
        }
        DrawLabelPill(drawList, ImVec2(centroid.x, centroid.y - 12.0f), labelBuf, textColor, pillBg, pillBorder);
    }

    // 3. Completed angle measurements
    for (size_t i = 0; i < m_Angles.size(); ++i)
    {
        const auto& ang = m_Angles[i];
        ImVec2 sA, sB, sC;
        if (!ProjectToScreen(ang.pointA, input, sA) ||
            !ProjectToScreen(ang.vertexB, input, sB) ||
            !ProjectToScreen(ang.pointC, input, sC))
            continue;

        drawList->AddLine(sA, sB, lineShadow, 4.0f);
        drawList->AddLine(sA, sB, angleColor, 2.0f);
        drawList->AddLine(sB, sC, lineShadow, 4.0f);
        drawList->AddLine(sB, sC, angleColor, 2.0f);
        DrawAngleArc(drawList, sA, sB, sC, angleColor);

        for (const ImVec2& p : { sA, sB, sC })
        {
            drawList->AddCircleFilled(p, 4.5f, angleColor);
            drawList->AddCircle(p, 5.0f, pointRing, 0, 1.5f);
        }

        const float deg = ComputeAngleDegrees(ang.pointA, ang.vertexB, ang.pointC);
        char labelBuf[64];
        std::snprintf(labelBuf, sizeof(labelBuf), "A%zu  %.1f deg", i + 1, deg);
        DrawLabelPill(drawList, ImVec2(sB.x, sB.y - 22.0f), labelBuf, textColor, pillBg, angleBorder);
    }

    // 4. Pending preview for active mode
    if (m_Mode == MeasureMode::Distance && m_HasPendingA)
    {
        ImVec2 screenA;
        if (ProjectToScreen(m_PendingA, input, screenA))
        {
            DrawDashedLine(drawList, screenA, cursor, IM_COL32(250, 204, 21, 190), 1.8f);
            drawList->AddCircleFilled(screenA, 5.5f, pointFill);
            drawList->AddCircle(screenA, 6.0f, pointRing, 0, 1.5f);
            DrawLabelPill(drawList, ImVec2(screenA.x, screenA.y - 18.0f), "A", textColor, pillBg, pillBorder);
        }
    }
    else if (m_Mode == MeasureMode::Polyline && !m_PendingPoly.empty())
    {
        ImVec2 prev;
        bool hasPrev = false;
        ImVec2 firstScreen;
        bool hasFirst = false;
        for (size_t i = 0; i < m_PendingPoly.size(); ++i)
        {
            ImVec2 sp;
            if (!ProjectToScreen(m_PendingPoly[i], input, sp))
            {
                hasPrev = false;
                continue;
            }
            if (!hasFirst)
            {
                firstScreen = sp;
                hasFirst = true;
            }
            if (hasPrev)
            {
                drawList->AddLine(prev, sp, lineShadow, 4.0f);
                drawList->AddLine(prev, sp, lineColor, 2.0f);
            }
            drawList->AddCircleFilled(sp, i == 0 ? 5.5f : 4.5f, pointFill);
            drawList->AddCircle(sp, i == 0 ? 6.0f : 5.0f, pointRing, 0, 1.5f);
            prev = sp;
            hasPrev = true;
        }
        if (hasPrev)
            DrawDashedLine(drawList, prev, cursor, IM_COL32(250, 204, 21, 190), 1.8f);
        if (hasFirst && m_PendingPoly.size() >= 3)
        {
            const float dx = cursor.x - firstScreen.x;
            const float dy = cursor.y - firstScreen.y;
            if ((dx * dx + dy * dy) <= (12.0f * 12.0f))
                drawList->AddCircle(firstScreen, 10.0f, IM_COL32(250, 204, 21, 255), 0, 2.0f);
        }
    }
    else if (m_Mode == MeasureMode::Angle && !m_PendingAngle.empty())
    {
        ImVec2 sA;
        const bool visA = ProjectToScreen(m_PendingAngle[0], input, sA);
        if (m_PendingAngle.size() == 1 && visA)
        {
            DrawDashedLine(drawList, sA, cursor, angleColor, 1.8f);
            drawList->AddCircleFilled(sA, 5.0f, angleColor);
            drawList->AddCircle(sA, 5.5f, pointRing, 0, 1.5f);
            DrawLabelPill(drawList, ImVec2(sA.x, sA.y - 18.0f), "A", textColor, pillBg, angleBorder);
        }
        else if (m_PendingAngle.size() == 2)
        {
            ImVec2 sB;
            const bool visB = ProjectToScreen(m_PendingAngle[1], input, sB);
            if (visA && visB)
            {
                drawList->AddLine(sA, sB, lineShadow, 4.0f);
                drawList->AddLine(sA, sB, angleColor, 2.0f);
            }
            if (visB)
            {
                DrawDashedLine(drawList, sB, cursor, angleColor, 1.8f);
                drawList->AddCircleFilled(sB, 5.0f, angleColor);
                drawList->AddCircle(sB, 5.5f, pointRing, 0, 1.5f);
                DrawLabelPill(drawList, ImVec2(sB.x, sB.y - 18.0f), "B", textColor, pillBg, angleBorder);
            }
            if (visA)
            {
                drawList->AddCircleFilled(sA, 4.5f, angleColor);
                drawList->AddCircle(sA, 5.0f, pointRing, 0, 1.5f);
            }
        }
    }
    else if (m_Mode == MeasureMode::Calibrate && m_HasCalibA)
    {
        ImVec2 sA;
        if (ProjectToScreen(m_CalibA, input, sA))
        {
            if (m_HasCalibB)
            {
                ImVec2 sB;
                if (ProjectToScreen(m_CalibB, input, sB))
                {
                    drawList->AddLine(sA, sB, lineShadow, 4.0f);
                    drawList->AddLine(sA, sB, calibColor, 2.2f);
                    drawList->AddCircleFilled(sB, 5.0f, calibColor);
                    drawList->AddCircle(sB, 5.5f, pointRing, 0, 1.5f);

                    const float rawDist = glm::length(m_CalibB - m_CalibA);
                    char labelBuf[64];
                    std::snprintf(labelBuf, sizeof(labelBuf), "Ref  %.3f u", rawDist);
                    DrawLabelPill(drawList, ImVec2((sA.x + sB.x) * 0.5f, (sA.y + sB.y) * 0.5f - 14.0f), labelBuf, textColor, pillBg, calibBorder);
                }
            }
            else
            {
                DrawDashedLine(drawList, sA, cursor, calibColor, 1.8f);
            }
            drawList->AddCircleFilled(sA, 5.5f, calibColor);
            drawList->AddCircle(sA, 6.0f, pointRing, 0, 1.5f);
        }
    }

    if (input.isHovered)
    {
        ImU32 crossColor = IM_COL32(250, 204, 21, 200);
        if (m_Mode == MeasureMode::Angle)
            crossColor = angleColor;
        else if (m_Mode == MeasureMode::Calibrate)
            crossColor = calibColor;

        drawList->AddLine(ImVec2(cursor.x - 8.0f, cursor.y), ImVec2(cursor.x - 3.0f, cursor.y), crossColor, 1.2f);
        drawList->AddLine(ImVec2(cursor.x + 3.0f, cursor.y), ImVec2(cursor.x + 8.0f, cursor.y), crossColor, 1.2f);
        drawList->AddLine(ImVec2(cursor.x, cursor.y - 8.0f), ImVec2(cursor.x, cursor.y - 3.0f), crossColor, 1.2f);
        drawList->AddLine(ImVec2(cursor.x, cursor.y + 3.0f), ImVec2(cursor.x, cursor.y + 8.0f), crossColor, 1.2f);
    }
}

void MeasureTool::OnRenderInspector()
{
    // Compact 4-button mode bar
    auto modeButton = [&](const char* label, MeasureMode mode)
    {
        const bool active = (m_Mode == mode);
        if (active)
            ImGui::PushStyleColor(ImGuiCol_Button, gs::ui::ThemeColors::Accent);
        if (ImGui::Button(label))
            SetMode(mode);
        if (active)
            ImGui::PopStyleColor();
    };

    modeButton("Dist", MeasureMode::Distance);
    ImGui::SameLine();
    modeButton("Poly", MeasureMode::Polyline);
    ImGui::SameLine();
    modeButton("Angle", MeasureMode::Angle);
    ImGui::SameLine();
    modeButton("Scale##mode", MeasureMode::Calibrate);

    ImGui::Spacing();
    switch (m_Mode)
    {
    case MeasureMode::Distance:
        ImGui::TextDisabled("Click point A then point B.");
        break;
    case MeasureMode::Polyline:
        ImGui::TextDisabled("Click vertices. Enter finishes open.");
        ImGui::TextDisabled("Click first point to close area.");
        break;
    case MeasureMode::Angle:
        ImGui::TextDisabled("Click A, vertex B, then C.");
        break;
    case MeasureMode::Calibrate:
        ImGui::TextDisabled("Click two known points, enter length.");
        break;
    }

    ImGui::Spacing();
    if (ImGui::DragFloat("Scale##unitScale", &m_UnitScale, 0.01f, 0.0001f, 100000.0f, "%.4f"))
        ++m_Revision;
    if (ImGui::Combo("Unit", &m_UnitIndex, kUnitLabels, kUnitCount))
        ++m_Revision;
    if (ImGui::Checkbox("Show dX/dY/dZ", &m_ShowComponents))
        ++m_Revision;

    // Calibration controls
    if (m_Mode == MeasureMode::Calibrate)
    {
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Text("Scale Calibration");
        if (m_HasCalibA && m_HasCalibB)
        {
            const float rawDist = glm::length(m_CalibB - m_CalibA);
            ImGui::Text("Raw distance: %.4f u", rawDist);
            ImGui::DragFloat("Known Length", &m_CalibTargetLength, 0.01f, 0.0001f, 100000.0f, "%.4f");
            ImGui::Combo("Target Unit", &m_CalibUnitIndex, kUnitLabels, kUnitCount);
            if (ImGui::Button("Apply Scale", ImVec2(-1.0f, 0.0f)) && rawDist > 1e-6f)
            {
                m_UnitScale = m_CalibTargetLength / rawDist;
                m_UnitIndex = m_CalibUnitIndex;
                ++m_Revision;
            }
        }
        else if (m_HasCalibA)
        {
            ImGui::TextColored(gs::ui::ThemeColors::Warning, "Click second reference point...");
        }
        else
        {
            ImGui::TextDisabled("Click first reference point.");
        }
    }

    // Active polyline controls
    if (m_Mode == MeasureMode::Polyline && !m_PendingPoly.empty())
    {
        ImGui::Spacing();
        ImGui::TextColored(gs::ui::ThemeColors::Warning, "Active Poly: %zu pts", m_PendingPoly.size());
        if (m_PendingPoly.size() >= 2)
        {
            if (ImGui::SmallButton("Finish Open"))
            {
                m_Polylines.push_back({ std::move(m_PendingPoly), false });
                m_PendingPoly.clear();
                ++m_Revision;
            }
        }
        if (m_PendingPoly.size() >= 3)
        {
            ImGui::SameLine();
            if (ImGui::SmallButton("Close Polygon"))
            {
                m_Polylines.push_back({ std::move(m_PendingPoly), true });
                m_PendingPoly.clear();
                ++m_Revision;
            }
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Cancel"))
            OnCancel();
    }

    ImGui::Spacing();
    ImGui::Separator();

    const bool anyData = !m_Measurements.empty() || !m_Polylines.empty() || !m_Angles.empty();
    ImGui::Text("Results (%zu)", m_Measurements.size() + m_Polylines.size() + m_Angles.size());
    if (anyData)
    {
        ImGui::SameLine();
        if (ImGui::SmallButton("Clear All"))
        {
            ClearMeasurements();
            return;
        }
    }

    const char* unit = GetUnitLabel();

    // Distances
    size_t removeDist = m_Measurements.size();
    for (size_t i = 0; i < m_Measurements.size(); ++i)
    {
        const auto& m = m_Measurements[i];
        const glm::vec3 diff = (m.pointB - m.pointA) * m_UnitScale;
        const float dist = glm::length(diff);
        ImGui::PushID(static_cast<int>(i));
        ImGui::Text("#%zu  %.3f %s", i + 1, dist, unit);
        ImGui::SameLine();
        if (ImGui::SmallButton("X"))
            removeDist = i;
        if (m_ShowComponents)
            ImGui::TextDisabled("   dX %.3f  dY %.3f  dZ %.3f", std::fabs(diff.x), std::fabs(diff.y), std::fabs(diff.z));
        ImGui::PopID();
    }
    if (removeDist < m_Measurements.size())
    {
        m_Measurements.erase(m_Measurements.begin() + static_cast<ptrdiff_t>(removeDist));
        ++m_Revision;
    }

    // Polylines
    size_t removePoly = m_Polylines.size();
    for (size_t i = 0; i < m_Polylines.size(); ++i)
    {
        const auto& poly = m_Polylines[i];
        const float len = ComputePolylineLength(poly.points, poly.closed) * m_UnitScale;
        ImGui::PushID(10000 + static_cast<int>(i));
        if (poly.closed && poly.points.size() >= 3)
        {
            const float area = ComputePolygonArea(poly.points) * m_UnitScale * m_UnitScale;
            ImGui::Text("P%zu  %.3f %s^2", i + 1, area, unit);
            ImGui::SameLine();
            if (ImGui::SmallButton("X"))
                removePoly = i;
            ImGui::TextDisabled("   Perimeter %.3f %s (%zu pts)", len, unit, poly.points.size());
        }
        else
        {
            ImGui::Text("P%zu  %.3f %s", i + 1, len, unit);
            ImGui::SameLine();
            if (ImGui::SmallButton("X"))
                removePoly = i;
            ImGui::TextDisabled("   Open polyline (%zu pts)", poly.points.size());
        }
        ImGui::PopID();
    }
    if (removePoly < m_Polylines.size())
    {
        m_Polylines.erase(m_Polylines.begin() + static_cast<ptrdiff_t>(removePoly));
        ++m_Revision;
    }

    // Angles
    size_t removeAngle = m_Angles.size();
    for (size_t i = 0; i < m_Angles.size(); ++i)
    {
        const auto& ang = m_Angles[i];
        const float deg = ComputeAngleDegrees(ang.pointA, ang.vertexB, ang.pointC);
        ImGui::PushID(20000 + static_cast<int>(i));
        ImGui::Text("A%zu  %.1f deg", i + 1, deg);
        ImGui::SameLine();
        if (ImGui::SmallButton("X"))
            removeAngle = i;
        ImGui::PopID();
    }
    if (removeAngle < m_Angles.size())
    {
        m_Angles.erase(m_Angles.begin() + static_cast<ptrdiff_t>(removeAngle));
        ++m_Revision;
    }
}

} // namespace gs::editor
