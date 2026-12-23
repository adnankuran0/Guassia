#pragma once
#include <functional>
#include "UI/IPanel.h"
#include "Camera.h"

namespace gs::editor {
class SplatEditor;
class ToolManager;
}

namespace gs::physics {
class FPSController;
class VoxelGrid;
struct VoxelBuildSettings;
}

namespace gs::ui {

struct RenderSettings
{
    float rotationSpeed = 0.0f;
    float modelScale = 1.0f;
    float gaussianScale = 1.0f;
    int shDegree = 3;
    int maxShDegree = 3;
};

class InspectorPanel : public IPanel
{
public:
    InspectorPanel(RenderSettings& settings, const Camera& camera);

    std::string_view GetId() const override { return "Inspector"; }
    std::string_view GetTitle() const override { return "Inspector"; }
    DockSlot GetDefaultDockSlot() const override { return DockSlot::Right; }

    void SetEditorContext(gs::editor::SplatEditor* editor, gs::editor::ToolManager* toolManager)
    {
        m_Editor = editor;
        m_ToolManager = toolManager;
    }

    void SetPhysicsContext(
        gs::physics::FPSController* fpsController,
        gs::physics::VoxelGrid* voxelGrid,
        gs::physics::VoxelBuildSettings* voxelSettings,
        std::function<void()> onToggleFPS,
        std::function<void()> onRebuildVoxels)
    {
        m_FPSController = fpsController;
        m_VoxelGrid = voxelGrid;
        m_VoxelSettings = voxelSettings;
        m_OnToggleFPS = std::move(onToggleFPS);
        m_OnRebuildVoxels = std::move(onRebuildVoxels);
    }

    void OnRender() override;

private:
    RenderSettings& m_Settings;
    const Camera& m_Camera;
    gs::editor::SplatEditor* m_Editor = nullptr;
    gs::editor::ToolManager* m_ToolManager = nullptr;
    gs::physics::FPSController* m_FPSController = nullptr;
    gs::physics::VoxelGrid* m_VoxelGrid = nullptr;
    gs::physics::VoxelBuildSettings* m_VoxelSettings = nullptr;
    std::function<void()> m_OnToggleFPS;
    std::function<void()> m_OnRebuildVoxels;
};

}
