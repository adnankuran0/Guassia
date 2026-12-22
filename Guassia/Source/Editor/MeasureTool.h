#pragma once
#include <vector>
#include "Editor/IEditorTool.h"

namespace gs::editor {

struct Measurement
{
    glm::vec3 pointA = glm::vec3(0.0f);
    glm::vec3 pointB = glm::vec3(0.0f);
};

class MeasureTool : public IEditorTool
{
public:
    std::string_view GetId() const override { return "measure"; }
    std::string_view GetName() const override { return "Measure"; }
    std::string_view GetShortcutHint() const override { return "M"; }
    bool ClearsSelectionOnCancel() const override { return false; }

    void OnDeactivate() override { OnCancel(); }
    void OnCancel() override;
    void OnInput(const ViewportInput& input, SplatEditor& editor) override;
    void OnDrawOverlay(ImDrawList* drawList, const ViewportInput& input) const override;
    void OnRenderInspector() override;

    const std::vector<Measurement>& GetMeasurements() const { return m_Measurements; }
    void ClearMeasurements();

private:
    const char* GetUnitLabel() const;
    bool ProjectToScreen(const glm::vec3& localPos, const ViewportInput& input, ImVec2& outScreen) const;

    std::vector<Measurement> m_Measurements;
    bool m_HasPendingA = false;
    glm::vec3 m_PendingA = glm::vec3(0.0f);

    float m_UnitScale = 1.0f;
    int m_UnitIndex = 0; // 0: u, 1: m, 2: cm, 3: mm
    bool m_ShowComponents = true;
};

} // namespace gs::editor
