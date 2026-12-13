#pragma once
#include <cstdint>
#include "UI/IPanel.h"
#include "nvrhi/nvrhi.h"

namespace gs::ui {

class ViewportPanel : public IPanel
{
public:
    std::string_view GetId() const override { return "Viewport"; }
    std::string_view GetTitle() const override { return "Viewport"; }
    DockSlot GetDefaultDockSlot() const override { return DockSlot::Center; }
    ImGuiWindowFlags GetWindowFlags() const override
    {
        return ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
    }

    void SetTexture(nvrhi::ITexture* texture) { m_Texture = texture; }

    uint32_t GetWidth() const { return m_Width; }
    uint32_t GetHeight() const { return m_Height; }
    bool IsHovered() const { return m_IsHovered; }
    bool IsFocused() const { return m_IsFocused; }

    void OnRender() override;

private:
    nvrhi::ITexture* m_Texture = nullptr;
    uint32_t m_Width = 1280;
    uint32_t m_Height = 720;
    bool m_IsHovered = false;
    bool m_IsFocused = false;
};

}
