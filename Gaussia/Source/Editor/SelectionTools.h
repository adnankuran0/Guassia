#pragma once
#include <vector>
#include "Editor/IEditorTool.h"

namespace gs::editor {

class SelectBoxTool : public IEditorTool
{
public:
    std::string_view GetId() const override { return "select_box"; }
    std::string_view GetName() const override { return "Box"; }
    std::string_view GetShortcutHint() const override { return "B"; }

    void OnDeactivate() override { OnCancel(); }
    void OnCancel() override;
    void OnInput(const ViewportInput& input, SplatEditor& editor) override;
    void OnDrawOverlay(ImDrawList* drawList, const ViewportInput& input) const override;
    void OnRenderInspector() override;

private:
    bool m_IsDragging = false;
    glm::vec2 m_StartPos = glm::vec2(0.0f);
    glm::vec2 m_CurrentPos = glm::vec2(0.0f);
    SelectionMode m_ActiveMode = SelectionMode::Replace;
};

class SelectBrushTool : public IEditorTool
{
public:
    std::string_view GetId() const override { return "select_brush"; }
    std::string_view GetName() const override { return "Brush"; }
    std::string_view GetShortcutHint() const override { return "R"; }

    void OnDeactivate() override { OnCancel(); }
    void OnCancel() override;
    void OnInput(const ViewportInput& input, SplatEditor& editor) override;
    void OnDrawOverlay(ImDrawList* drawList, const ViewportInput& input) const override;
    void OnRenderInspector() override;

    float GetRadius() const { return m_Radius; }
    void SetRadius(float r);

private:
    float m_Radius = 32.0f;
    bool m_IsPainting = false;
    glm::vec2 m_LastPaintPos = glm::vec2(-1.0f);
    SelectionMode m_ActiveMode = SelectionMode::Replace;
};

class SelectLassoTool : public IEditorTool
{
public:
    std::string_view GetId() const override { return "select_lasso"; }
    std::string_view GetName() const override { return "Lasso"; }
    std::string_view GetShortcutHint() const override { return "L"; }

    void OnDeactivate() override { OnCancel(); }
    void OnCancel() override;
    void OnInput(const ViewportInput& input, SplatEditor& editor) override;
    void OnDrawOverlay(ImDrawList* drawList, const ViewportInput& input) const override;
    void OnRenderInspector() override;

private:
    bool m_IsDragging = false;
    std::vector<glm::vec2> m_Points;
    SelectionMode m_ActiveMode = SelectionMode::Replace;
};

} // namespace gs::editor
