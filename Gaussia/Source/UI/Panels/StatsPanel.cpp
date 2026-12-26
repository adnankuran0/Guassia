#include "UI/Panels/StatsPanel.h"
#include "UI/UITheme.h"
#include <algorithm>
#include <cstdio>

namespace gs::ui {

void StatsPanel::PushFrameSample(float deltaTimeSeconds, size_t gaussianCount, uint32_t viewportWidth, uint32_t viewportHeight)
{
    m_LastFrameTimeMs = deltaTimeSeconds * 1000.0f;
    m_LastFps = (deltaTimeSeconds > 0.00001f) ? (1.0f / deltaTimeSeconds) : 0.0f;
    m_GaussianCount = gaussianCount;
    m_ViewportWidth = viewportWidth;
    m_ViewportHeight = viewportHeight;

    m_FrameTimeHistory[m_HistoryOffset] = m_LastFrameTimeMs;
    m_HistoryOffset = (m_HistoryOffset + 1) % kHistorySize;
}

void StatsPanel::OnRender()
{
    ImGui::Columns(2, "##StatsCols", false);
    ImGui::SetColumnWidth(0, 220.0f);

    ImGui::TextColored(ThemeColors::TextMuted, "FPS");
    ImGui::SameLine(110.0f);
    ImGui::TextColored(ThemeColors::Success, "%.1f", m_LastFps);

    ImGui::TextColored(ThemeColors::TextMuted, "Frame Time");
    ImGui::SameLine(110.0f);
    ImGui::Text("%.2f ms", m_LastFrameTimeMs);

    ImGui::TextColored(ThemeColors::TextMuted, "Gaussians");
    ImGui::SameLine(110.0f);
    ImGui::Text("%zu", m_GaussianCount);

    ImGui::TextColored(ThemeColors::TextMuted, "Viewport");
    ImGui::SameLine(110.0f);
    ImGui::Text("%ux%u", m_ViewportWidth, m_ViewportHeight);

    ImGui::NextColumn();

    float maxMs = 16.67f;
    for (float v : m_FrameTimeHistory)
        maxMs = std::max(maxMs, v);

    char overlay[48];
    std::snprintf(overlay, sizeof(overlay), "Frame Time (%.2f ms)", m_LastFrameTimeMs);

    ImVec2 plotSize = ImGui::GetContentRegionAvail();
    if (plotSize.y < 48.0f) plotSize.y = 48.0f;

    ImGui::PlotLines(
        "##FrameTimePlot",
        m_FrameTimeHistory.data(),
        static_cast<int>(kHistorySize),
        static_cast<int>(m_HistoryOffset),
        overlay,
        0.0f,
        maxMs * 1.15f,
        plotSize);

    ImGui::Columns(1);
}

}
