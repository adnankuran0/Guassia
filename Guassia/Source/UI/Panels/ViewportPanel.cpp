#include "UI/Panels/ViewportPanel.h"
#include "UI/UITheme.h"
#include "PLYLoader.h"
#include "Editor/SplatEditor.h"
#include "Editor/ToolManager.h"
#include "Physics/FPSController.h"
#include "Physics/VoxelGrid.h"
#include <algorithm>
#include <cmath>
#include <vector>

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
        // Top-left floating toolbar: Editing tools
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

        bool toolBarHovered = false;
        if (ImGui::Begin("##ViewportToolbar", nullptr, toolbarFlags))
        {
            toolBarHovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
            const size_t activeIdx = m_ToolManager->GetActiveIndex();
            const bool isSelectionMode = (activeIdx <= 2);
            if (isSelectionMode)
                m_LastSelectionTool = activeIdx;

            auto modeButton = [&](const char* label, bool active, const char* tooltip, auto onClick)
            {
                if (active)
                    ImGui::PushStyleColor(ImGuiCol_Button, ThemeColors::Accent);
                if (ImGui::Button(label))
                    onClick();
                if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
                    ImGui::SetTooltip("%s", tooltip);
                if (active)
                    ImGui::PopStyleColor();
            };

            // 3 main modes: Selection, Focus, Measure
            modeButton("Selection", isSelectionMode, "Selection tools [B/R/L]", [&]() {
                if (!isSelectionMode)
                    m_ToolManager->SetActiveTool(m_LastSelectionTool);
            });
            ImGui::SameLine();
            modeButton("Focus", activeIdx == 4, "Focus camera [F]", [&]() {
                m_ToolManager->SetActiveTool(4);
            });
            ImGui::SameLine();
            modeButton("Measure", activeIdx == 3, "Measure tool [M]", [&]() {
                m_ToolManager->SetActiveTool(3);
            });
            ImGui::SameLine();
            modeButton("Transform", activeIdx == 5, "Transform gizmo [T]", [&]() {
                m_ToolManager->SetActiveTool(5);
            });

            // Sub-tools & actions only visible in Selection mode
            if (isSelectionMode)
            {
                ImGui::SameLine();
                ImGui::TextDisabled("|");

                for (size_t i = 0; i < 3 && i < m_ToolManager->GetToolCount(); ++i)
                {
                    auto* tool = m_ToolManager->GetTool(i);
                    if (!tool)
                        continue;
                    ImGui::SameLine();
                    const bool isActive = (i == activeIdx);
                    if (isActive)
                        ImGui::PushStyleColor(ImGuiCol_Button, ThemeColors::Accent);
                    std::string name(tool->GetName());
                    if (ImGui::Button(name.c_str()))
                        m_ToolManager->SetActiveTool(i);
                    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
                    {
                        std::string shortcut(tool->GetShortcutHint());
                        ImGui::SetTooltip("%s [%s]", name.c_str(), shortcut.c_str());
                    }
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
                if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
                    ImGui::SetTooltip("Select through surfaces");
                if (xray)
                    ImGui::PopStyleColor();

                ImGui::SameLine();
                ImGui::TextDisabled("|");
                ImGui::SameLine();

                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.55f, 0.18f, 0.18f, 0.85f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.75f, 0.24f, 0.24f, 0.95f));
                if (ImGui::Button("Delete"))
                    m_Editor->QueueDeleteSelected();
                if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
                    ImGui::SetTooltip("Delete selected splats [Del]");
                ImGui::PopStyleColor(2);

                ImGui::SameLine();
                ImGui::TextDisabled("|");
                ImGui::SameLine();

                const bool canUndo = m_Editor->CanUndo();
                ImGui::BeginDisabled(!canUndo);
                if (ImGui::Button("Undo"))
                    m_Editor->QueueUndo();
                ImGui::EndDisabled();
                if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort | ImGuiHoveredFlags_AllowWhenDisabled))
                    ImGui::SetTooltip("Undo [Ctrl+Z]");

                ImGui::SameLine();

                const bool canRedo = m_Editor->CanRedo();
                ImGui::BeginDisabled(!canRedo);
                if (ImGui::Button("Redo"))
                    m_Editor->QueueRedo();
                ImGui::EndDisabled();
                if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort | ImGuiHoveredFlags_AllowWhenDisabled))
                    ImGui::SetTooltip("Redo [Ctrl+Y]");
            }
        }
        ImGui::End();

        // Top-right floating toolbar: Navigation & Physics mode
        bool modeToolbarHovered = false;
        if (m_FPSController)
        {
            ImVec2 modeToolbarPos(imageMin.x + imageSize.x - 12.0f, imageMin.y + 12.0f);
            ImGui::SetNextWindowPos(modeToolbarPos, ImGuiCond_Always, ImVec2(1.0f, 0.0f));
            if (ImGui::Begin("##ViewportModeToolbar", nullptr, toolbarFlags))
            {
                modeToolbarHovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);

                const bool fpsActive = m_FPSController->IsActive();
                if (fpsActive)
                    ImGui::PushStyleColor(ImGuiCol_Button, ThemeColors::Accent);
                if (ImGui::Button("FPS"))
                {
                    if (m_OnToggleFPS)
                        m_OnToggleFPS();
                    else
                        m_FPSController->Toggle(m_Model);
                }
                if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
                    ImGui::SetTooltip("Toggle FPS Controller [Tab] / Exit [ESC]");
                if (fpsActive)
                    ImGui::PopStyleColor();

                ImGui::SameLine();
                bool& showDebug = m_FPSController->GetSettings().showVoxelDebug;
                const bool wasShowDebug = showDebug;
                if (wasShowDebug)
                    ImGui::PushStyleColor(ImGuiCol_Button, ThemeColors::Accent);
                if (ImGui::Button("Voxels"))
                    showDebug = !showDebug;
                if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
                    ImGui::SetTooltip("Toggle Voxel Collider Wireframe");
                if (wasShowDebug)
                    ImGui::PopStyleColor();

                if (m_OnScreenshot)
                {
                    ImGui::SameLine();
                    if (ImGui::Button("Shot"))
                        m_OnScreenshot();
                    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
                        ImGui::SetTooltip("Save Screenshot (PNG) [F12]");
                }

                if (fpsActive)
                {
                    ImGui::SameLine();
                    ImGui::TextDisabled("|");
                    ImGui::SameLine();
                    if (ImGui::Button("Respawn"))
                        m_FPSController->Respawn();
                    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
                        ImGui::SetTooltip("Return to spawn point");
                }
            }
            ImGui::End();
        }

        const bool toolbarHovered = toolBarHovered || modeToolbarHovered;

        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar(3);

        const bool fpsActive = m_FPSController && m_FPSController->IsActive();

        ImGuiIO& io = ImGui::GetIO();
        gs::editor::ViewportInput input;
        input.mousePos = glm::vec2(io.MousePos.x - imageMin.x, io.MousePos.y - imageMin.y);
        input.imageMin = glm::vec2(imageMin.x, imageMin.y);
        input.viewportSize = glm::vec2(imageSize.x, imageSize.y);
        input.model = m_Model;
        input.modelView = m_ModelView;
        input.proj = m_Proj;
        input.isHovered = !fpsActive && imageHovered && !toolbarHovered && !io.MouseDown[1] && !io.MouseDown[2] && !io.KeyAlt;
        input.leftDown = !fpsActive && io.MouseDown[0] && !io.MouseDown[1] && !io.MouseDown[2] && !io.KeyAlt;
        input.leftClicked = !fpsActive && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !io.MouseDown[1] && !io.MouseDown[2] && !io.KeyAlt;
        input.leftReleased = !fpsActive && ImGui::IsMouseReleased(ImGuiMouseButton_Left);
        input.shiftDown = io.KeyShift;
        input.ctrlDown = io.KeyCtrl;
        input.scrollDelta = io.MouseWheel;

        if (!fpsActive)
        {
            m_ToolManager->HandleGlobalShortcuts(m_IsHovered || m_IsFocused, *m_Editor);
            m_ToolManager->HandleViewportInput(input, *m_Editor);
        }

        ImDrawList* drawList = ImGui::GetWindowDrawList();
        drawList->PushClipRect(imageMin, ImVec2(imageMin.x + imageSize.x, imageMin.y + imageSize.y), true);

        // 3D Crop Volume Wireframe Overlay
        if (m_Crop && m_Crop->shape != gs::CropShape::None && m_Crop->showWireframe)
        {
            const glm::mat4 mvp = m_Proj * m_ModelView;
            auto projLocal = [&](const glm::vec3& p, ImVec2& out) -> bool
            {
                const glm::vec4 clip = mvp * glm::vec4(p, 1.0f);
                if (clip.w <= 0.0001f)
                    return false;
                const glm::vec3 ndc = glm::vec3(clip) / clip.w;
                if (ndc.z < 0.0f || ndc.z > 1.0f)
                    return false;
                out = ImVec2(
                    imageMin.x + (ndc.x * 0.5f + 0.5f) * imageSize.x,
                    imageMin.y + (0.5f - ndc.y * 0.5f) * imageSize.y);
                return true;
            };

            const ImU32 cropCol = m_Crop->invert ? IM_COL32(251, 146, 60, 220) : IM_COL32(56, 189, 248, 220);
            if (m_Crop->shape == gs::CropShape::Box)
            {
                const glm::vec3& mn = m_Crop->boxMin;
                const glm::vec3& mx = m_Crop->boxMax;
                const glm::vec3 c[8] = {
                    { mn.x, mn.y, mn.z }, { mx.x, mn.y, mn.z },
                    { mn.x, mx.y, mn.z }, { mx.x, mx.y, mn.z },
                    { mn.x, mn.y, mx.z }, { mx.x, mn.y, mx.z },
                    { mn.x, mx.y, mx.z }, { mx.x, mx.y, mx.z }
                };
                constexpr int kEdges[12][2] = {
                    {0,1},{1,3},{3,2},{2,0},
                    {4,5},{5,7},{7,6},{6,4},
                    {0,4},{1,5},{2,6},{3,7}
                };
                ImVec2 s[8];
                bool ok[8];
                for (int i = 0; i < 8; ++i)
                    ok[i] = projLocal(c[i], s[i]);
                for (const auto& e : kEdges)
                {
                    if (ok[e[0]] && ok[e[1]])
                        drawList->AddLine(s[e[0]], s[e[1]], cropCol, 1.8f);
                }
            }
            else if (m_Crop->shape == gs::CropShape::Sphere)
            {
                constexpr int kSegs = 48;
                constexpr float kTwoPi = 6.28318530717958647692f;
                const glm::vec3 axes[3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
                for (int plane = 0; plane < 3; ++plane)
                {
                    const glm::vec3 u = axes[(plane + 1) % 3];
                    const glm::vec3 v = axes[(plane + 2) % 3];
                    ImVec2 prev;
                    bool hasPrev = false;
                    for (int i = 0; i <= kSegs; ++i)
                    {
                        const float a = (static_cast<float>(i) / static_cast<float>(kSegs)) * kTwoPi;
                        const glm::vec3 p = m_Crop->sphereCenter + (u * std::cos(a) + v * std::sin(a)) * m_Crop->sphereRadius;
                        ImVec2 sp;
                        if (projLocal(p, sp))
                        {
                            if (hasPrev)
                                drawList->AddLine(prev, sp, cropCol, 1.6f);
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
        }

        // Voxel Surface Wireframe Debug Overlay (visible in both Editor and FPS modes)
        if (m_FPSController && m_VoxelGrid && m_FPSController->GetSettings().showVoxelDebug && !m_VoxelGrid->IsEmpty())
        {
            const auto& physSettings = m_FPSController->GetSettings();
            const glm::mat4 invModelView = glm::inverse(m_ModelView);
            const glm::vec3 camLocalPos(invModelView[3]);
            const glm::vec3 camLocalForward = glm::normalize(-glm::vec3(invModelView[2]));
            const float approxScale = std::max(0.001f, glm::length(glm::vec3(m_Model[0])));
            const float localRadius = physSettings.debugDrawRadius / approxScale;
            const size_t maxVoxels = static_cast<size_t>(std::max(1, physSettings.debugMaxVoxels));

            std::vector<gs::physics::SurfaceVoxel> nearby;
            m_VoxelGrid->CollectNearbySurfaceVoxels(camLocalPos, camLocalForward, localRadius, maxVoxels, nearby);

            const glm::mat4 mvp = m_Proj * m_ModelView;
            // Face vertex indices matching exposedFaceMask bits 0..5: -X, +X, -Y, +Y, -Z, +Z
            constexpr int kFaces[6][4] = {
                { 0, 2, 6, 4 }, // -X
                { 1, 5, 7, 3 }, // +X
                { 0, 4, 5, 1 }, // -Y
                { 2, 3, 7, 6 }, // +Y
                { 0, 1, 3, 2 }, // -Z
                { 4, 6, 7, 5 }  // +Z
            };
            const ImU32 fillColor = IM_COL32(56, 189, 248, 22);
            const ImU32 wireColor = IM_COL32(56, 189, 248, 140);

            for (const auto& sv : nearby)
            {
                // Keep ImDrawList well below the 16-bit index limit (65536 vertices)
                if (drawList->VtxBuffer.Size >= 56000)
                    break;

                glm::vec3 bMin, bMax;
                m_VoxelGrid->VoxelToBounds(sv.coord, bMin, bMax);

                ImVec2 pts[8];
                bool ok[8];
                for (int c = 0; c < 8; ++c)
                {
                    const glm::vec3 corner(
                        (c & 1) ? bMax.x : bMin.x,
                        (c & 2) ? bMax.y : bMin.y,
                        (c & 4) ? bMax.z : bMin.z);
                    const glm::vec4 clip = mvp * glm::vec4(corner, 1.0f);
                    if (clip.w <= 0.0001f)
                    {
                        ok[c] = false;
                        continue;
                    }
                    const glm::vec3 ndc = glm::vec3(clip) / clip.w;
                    if (ndc.z < 0.0f || ndc.z > 1.0f)
                    {
                        ok[c] = false;
                        continue;
                    }
                    const float px = (ndc.x * 0.5f + 0.5f) * imageSize.x;
                    const float py = (0.5f - ndc.y * 0.5f) * imageSize.y;
                    pts[c] = ImVec2(imageMin.x + px, imageMin.y + py);
                    ok[c] = true;
                }

                for (int f = 0; f < 6; ++f)
                {
                    if ((sv.exposedFaceMask & (1u << f)) == 0)
                        continue;

                    const int* fi = kFaces[f];
                    if (ok[fi[0]] && ok[fi[1]] && ok[fi[2]] && ok[fi[3]])
                    {
                        drawList->AddQuadFilled(pts[fi[0]], pts[fi[1]], pts[fi[2]], pts[fi[3]], fillColor);
                        drawList->AddQuad(pts[fi[0]], pts[fi[1]], pts[fi[2]], pts[fi[3]], wireColor, 1.0f);
                    }
                    else
                    {
                        for (int e = 0; e < 4; ++e)
                        {
                            const int a = fi[e];
                            const int b = fi[(e + 1) & 3];
                            if (ok[a] && ok[b])
                                drawList->AddLine(pts[a], pts[b], wireColor, 1.0f);
                        }
                    }
                }
            }
        }

        if (fpsActive)
        {
            const ImVec2 center(imageMin.x + imageSize.x * 0.5f, imageMin.y + imageSize.y * 0.5f);
            const ImU32 crossShadow = IM_COL32(0, 0, 0, 170);
            const ImU32 crossColor = IM_COL32(255, 255, 255, 220);
            drawList->AddLine(ImVec2(center.x - 8.0f, center.y), ImVec2(center.x - 2.0f, center.y), crossShadow, 3.0f);
            drawList->AddLine(ImVec2(center.x + 2.0f, center.y), ImVec2(center.x + 8.0f, center.y), crossShadow, 3.0f);
            drawList->AddLine(ImVec2(center.x, center.y - 8.0f), ImVec2(center.x, center.y - 2.0f), crossShadow, 3.0f);
            drawList->AddLine(ImVec2(center.x, center.y + 2.0f), ImVec2(center.x, center.y + 8.0f), crossShadow, 3.0f);
            drawList->AddLine(ImVec2(center.x - 7.0f, center.y), ImVec2(center.x - 2.5f, center.y), crossColor, 1.5f);
            drawList->AddLine(ImVec2(center.x + 2.5f, center.y), ImVec2(center.x + 7.0f, center.y), crossColor, 1.5f);
            drawList->AddLine(ImVec2(center.x, center.y - 7.0f), ImVec2(center.x, center.y - 2.5f), crossColor, 1.5f);
            drawList->AddLine(ImVec2(center.x, center.y + 2.5f), ImVec2(center.x, center.y + 7.0f), crossColor, 1.5f);
        }
        else
        {
            m_ToolManager->DrawActiveOverlay(drawList, input);
        }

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
