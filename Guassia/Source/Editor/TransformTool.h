#pragma once
#include <functional>
#include "Editor/IEditorTool.h"
#include "UI/Panels/InspectorPanel.h"

namespace gs::editor {

enum class TransformMode : int
{
    Translate = 0,
    Rotate = 1,
    Scale = 2
};

class TransformTool : public IEditorTool
{
public:
    explicit TransformTool(gs::ui::RenderSettings& settings, std::function<void()> onCenterToOrigin = {});

    std::string_view GetId() const override { return "transform"; }
    std::string_view GetName() const override { return "Transform"; }
    std::string_view GetShortcutHint() const override { return "T"; }
    bool ClearsSelectionOnCancel() const override { return false; }

    void OnDeactivate() override;
    void OnCancel() override;
    void OnInput(const ViewportInput& input, SplatEditor& editor) override;
    void OnDrawOverlay(ImDrawList* drawList, const ViewportInput& input) const override;
    void OnRenderInspector() override;

    TransformMode GetMode() const { return m_Mode; }
    void SetMode(TransformMode mode) { m_Mode = mode; }

private:
    bool ProjectWorldPoint(const glm::vec3& worldPos, const ViewportInput& input, ImVec2& outScreen) const;
    int HitTestAxis(const ViewportInput& input) const;
    static float DistanceToSegment(const ImVec2& p, const ImVec2& a, const ImVec2& b);

    gs::ui::RenderSettings& m_Settings;
    std::function<void()> m_OnCenterToOrigin;
    TransformMode m_Mode = TransformMode::Translate;

    int m_HoveredAxis = -1; // 0: X, 1: Y, 2: Z
    int m_ActiveAxis = -1;
    bool m_IsDragging = false;
    glm::vec2 m_DragStartMouse = glm::vec2(0.0f);
    glm::vec2 m_DragAxisDirScreen = glm::vec2(1.0f, 0.0f);
    float m_DragWorldPerPixel = 0.01f;
    glm::vec3 m_DragStartPos = glm::vec3(0.0f);
    glm::vec3 m_DragStartRot = glm::vec3(0.0f);
    float m_DragStartScale = 1.0f;
};

} // namespace gs::editor
