#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include "UI/IPanel.h"
#include "nvrhi/nvrhi.h"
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
}

namespace gs::ui {

class ViewportPanel : public IPanel
{
public:
    std::string_view GetId() const override { return "Viewport"; }
    std::string_view GetTitle() const override { return "Viewport"; }
    DockSlot GetDefaultDockSlot() const override { return DockSlot::Center; }
    ImGuiWindowFlags GetWindowFlags() const override
    {
        return ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
    }

    void SetTexture(nvrhi::ITexture* texture) { m_Texture = texture; }
    void SetEditorContext(gs::editor::SplatEditor* editor, gs::editor::ToolManager* toolManager)
    {
        m_Editor = editor;
        m_ToolManager = toolManager;
    }
    void SetPhysicsContext(
        gs::physics::FPSController* fpsController,
        const gs::physics::VoxelGrid* voxelGrid,
        std::function<void()> onToggleFPS = {})
    {
        m_FPSController = fpsController;
        m_VoxelGrid = voxelGrid;
        m_OnToggleFPS = std::move(onToggleFPS);
    }
    void SetCropContext(const gs::CropSettings* crop) { m_Crop = crop; }
    void SetScreenshotCallback(std::function<void()> onScreenshot) { m_OnScreenshot = std::move(onScreenshot); }
    void SetCameraMatrices(const glm::mat4& model, const glm::mat4& modelView, const glm::mat4& proj)
    {
        m_Model = model;
        m_ModelView = modelView;
        m_Proj = proj;
    }
    void SetLoadingState(
        bool isLoading,
        float progress,
        const std::string& stage,
        const std::string& fileName,
        const std::string& errorMessage = {});

    uint32_t GetWidth() const { return m_Width; }
    uint32_t GetHeight() const { return m_Height; }
    bool IsHovered() const { return m_IsHovered; }
    bool IsFocused() const { return m_IsFocused; }

    void OnRender() override;

private:
    nvrhi::ITexture* m_Texture = nullptr;
    gs::editor::SplatEditor* m_Editor = nullptr;
    gs::editor::ToolManager* m_ToolManager = nullptr;
    gs::physics::FPSController* m_FPSController = nullptr;
    const gs::physics::VoxelGrid* m_VoxelGrid = nullptr;
    const gs::CropSettings* m_Crop = nullptr;
    std::function<void()> m_OnToggleFPS;
    std::function<void()> m_OnScreenshot;
    uint32_t m_Width = 1280;
    uint32_t m_Height = 720;
    bool m_IsHovered = false;
    bool m_IsFocused = false;
    size_t m_LastSelectionTool = 0;
    glm::mat4 m_Model = glm::mat4(1.0f);
    glm::mat4 m_ModelView = glm::mat4(1.0f);
    glm::mat4 m_Proj = glm::mat4(1.0f);
    bool m_IsLoading = false;
    float m_LoadProgress = 0.0f;
    std::string m_LoadStage;
    std::string m_LoadFileName;
    std::string m_LoadError;
};

}
