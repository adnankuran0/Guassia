#pragma once
#include "UI/IPanel.h"
#include "Camera.h"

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

    void OnRender() override;

private:
    RenderSettings& m_Settings;
    const Camera& m_Camera;
};

}
