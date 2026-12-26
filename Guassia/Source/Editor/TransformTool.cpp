#include "Editor/TransformTool.h"
#include "UI/UITheme.h"
#include <algorithm>
#include <cmath>

namespace gs::editor {

namespace {
constexpr float kGizmoPixelLength = 84.0f;
constexpr float kRingPixelRadius = 64.0f;
constexpr float kPickThresholdPx = 10.0f;
constexpr float kTwoPi = 6.28318530717958647692f;
}

TransformTool::TransformTool(gs::ui::RenderSettings& settings, std::function<void()> onCenterToOrigin)
    : m_Settings(settings)
    , m_OnCenterToOrigin(std::move(onCenterToOrigin))
{
}

void TransformTool::OnDeactivate()
{
    m_IsDragging = false;
    m_ActiveAxis = -1;
    m_HoveredAxis = -1;
}

void TransformTool::OnCancel()
{
    if (m_IsDragging)
    {
        m_Settings.modelPosition = m_DragStartPos;
        m_Settings.modelRotation = m_DragStartRot;
        m_Settings.modelScale = m_DragStartScale;
        m_IsDragging = false;
        m_ActiveAxis = -1;
    }
}

bool TransformTool::ProjectWorldPoint(const glm::vec3& worldPos, const ViewportInput& input, ImVec2& outScreen) const
{
    const glm::mat4 view = input.modelView * glm::inverse(input.model);
    const glm::vec4 clip = input.proj * view * glm::vec4(worldPos, 1.0f);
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

float TransformTool::DistanceToSegment(const ImVec2& p, const ImVec2& a, const ImVec2& b)
{
    const float abx = b.x - a.x;
    const float aby = b.y - a.y;
    const float lenSq = abx * abx + aby * aby;
    if (lenSq < 1e-4f)
        return std::hypot(p.x - a.x, p.y - a.y);

    const float t = std::clamp(((p.x - a.x) * abx + (p.y - a.y) * aby) / lenSq, 0.0f, 1.0f);
    const float cx = a.x + abx * t;
    const float cy = a.y + aby * t;
    return std::hypot(p.x - cx, p.y - cy);
}

int TransformTool::HitTestAxis(const ViewportInput& input) const
{
    if (!input.isHovered)
        return -1;

    const glm::vec3 origin = m_Settings.modelPosition;
    ImVec2 sOrigin;
    if (!ProjectWorldPoint(origin, input, sOrigin))
        return -1;

    const ImVec2 cursor(input.imageMin.x + input.mousePos.x, input.imageMin.y + input.mousePos.y);
    const glm::vec3 axes[3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };

    // Estimate world length corresponding to ~kGizmoPixelLength pixels
    const glm::mat4 view = input.modelView * glm::inverse(input.model);
    const glm::vec4 viewOrigin = view * glm::vec4(origin, 1.0f);
    const float depth = std::max(0.1f, -viewOrigin.z);
    const float projScale = std::max(0.01f, std::fabs(input.proj[1][1]));
    const float worldLen = (2.0f * depth * kGizmoPixelLength) / (projScale * std::max(1.0f, input.viewportSize.y));

    float bestDist = kPickThresholdPx;
    int bestAxis = -1;

    if (m_Mode == TransformMode::Rotate)
    {
        const float ringWorldR = worldLen * (kRingPixelRadius / kGizmoPixelLength);
        constexpr int kSegs = 32;
        for (int axis = 0; axis < 3; ++axis)
        {
            const glm::vec3 u = axes[(axis + 1) % 3];
            const glm::vec3 v = axes[(axis + 2) % 3];
            ImVec2 prev;
            bool hasPrev = false;
            for (int i = 0; i <= kSegs; ++i)
            {
                const float a = (static_cast<float>(i) / static_cast<float>(kSegs)) * kTwoPi;
                const glm::vec3 wp = origin + (u * std::cos(a) + v * std::sin(a)) * ringWorldR;
                ImVec2 sp;
                if (ProjectWorldPoint(wp, input, sp))
                {
                    if (hasPrev)
                    {
                        const float d = DistanceToSegment(cursor, prev, sp);
                        if (d < bestDist)
                        {
                            bestDist = d;
                            bestAxis = axis;
                        }
                    }
                    prev = sp;
                    hasPrev = true;
                }
                else
                {
                    hasPrev = false;
                }
            }
        }
    }
    else
    {
        for (int axis = 0; axis < 3; ++axis)
        {
            ImVec2 sEnd;
            if (!ProjectWorldPoint(origin + axes[axis] * worldLen, input, sEnd))
                continue;
            const float d = DistanceToSegment(cursor, sOrigin, sEnd);
            if (d < bestDist)
            {
                bestDist = d;
                bestAxis = axis;
            }
        }
    }

    return bestAxis;
}

void TransformTool::OnInput(const ViewportInput& input, SplatEditor& /*editor*/)
{
    if (!m_IsDragging)
    {
        m_HoveredAxis = HitTestAxis(input);
        if (input.leftClicked && m_HoveredAxis >= 0)
        {
            m_IsDragging = true;
            m_ActiveAxis = m_HoveredAxis;
            m_DragStartMouse = input.mousePos;
            m_DragStartPos = m_Settings.modelPosition;
            m_DragStartRot = m_Settings.modelRotation;
            m_DragStartScale = m_Settings.modelScale;

            const glm::vec3 origin = m_Settings.modelPosition;
            const glm::vec3 axes[3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
            const glm::mat4 view = input.modelView * glm::inverse(input.model);
            const glm::vec4 viewOrigin = view * glm::vec4(origin, 1.0f);
            const float depth = std::max(0.1f, -viewOrigin.z);
            const float projScale = std::max(0.01f, std::fabs(input.proj[1][1]));
            const float worldLen = (2.0f * depth * kGizmoPixelLength) / (projScale * std::max(1.0f, input.viewportSize.y));

            ImVec2 sOrigin, sEnd;
            if (ProjectWorldPoint(origin, input, sOrigin) && ProjectWorldPoint(origin + axes[m_ActiveAxis] * worldLen, input, sEnd))
            {
                const float dx = sEnd.x - sOrigin.x;
                const float dy = sEnd.y - sOrigin.y;
                const float pxLen = std::hypot(dx, dy);
                if (pxLen > 1.0f)
                {
                    m_DragAxisDirScreen = glm::vec2(dx / pxLen, dy / pxLen);
                    m_DragWorldPerPixel = worldLen / pxLen;
                }
                else
                {
                    m_DragAxisDirScreen = glm::vec2(1.0f, 0.0f);
                    m_DragWorldPerPixel = 0.01f;
                }
            }
        }
        return;
    }

    if (input.leftReleased || !input.leftDown)
    {
        m_IsDragging = false;
        m_ActiveAxis = -1;
        return;
    }

    const glm::vec2 delta = input.mousePos - m_DragStartMouse;
    if (m_Mode == TransformMode::Translate)
    {
        const float projPx = glm::dot(delta, m_DragAxisDirScreen);
        glm::vec3 nextPos = m_DragStartPos;
        nextPos[m_ActiveAxis] += projPx * m_DragWorldPerPixel;
        m_Settings.modelPosition = nextPos;
    }
    else if (m_Mode == TransformMode::Rotate)
    {
        const float degDelta = (delta.x - delta.y) * 0.45f;
        glm::vec3 nextRot = m_DragStartRot;
        nextRot[m_ActiveAxis] += degDelta;
        m_Settings.modelRotation = nextRot;
    }
    else if (m_Mode == TransformMode::Scale)
    {
        const float projPx = glm::dot(delta, m_DragAxisDirScreen);
        const float factor = std::exp(projPx * 0.008f);
        m_Settings.modelScale = std::clamp(m_DragStartScale * factor, 0.01f, 50.0f);
    }
}

void TransformTool::OnDrawOverlay(ImDrawList* drawList, const ViewportInput& input) const
{
    const glm::vec3 origin = m_Settings.modelPosition;
    ImVec2 sOrigin;
    if (!ProjectWorldPoint(origin, input, sOrigin))
        return;

    const glm::vec3 axes[3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
    const char* labels[3] = { "X", "Y", "Z" };
    const ImU32 baseColors[3] = {
        IM_COL32(239, 68, 68, 235),
        IM_COL32(34, 197, 94, 235),
        IM_COL32(59, 130, 246, 235)
    };
    const ImU32 hiColor = IM_COL32(250, 204, 21, 255);

    const glm::mat4 view = input.modelView * glm::inverse(input.model);
    const glm::vec4 viewOrigin = view * glm::vec4(origin, 1.0f);
    const float depth = std::max(0.1f, -viewOrigin.z);
    const float projScale = std::max(0.01f, std::fabs(input.proj[1][1]));
    const float worldLen = (2.0f * depth * kGizmoPixelLength) / (projScale * std::max(1.0f, input.viewportSize.y));

    if (m_Mode == TransformMode::Rotate)
    {
        const float ringWorldR = worldLen * (kRingPixelRadius / kGizmoPixelLength);
        constexpr int kSegs = 40;
        for (int axis = 0; axis < 3; ++axis)
        {
            const bool active = (axis == m_ActiveAxis) || (!m_IsDragging && axis == m_HoveredAxis);
            const ImU32 col = active ? hiColor : baseColors[axis];
            const float thick = active ? 3.2f : 2.0f;

            const glm::vec3 u = axes[(axis + 1) % 3];
            const glm::vec3 v = axes[(axis + 2) % 3];
            ImVec2 prev;
            bool hasPrev = false;
            for (int i = 0; i <= kSegs; ++i)
            {
                const float a = (static_cast<float>(i) / static_cast<float>(kSegs)) * kTwoPi;
                const glm::vec3 wp = origin + (u * std::cos(a) + v * std::sin(a)) * ringWorldR;
                ImVec2 sp;
                if (ProjectWorldPoint(wp, input, sp))
                {
                    if (hasPrev)
                        drawList->AddLine(prev, sp, col, thick);
                    prev = sp;
                    hasPrev = true;
                }
                else
                {
                    hasPrev = false;
                }
            }
        }
    }
    else
    {
        for (int axis = 0; axis < 3; ++axis)
        {
            ImVec2 sEnd;
            if (!ProjectWorldPoint(origin + axes[axis] * worldLen, input, sEnd))
                continue;

            const bool active = (axis == m_ActiveAxis) || (!m_IsDragging && axis == m_HoveredAxis);
            const ImU32 col = active ? hiColor : baseColors[axis];
            const float thick = active ? 3.8f : 2.4f;

            drawList->AddLine(sOrigin, sEnd, IM_COL32(0, 0, 0, 140), thick + 2.0f);
            drawList->AddLine(sOrigin, sEnd, col, thick);

            const float dx = sEnd.x - sOrigin.x;
            const float dy = sEnd.y - sOrigin.y;
            const float len = std::hypot(dx, dy);
            if (len > 4.0f)
            {
                const float nx = dx / len;
                const float ny = dy / len;
                if (m_Mode == TransformMode::Translate)
                {
                    const ImVec2 p1(sEnd.x - nx * 12.0f - ny * 5.0f, sEnd.y - ny * 12.0f + nx * 5.0f);
                    const ImVec2 p2(sEnd.x - nx * 12.0f + ny * 5.0f, sEnd.y - ny * 12.0f - nx * 5.0f);
                    drawList->AddTriangleFilled(sEnd, p1, p2, col);
                }
                else
                {
                    drawList->AddRectFilled(
                        ImVec2(sEnd.x - 5.0f, sEnd.y - 5.0f),
                        ImVec2(sEnd.x + 5.0f, sEnd.y + 5.0f),
                        col);
                }

                drawList->AddText(ImVec2(sEnd.x + nx * 10.0f - 4.0f, sEnd.y + ny * 10.0f - 7.0f), col, labels[axis]);
            }
        }
    }

    drawList->AddCircleFilled(sOrigin, 4.5f, IM_COL32(255, 255, 255, 240));
    drawList->AddCircle(sOrigin, 5.5f, IM_COL32(15, 23, 42, 240), 0, 1.5f);
}

void TransformTool::OnRenderInspector()
{
    auto modeBtn = [&](const char* label, TransformMode mode)
    {
        const bool active = (m_Mode == mode);
        if (active)
            ImGui::PushStyleColor(ImGuiCol_Button, gs::ui::ThemeColors::Accent);
        if (ImGui::Button(label))
            m_Mode = mode;
        if (active)
            ImGui::PopStyleColor();
    };

    modeBtn("Move", TransformMode::Translate);
    ImGui::SameLine();
    modeBtn("Rotate", TransformMode::Rotate);
    ImGui::SameLine();
    modeBtn("Scale##mode", TransformMode::Scale);

    ImGui::Spacing();
    ImGui::DragFloat3("Position", &m_Settings.modelPosition.x, 0.05f, -1000.0f, 1000.0f, "%.2f");
    ImGui::DragFloat3("Rotation", &m_Settings.modelRotation.x, 0.5f, -360.0f, 360.0f, "%.1f deg");
    ImGui::DragFloat("Scale##val", &m_Settings.modelScale, 0.01f, 0.01f, 50.0f, "%.2fx");

    ImGui::Spacing();
    const float halfW = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
    if (ImGui::Button("Flip X (180)", ImVec2(halfW, 0.0f)))
        m_Settings.modelRotation.x += 180.0f;
    ImGui::SameLine();
    if (ImGui::Button("Flip Z (180)", ImVec2(halfW, 0.0f)))
        m_Settings.modelRotation.z += 180.0f;

    if (m_OnCenterToOrigin)
    {
        if (ImGui::Button("Center Origin", ImVec2(halfW, 0.0f)))
            m_OnCenterToOrigin();
        ImGui::SameLine();
        if (ImGui::Button("Reset", ImVec2(halfW, 0.0f)))
        {
            m_Settings.modelPosition = glm::vec3(0.0f);
            m_Settings.modelRotation = glm::vec3(0.0f);
            m_Settings.modelScale = 1.0f;
        }
    }
    else if (ImGui::Button("Reset Transform", ImVec2(-1.0f, 0.0f)))
    {
        m_Settings.modelPosition = glm::vec3(0.0f);
        m_Settings.modelRotation = glm::vec3(0.0f);
        m_Settings.modelScale = 1.0f;
    }
}

} // namespace gs::editor
