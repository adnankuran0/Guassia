#include "UI/Panels/InspectorPanel.h"
#include "UI/UITheme.h"
#include "Editor/SplatEditor.h"
#include "Editor/ToolManager.h"
#include "Physics/FPSController.h"
#include "Physics/VoxelGrid.h"

namespace gs::ui {

namespace {

bool CompactSliderFloat(const char* label, float* value, float vMin, float vMax, const char* fmt, const char* tooltip = nullptr)
{
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.56f);
    const bool changed = ImGui::SliderFloat(label, value, vMin, vMax, fmt);
    if (tooltip && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
        ImGui::SetTooltip("%s", tooltip);
    return changed;
}

bool CompactSliderInt(const char* label, int* value, int vMin, int vMax, const char* tooltip = nullptr)
{
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.56f);
    const bool changed = ImGui::SliderInt(label, value, vMin, vMax);
    if (tooltip && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
        ImGui::SetTooltip("%s", tooltip);
    return changed;
}

} // namespace

InspectorPanel::InspectorPanel(RenderSettings& settings, const Camera& camera)
    : m_Settings(settings), m_Camera(camera)
{
}

void InspectorPanel::OnRender()
{
    if (ImGui::CollapsingHeader("Gaussian Splatting", ImGuiTreeNodeFlags_DefaultOpen))
    {
        CompactSliderFloat("Gaussian Scale", &m_Settings.gaussianScale, 0.1f, 5.0f, "%.2fx");
        if (m_Settings.maxShDegree > 0)
            CompactSliderInt("SH Degree", &m_Settings.shDegree, 0, m_Settings.maxShDegree);

        if (ImGui::Button("Reset Defaults", ImVec2(-1.0f, 0.0f)))
        {
            m_Settings.rotationSpeed = 0.0f;
            m_Settings.modelScale = 1.0f;
            m_Settings.gaussianScale = 1.0f;
            m_Settings.shDegree = m_Settings.maxShDegree;
        }
        ImGui::Spacing();
    }

    if (ImGui::CollapsingHeader("Model Transform"))
    {
        CompactSliderFloat("Rotation Speed", &m_Settings.rotationSpeed, 0.0f, 10.0f, "%.2f rad/s");
        CompactSliderFloat("Model Scale", &m_Settings.modelScale, 0.01f, 20.0f, "%.2fx");
        ImGui::Spacing();
    }

    if (m_Editor && m_ToolManager && ImGui::CollapsingHeader("Editor Tool", ImGuiTreeNodeFlags_DefaultOpen))
    {
        if (auto* tool = m_ToolManager->GetActiveTool())
        {
            ImGui::TextColored(ThemeColors::Accent, "Active: %.*s", static_cast<int>(tool->GetName().size()), tool->GetName().data());
            ImGui::Spacing();
            m_ToolManager->RenderActiveToolInspector();
            ImGui::Spacing();
        }

        bool xray = m_Editor->IsXRay();
        if (ImGui::Checkbox("X-Ray Selection", &xray))
            m_Editor->SetXRay(xray);
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
            ImGui::SetTooltip("Allow selection tools to affect occluded splats");
        ImGui::Spacing();

        const float halfW = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
        if (ImGui::Button("Select All", ImVec2(halfW, 0.0f)))
            m_Editor->QueueSelectAll();
        ImGui::SameLine();
        if (ImGui::Button("Invert", ImVec2(halfW, 0.0f)))
            m_Editor->QueueInvertSelection();

        if (ImGui::Button("Clear Selection", ImVec2(halfW, 0.0f)))
            m_Editor->QueueClearSelection();
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.55f, 0.18f, 0.18f, 0.9f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.75f, 0.24f, 0.24f, 1.0f));
        if (ImGui::Button("Delete Selected", ImVec2(halfW, 0.0f)))
            m_Editor->QueueDeleteSelected();
        ImGui::PopStyleColor(2);

