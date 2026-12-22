#pragma once
#include "UI/IPanel.h"
#include "Camera.h"

namespace gs::editor {
class SplatEditor;
class ToolManager;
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

    void OnRender() override;

private:
    RenderSettings& m_Settings;
    const Camera& m_Camera;
    gs::editor::SplatEditor* m_Editor = nullptr;
    gs::editor::ToolManager* m_ToolManager = nullptr;
};

}
