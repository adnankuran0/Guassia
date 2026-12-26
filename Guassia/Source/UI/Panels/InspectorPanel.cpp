#include "UI/Panels/InspectorPanel.h"
#include "UI/UITheme.h"
#include "PLYLoader.h"
#include "Editor/SplatEditor.h"
#include "Editor/ToolManager.h"
#include "Physics/FPSController.h"
#include "Physics/VoxelGrid.h"
#include <string>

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
        ImGui::DragFloat3("Position", &m_Settings.modelPosition.x, 0.05f, -1000.0f, 1000.0f, "%.2f");
        ImGui::DragFloat3("Rotation", &m_Settings.modelRotation.x, 0.5f, -360.0f, 360.0f, "%.1f deg");
        CompactSliderFloat("Model Scale", &m_Settings.modelScale, 0.01f, 20.0f, "%.2fx");
        CompactSliderFloat("Rotation Speed", &m_Settings.rotationSpeed, 0.0f, 10.0f, "%.2f rad/s");

        const float halfW = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
        if (ImGui::Button("Flip X 180", ImVec2(halfW, 0.0f)))
            m_Settings.modelRotation.x += 180.0f;
        ImGui::SameLine();
        if (ImGui::Button("Reset##xform", ImVec2(halfW, 0.0f)))
        {
            m_Settings.modelPosition = glm::vec3(0.0f);
            m_Settings.modelRotation = glm::vec3(0.0f);
            m_Settings.modelScale = 1.0f;
            m_Settings.rotationSpeed = 0.0f;
        }
        ImGui::Spacing();
    }

    if (m_Crop && ImGui::CollapsingHeader("Crop Volume"))
    {
        int shapeIdx = static_cast<int>(m_Crop->shape);
        auto shapeBtn = [&](const char* label, int idx)
        {
            const bool active = (shapeIdx == idx);
            if (active)
                ImGui::PushStyleColor(ImGuiCol_Button, ThemeColors::Accent);
            if (ImGui::Button(label))
                m_Crop->shape = static_cast<gs::CropShape>(idx);
            if (active)
                ImGui::PopStyleColor();
        };
        shapeBtn("Off", 0);
        ImGui::SameLine();
        shapeBtn("Box", 1);
        ImGui::SameLine();
        shapeBtn("Sphere", 2);

        if (m_Crop->shape != gs::CropShape::None)
        {
            ImGui::Checkbox("Invert Crop", &m_Crop->invert);
            ImGui::SameLine();
            ImGui::Checkbox("Wireframe", &m_Crop->showWireframe);

            if (m_Crop->shape == gs::CropShape::Box)
            {
                ImGui::DragFloat3("Min", &m_Crop->boxMin.x, 0.05f, -1000.0f, 1000.0f, "%.2f");
                ImGui::DragFloat3("Max", &m_Crop->boxMax.x, 0.05f, -1000.0f, 1000.0f, "%.2f");
            }
            else if (m_Crop->shape == gs::CropShape::Sphere)
            {
                ImGui::DragFloat3("Center", &m_Crop->sphereCenter.x, 0.05f, -1000.0f, 1000.0f, "%.2f");
                ImGui::DragFloat("Radius", &m_Crop->sphereRadius, 0.05f, 0.05f, 1000.0f, "%.2f");
            }

            if (m_OnFitCropBounds && ImGui::Button("Fit to Scene", ImVec2(-1.0f, 0.0f)))
                m_OnFitCropBounds();

            if (m_OnApplyCropDelete)
            {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.55f, 0.18f, 0.18f, 0.9f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.75f, 0.24f, 0.24f, 1.0f));
                if (ImGui::Button("Apply Crop (Delete Clipped)", ImVec2(-1.0f, 0.0f)))
                    m_OnApplyCropDelete();
                ImGui::PopStyleColor(2);
            }
        }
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

        if (m_Bookmarks)
        {
            ImGui::Spacing();
            ImGui::Separator();
            if (ImGui::Button("Add Bookmark", ImVec2(-1.0f, 0.0f)))
            {
                CameraBookmark bm;
                bm.name = "View " + std::to_string(m_Bookmarks->size() + 1);
                bm.position = m_Camera.GetPosition();
                bm.yaw = m_Camera.GetYaw();
                bm.pitch = m_Camera.GetPitch();
                m_Bookmarks->push_back(std::move(bm));
                if (m_OnBookmarksChanged)
                    m_OnBookmarksChanged();
            }

            size_t removeIdx = m_Bookmarks->size();
            for (size_t i = 0; i < m_Bookmarks->size(); ++i)
            {
                auto& bm = (*m_Bookmarks)[i];
                ImGui::PushID(static_cast<int>(i));
                const float btnW = ImGui::GetContentRegionAvail().x - 66.0f;
                if (ImGui::Button(bm.name.c_str(), ImVec2(btnW > 40.0f ? btnW : 40.0f, 0.0f)))
                {
                    if (m_OnSelectBookmark)
                        m_OnSelectBookmark(bm);
                }
                ImGui::SameLine();
                if (ImGui::SmallButton("Upd"))
                {
                    bm.position = m_Camera.GetPosition();
                    bm.yaw = m_Camera.GetYaw();
                    bm.pitch = m_Camera.GetPitch();
                    if (m_OnBookmarksChanged)
                        m_OnBookmarksChanged();
                }
                ImGui::SameLine();
                if (ImGui::SmallButton("X"))
                    removeIdx = i;
                ImGui::PopID();
            }
            if (removeIdx < m_Bookmarks->size())
            {
                m_Bookmarks->erase(m_Bookmarks->begin() + static_cast<ptrdiff_t>(removeIdx));
                if (m_OnBookmarksChanged)
                    m_OnBookmarksChanged();
            }
        }
    }
}

}
