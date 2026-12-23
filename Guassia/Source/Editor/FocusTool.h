#pragma once
#include "Editor/IEditorTool.h"

namespace gs {
class CameraController;
}

namespace gs::editor {

class FocusTool : public IEditorTool
{
public:
    explicit FocusTool(gs::CameraController& cameraController);

    std::string_view GetId() const override { return "focus"; }
    std::string_view GetName() const override { return "Focus"; }
    std::string_view GetShortcutHint() const override { return "F"; }
    bool ClearsSelectionOnCancel() const override { return false; }

    void OnInput(const ViewportInput& input, SplatEditor& editor) override;
    void OnDrawOverlay(ImDrawList* drawList, const ViewportInput& input) const override;
    void OnRenderInspector() override;

private:
    bool ProjectToScreen(const glm::vec3& localPos, const ViewportInput& input, ImVec2& outScreen) const;

    gs::CameraController& m_CameraController;
    bool m_AutoDistance = true;
    float m_CustomDistance = 3.0f;
};

} // namespace gs::editor
