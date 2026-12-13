#pragma once
#include <array>
#include <cstdint>
#include "UI/IPanel.h"

namespace gs::ui {

class StatsPanel : public IPanel
{
public:
    std::string_view GetId() const override { return "Performance"; }
    std::string_view GetTitle() const override { return "Performance"; }
    DockSlot GetDefaultDockSlot() const override { return DockSlot::Bottom; }

    void PushFrameSample(float deltaTimeSeconds, size_t gaussianCount, uint32_t viewportWidth, uint32_t viewportHeight);
    void OnRender() override;

private:
    static constexpr size_t kHistorySize = 120;
    std::array<float, kHistorySize> m_FrameTimeHistory{};
    size_t m_HistoryOffset = 0;

    float m_LastFps = 0.0f;
    float m_LastFrameTimeMs = 0.0f;
    size_t m_GaussianCount = 0;
    uint32_t m_ViewportWidth = 0;
    uint32_t m_ViewportHeight = 0;
};

}
