#pragma once
#include <cstdint>
#include <string>
#include "UI/IPanel.h"
#include "nvrhi/nvrhi.h"

namespace gs::editor {
class SplatEditor;
class ToolManager;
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
    uint32_t m_Width = 1280;
    uint32_t m_Height = 720;
    bool m_IsHovered = false;
    bool m_IsFocused = false;
    bool m_IsLoading = false;
    float m_LoadProgress = 0.0f;
    std::string m_LoadStage;
    std::string m_LoadFileName;
    std::string m_LoadError;
};

}
