#pragma once
#include <string>
#include <string_view>
#include "imgui.h"

namespace gs::ui {

enum class DockSlot
{
    Center,
    Left,
    Right,
    Bottom
};

class IPanel
{
public:
    virtual ~IPanel() = default;

    virtual std::string_view GetId() const = 0;
    virtual std::string_view GetTitle() const = 0;
    virtual DockSlot GetDefaultDockSlot() const { return DockSlot::Right; }
    virtual ImGuiWindowFlags GetWindowFlags() const { return ImGuiWindowFlags_None; }

    virtual void OnUpdate(float dt) { (void)dt; }
    virtual void OnRender() = 0;

    bool IsOpen() const { return m_Open; }
    void SetOpen(bool open) { m_Open = open; }
    bool* GetOpenPtr() { return &m_Open; }

    std::string GetImGuiWindowName() const
    {
        return std::string(GetTitle()) + "###" + std::string(GetId());
    }

protected:
    bool m_Open = true;
};

}
