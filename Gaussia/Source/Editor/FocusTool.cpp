#include "Editor/FocusTool.h"
#include "Editor/SplatEditor.h"
#include "CameraController.h"
#include "UI/UITheme.h"
#include <algorithm>
#include <cmath>

namespace gs::editor {

FocusTool::FocusTool(gs::CameraController& cameraController)
    : m_CameraController(cameraController)
{
}

bool FocusTool::ProjectToScreen(const glm::vec3& localPos, const ViewportInput& input, ImVec2& outScreen) const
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

void FocusTool::OnInput(const ViewportInput& input, SplatEditor& editor)
{
    glm::vec3 pickedLocalPos(0.0f);
    if (editor.ConsumeDepthPickResult(pickedLocalPos))
    {
        const glm::vec3 worldPos = glm::vec3(input.model * glm::vec4(pickedLocalPos, 1.0f));
        m_CameraController.FocusOn(worldPos, m_AutoDistance ? 0.0f : m_CustomDistance);
    }

    if (input.isHovered && std::fabs(input.scrollDelta) > 1e-4f && m_CameraController.HasOrbitTarget())
        m_CameraController.ZoomTowardTarget(input.scrollDelta);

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

void FocusTool::OnDrawOverlay(ImDrawList* drawList, const ViewportInput& input) const
{
    const ImU32 cyan = IM_COL32(34, 211, 238, 240);
    const ImU32 shadow = IM_COL32(0, 0, 0, 150);

    if (m_CameraController.HasOrbitTarget())
    {
        const glm::vec3 worldTarget = m_CameraController.GetOrbitTarget();
        const glm::vec3 localTarget = glm::vec3(glm::inverse(input.model) * glm::vec4(worldTarget, 1.0f));
        ImVec2 screenPos;
        if (ProjectToScreen(localTarget, input, screenPos))
        {
            drawList->AddCircle(screenPos, 10.0f, shadow, 0, 3.0f);
            drawList->AddCircle(screenPos, 10.0f, cyan, 0, 1.8f);
            drawList->AddCircleFilled(screenPos, 2.5f, cyan);
            drawList->AddLine(ImVec2(screenPos.x - 15.0f, screenPos.y), ImVec2(screenPos.x - 6.0f, screenPos.y), cyan, 1.6f);
            drawList->AddLine(ImVec2(screenPos.x + 6.0f, screenPos.y), ImVec2(screenPos.x + 15.0f, screenPos.y), cyan, 1.6f);
            drawList->AddLine(ImVec2(screenPos.x, screenPos.y - 15.0f), ImVec2(screenPos.x, screenPos.y - 6.0f), cyan, 1.6f);
            drawList->AddLine(ImVec2(screenPos.x, screenPos.y + 6.0f), ImVec2(screenPos.x, screenPos.y + 15.0f), cyan, 1.6f);
        }
    }

    if (input.isHovered)
    {
        const ImVec2 cursor(input.imageMin.x + input.mousePos.x, input.imageMin.y + input.mousePos.y);
        drawList->AddLine(ImVec2(cursor.x - 8.0f, cursor.y), ImVec2(cursor.x - 3.0f, cursor.y), cyan, 1.2f);
        drawList->AddLine(ImVec2(cursor.x + 3.0f, cursor.y), ImVec2(cursor.x + 8.0f, cursor.y), cyan, 1.2f);
        drawList->AddLine(ImVec2(cursor.x, cursor.y - 8.0f), ImVec2(cursor.x, cursor.y - 3.0f), cyan, 1.2f);
        drawList->AddLine(ImVec2(cursor.x, cursor.y + 3.0f), ImVec2(cursor.x, cursor.y + 8.0f), cyan, 1.2f);
    }
}

void FocusTool::OnRenderInspector()
{
    ImGui::TextDisabled("Click any surface to focus.");
    ImGui::TextDisabled("Drag MMB or Alt+LMB to orbit.");
    ImGui::Spacing();

    ImGui::Checkbox("Auto Distance", &m_AutoDistance);
    if (!m_AutoDistance)
        ImGui::SliderFloat("Distance", &m_CustomDistance, 0.25f, 25.0f, "%.2f u");

    ImGui::Spacing();
    if (m_CameraController.HasOrbitTarget())
    {
        const glm::vec3 t = m_CameraController.GetOrbitTarget();
        ImGui::TextColored(gs::ui::ThemeColors::Accent, "Target: (%.2f, %.2f, %.2f)", t.x, t.y, t.z);
        if (ImGui::Button("Clear Target", ImVec2(-1.0f, 0.0f)))
            m_CameraController.ClearOrbitTarget();
    }
    else
    {
        ImGui::TextDisabled("No active orbit target.");
    }
}

} // namespace gs::editor
