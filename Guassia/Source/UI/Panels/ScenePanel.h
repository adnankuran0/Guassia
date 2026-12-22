#pragma once
#include <string>
#include "UI/IPanel.h"

namespace gs::ui {

struct SceneInfo
{
    std::string filePath;
    std::string fileName;
    size_t gaussianCount = 0;
    int shDegree = 0;
    bool isLoading = false;
    float loadProgress = 0.0f;
};

class ScenePanel : public IPanel
{
public:
    explicit ScenePanel(const SceneInfo& sceneInfo);

    std::string_view GetId() const override { return "Scene"; }
    std::string_view GetTitle() const override { return "Scene"; }
    DockSlot GetDefaultDockSlot() const override { return DockSlot::Left; }

    void OnRender() override;

private:
    const SceneInfo& m_SceneInfo;
};

}
