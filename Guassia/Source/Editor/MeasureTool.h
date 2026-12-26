#pragma once
#include <cstdint>
#include <vector>
#include "Editor/IEditorTool.h"

namespace gs::editor {

enum class MeasureMode
{
    Distance = 0,
    Polyline,
    Angle,
    Calibrate
};

struct Measurement
{
    glm::vec3 pointA = glm::vec3(0.0f);
    glm::vec3 pointB = glm::vec3(0.0f);
};

struct PolylineMeasurement
{
    std::vector<glm::vec3> points;
    bool closed = false;
};

struct AngleMeasurement
{
    glm::vec3 pointA = glm::vec3(0.0f);
    glm::vec3 vertexB = glm::vec3(0.0f);
    glm::vec3 pointC = glm::vec3(0.0f);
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

    MeasureMode GetMode() const { return m_Mode; }
    void SetMode(MeasureMode mode);

    const std::vector<Measurement>& GetMeasurements() const { return m_Measurements; }
    const std::vector<PolylineMeasurement>& GetPolylines() const { return m_Polylines; }
    const std::vector<AngleMeasurement>& GetAngles() const { return m_Angles; }
    float GetUnitScale() const { return m_UnitScale; }
    int GetUnitIndex() const { return m_UnitIndex; }
    bool GetShowComponents() const { return m_ShowComponents; }
    uint64_t GetRevision() const { return m_Revision; }
    void LoadSerializedData(
        std::vector<Measurement> distances,
        std::vector<PolylineMeasurement> polylines,
        std::vector<AngleMeasurement> angles,
        float unitScale,
        int unitIndex,
        bool showComponents);
    void ClearMeasurements();

private:
    const char* GetUnitLabel() const;
    bool ProjectToScreen(const glm::vec3& localPos, const ViewportInput& input, ImVec2& outScreen) const;
    static float ComputePolylineLength(const std::vector<glm::vec3>& pts, bool closed);
    static float ComputePolygonArea(const std::vector<glm::vec3>& pts);
    static float ComputeAngleDegrees(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c);

    MeasureMode m_Mode = MeasureMode::Distance;

    // Distance measurements
    std::vector<Measurement> m_Measurements;
    bool m_HasPendingA = false;
    glm::vec3 m_PendingA = glm::vec3(0.0f);

    // Polyline / Area measurements
    std::vector<PolylineMeasurement> m_Polylines;
    std::vector<glm::vec3> m_PendingPoly;

    // Angle measurements
    std::vector<AngleMeasurement> m_Angles;
    std::vector<glm::vec3> m_PendingAngle;

    // Scale calibration
    bool m_HasCalibA = false;
    bool m_HasCalibB = false;
    glm::vec3 m_CalibA = glm::vec3(0.0f);
    glm::vec3 m_CalibB = glm::vec3(0.0f);
    float m_CalibTargetLength = 1.0f;
    int m_CalibUnitIndex = 1; // default 'm'

    // Shared display settings
    float m_UnitScale = 1.0f;
    int m_UnitIndex = 0; // 0: u, 1: m, 2: cm, 3: mm
    bool m_ShowComponents = true;
    uint64_t m_Revision = 0;
};

} // namespace gs::editor