        ImGui::BeginDisabled(!m_Editor->CanUndo());
        if (ImGui::Button("Undo", ImVec2(halfW, 0.0f)))
            m_Editor->QueueUndo();
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(!m_Editor->CanRedo());
        if (ImGui::Button("Redo", ImVec2(halfW, 0.0f)))
            m_Editor->QueueRedo();
        ImGui::EndDisabled();
        ImGui::Spacing();
    }

    if (m_FPSController && m_VoxelGrid && m_VoxelSettings && ImGui::CollapsingHeader("FPS & Voxel Physics", ImGuiTreeNodeFlags_DefaultOpen))
    {
        const bool fpsActive = m_FPSController->IsActive();
        if (fpsActive)
            ImGui::PushStyleColor(ImGuiCol_Button, ThemeColors::Accent);
        if (ImGui::Button(fpsActive ? "Exit FPS Mode [ESC]" : "Enter FPS Mode [Tab]", ImVec2(-1.0f, 0.0f)))
        {
            if (m_OnToggleFPS)
                m_OnToggleFPS();
        }
        if (fpsActive)
            ImGui::PopStyleColor();

        const float halfW = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
        if (ImGui::Button("Respawn", ImVec2(halfW, 0.0f)))
            m_FPSController->Respawn();
        ImGui::SameLine();
        if (ImGui::Button("Set Spawn", ImVec2(halfW, 0.0f)))
            m_FPSController->SetSpawnHere();

        const bool grounded = m_FPSController->IsGrounded();
        ImGui::TextColored(grounded ? ImVec4(0.35f, 0.85f, 0.45f, 1.0f) : ImVec4(0.98f, 0.75f, 0.14f, 1.0f),
            grounded ? "Grounded" : "Airborne");
        ImGui::SameLine();
        ImGui::TextColored(ThemeColors::TextMuted, " |  %zu voxels (%.1f ms)",
            m_VoxelGrid->GetOccupiedCount(),
            m_VoxelGrid->GetLastBuildMs());
        ImGui::Spacing();

        auto& phys = m_FPSController->GetSettings();

        if (ImGui::TreeNodeEx("Voxel Collision", ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth))
        {
            CompactSliderFloat("Voxel Size", &m_VoxelSettings->voxelSize, 0.02f, 1.0f, "%.2f", "Collision cell size in scene units");
            CompactSliderFloat("Min Opacity", &m_VoxelSettings->minOpacity, 0.0f, 1.0f, "%.2f", "Ignore splats below this opacity");
            CompactSliderFloat("Min Scale", &m_VoxelSettings->minScale, 0.0f, 0.2f, "%.4f", "Ignore tiny floating splats");
            CompactSliderFloat("Max Scale", &m_VoxelSettings->maxScale, 0.1f, 10.0f, "%.2f", "Ignore oversized background splats");
            CompactSliderInt("Min Density", &m_VoxelSettings->minGaussiansPerVoxel, 1, 10, "Minimum splats required per solid voxel");

            if (ImGui::Button("Rebuild Voxels", ImVec2(-1.0f, 0.0f)))
            {
                if (m_OnRebuildVoxels)
                    m_OnRebuildVoxels();
            }

            ImGui::Checkbox("Voxel Wireframe", &phys.showVoxelDebug);
            if (phys.showVoxelDebug)
            {
                CompactSliderFloat("Debug Radius", &phys.debugDrawRadius, 1.0f, 25.0f, "%.1f m");
                CompactSliderInt("Max Voxels", &phys.debugMaxVoxels, 50, 2500);
            }
            ImGui::TreePop();
        }

        if (ImGui::TreeNodeEx("Character & Physics", ImGuiTreeNodeFlags_SpanAvailWidth))
        {
            CompactSliderFloat("Walk Speed", &phys.walkSpeed, 0.5f, 15.0f, "%.1f m/s");
            CompactSliderFloat("Sprint Speed", &phys.sprintSpeed, 1.0f, 25.0f, "%.1f m/s");
            CompactSliderFloat("Jump Speed", &phys.jumpSpeed, 1.0f, 20.0f, "%.1f m/s");
            CompactSliderFloat("Gravity", &phys.gravity, 0.0f, 40.0f, "%.1f m/s^2");
            CompactSliderFloat("Player Height", &phys.playerHeight, 0.5f, 3.0f, "%.2f m");
            CompactSliderFloat("Eye Height", &phys.eyeHeight, 0.3f, 2.8f, "%.2f m");
            CompactSliderFloat("Player Radius", &phys.playerRadius, 0.05f, 1.0f, "%.2f m");
            CompactSliderFloat("Step Height", &phys.stepHeight, 0.0f, 1.0f, "%.2f m");
            CompactSliderFloat("Mouse Sens", &phys.mouseSensitivity, 0.02f, 0.5f, "%.2f");
            ImGui::Checkbox("Safety Floor", &phys.enableSafetyFloor);
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
                ImGui::SetTooltip("Prevent falling below the lowest voxel bound");

            if (ImGui::Button("Reset Physics Defaults", ImVec2(-1.0f, 0.0f)))
                phys = gs::physics::FPSPhysicsSettings{};
            ImGui::TreePop();
        }
        ImGui::Spacing();
    }

    if (ImGui::CollapsingHeader("Camera"))
    {
        const glm::vec3 pos = m_Camera.GetPosition();
        ImGui::Text("X: %.2f  Y: %.2f  Z: %.2f", pos.x, pos.y, pos.z);
        ImGui::TextColored(ThemeColors::TextMuted, "RMB + WASD/QE | Shift Sprint | Scroll Speed");
    }
}

}
