#pragma once
#include <functional>
#include <string>
#include <vector>
#include "UI/IPanel.h"
#include "Camera.h"
#include "glm/glm.hpp"

namespace gs {
struct CropSettings;
}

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
    glm::vec3 modelPosition = glm::vec3(0.0f);
    glm::vec3 modelRotation = glm::vec3(0.0f); // Euler XYZ degrees
    float rotationSpeed = 0.0f;
    float modelScale = 1.0f;
    float gaussianScale = 1.0f;
    int shDegree = 3;
    int maxShDegree = 3;
};

struct CameraBookmark
{
    std::string name;
    glm::vec3 position = glm::vec3(0.0f, 0.0f, 3.0f);
    float yaw = -90.0f;
    float pitch = 0.0f;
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

    void SetCropContext(
        gs::CropSettings* crop,
        std::function<void()> onFitBounds,
        std::function<void()> onApplyCropDelete)
    {
        m_Crop = crop;
        m_OnFitCropBounds = std::move(onFitBounds);
        m_OnApplyCropDelete = std::move(onApplyCropDelete);
    }

    void SetBookmarkContext(
        std::vector<CameraBookmark>* bookmarks,
        std::function<void(const CameraBookmark&)> onSelectBookmark,
        std::function<void()> onBookmarksChanged)
    {
        m_Bookmarks = bookmarks;
        m_OnSelectBookmark = std::move(onSelectBookmark);
        m_OnBookmarksChanged = std::move(onBookmarksChanged);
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
    gs::CropSettings* m_Crop = nullptr;
    std::function<void()> m_OnFitCropBounds;
    std::function<void()> m_OnApplyCropDelete;
    std::vector<CameraBookmark>* m_Bookmarks = nullptr;
    std::function<void(const CameraBookmark&)> m_OnSelectBookmark;
    std::function<void()> m_OnBookmarksChanged;
};

}
