#include "UI/UITheme.h"
#include <filesystem>

namespace gs::ui {

void LoadFonts()
{
    ImGuiIO& io = ImGui::GetIO();

    ImFontConfig config;
    config.OversampleH = 3;
    config.OversampleV = 2;
    config.PixelSnapH = true;

    const char* fontCandidates[] = {
        "C:/Windows/Fonts/segoeui.ttf",
        "C:/Windows/Fonts/inter.ttf",
        "C:/Windows/Fonts/arial.ttf"
    };

    bool loaded = false;
    for (const char* path : fontCandidates)
    {
        if (std::filesystem::exists(path))
        {
            if (io.Fonts->AddFontFromFileTTF(path, 15.5f, &config) != nullptr)
            {
                loaded = true;
                break;
            }
        }
    }

    if (!loaded)
    {
        io.Fonts->AddFontDefault();
    }
}

void ApplyModernDarkTheme()
{
    ImGuiStyle& style = ImGui::GetStyle();
    ImVec4* colors = style.Colors;

    // Surface palette (deep neutral slate/charcoal)
    const ImVec4 bgDarkest   = ImVec4(0.075f, 0.082f, 0.094f, 1.00f);
    const ImVec4 bgBase      = ImVec4(0.102f, 0.110f, 0.125f, 1.00f);
    const ImVec4 bgElevated  = ImVec4(0.137f, 0.149f, 0.169f, 1.00f);
    const ImVec4 bgHover     = ImVec4(0.184f, 0.200f, 0.227f, 1.00f);
    const ImVec4 bgActive    = ImVec4(0.224f, 0.243f, 0.275f, 1.00f);
    const ImVec4 border      = ImVec4(0.200f, 0.216f, 0.247f, 0.70f);
    const ImVec4 borderLight = ImVec4(0.280f, 0.302f, 0.345f, 0.85f);

    colors[ImGuiCol_Text]                   = ThemeColors::TextPrimary;
    colors[ImGuiCol_TextDisabled]           = ThemeColors::TextMuted;
    colors[ImGuiCol_WindowBg]               = bgBase;
    colors[ImGuiCol_ChildBg]                = bgDarkest;
    colors[ImGuiCol_PopupBg]                = ImVec4(0.118f, 0.129f, 0.149f, 0.98f);
    colors[ImGuiCol_Border]                 = border;
    colors[ImGuiCol_BorderShadow]           = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);

    colors[ImGuiCol_FrameBg]                = bgDarkest;
    colors[ImGuiCol_FrameBgHovered]         = bgElevated;
    colors[ImGuiCol_FrameBgActive]          = bgActive;

    colors[ImGuiCol_TitleBg]                = bgDarkest;
    colors[ImGuiCol_TitleBgActive]          = bgDarkest;
    colors[ImGuiCol_TitleBgCollapsed]       = bgDarkest;
    colors[ImGuiCol_MenuBarBg]              = bgDarkest;

    colors[ImGuiCol_ScrollbarBg]            = ImVec4(0.06f, 0.07f, 0.08f, 0.50f);
    colors[ImGuiCol_ScrollbarGrab]          = bgElevated;
    colors[ImGuiCol_ScrollbarGrabHovered]   = bgHover;
    colors[ImGuiCol_ScrollbarGrabActive]    = borderLight;

    colors[ImGuiCol_CheckMark]              = ThemeColors::Accent;
    colors[ImGuiCol_SliderGrab]             = ThemeColors::Accent;
    colors[ImGuiCol_SliderGrabActive]       = ThemeColors::AccentHover;

    colors[ImGuiCol_Button]                 = bgElevated;
    colors[ImGuiCol_ButtonHovered]          = bgHover;
    colors[ImGuiCol_ButtonActive]           = ThemeColors::AccentActive;

    colors[ImGuiCol_Header]                 = bgElevated;
    colors[ImGuiCol_HeaderHovered]          = bgHover;
    colors[ImGuiCol_HeaderActive]           = bgActive;

    colors[ImGuiCol_Separator]              = border;
    colors[ImGuiCol_SeparatorHovered]       = ThemeColors::Accent;
    colors[ImGuiCol_SeparatorActive]        = ThemeColors::AccentHover;

    colors[ImGuiCol_ResizeGrip]             = ImVec4(0.24f, 0.52f, 0.96f, 0.20f);
    colors[ImGuiCol_ResizeGripHovered]      = ImVec4(0.24f, 0.52f, 0.96f, 0.65f);
    colors[ImGuiCol_ResizeGripActive]       = ThemeColors::Accent;

    colors[ImGuiCol_Tab]                    = bgDarkest;
    colors[ImGuiCol_TabHovered]             = bgHover;
    colors[ImGuiCol_TabSelected]            = bgBase;
    colors[ImGuiCol_TabSelectedOverline]    = ThemeColors::Accent;
    colors[ImGuiCol_TabDimmed]              = bgDarkest;
    colors[ImGuiCol_TabDimmedSelected]      = bgElevated;
    colors[ImGuiCol_TabDimmedSelectedOverline] = ImVec4(0.24f, 0.52f, 0.96f, 0.45f);

    colors[ImGuiCol_DockingPreview]         = ImVec4(0.24f, 0.52f, 0.96f, 0.45f);
    colors[ImGuiCol_DockingEmptyBg]         = bgDarkest;

    colors[ImGuiCol_PlotLines]              = ThemeColors::Accent;
    colors[ImGuiCol_PlotLinesHovered]       = ThemeColors::AccentHover;
    colors[ImGuiCol_PlotHistogram]          = ThemeColors::Accent;
    colors[ImGuiCol_PlotHistogramHovered]   = ThemeColors::AccentHover;

    colors[ImGuiCol_TextSelectedBg]         = ImVec4(0.24f, 0.52f, 0.96f, 0.35f);
    colors[ImGuiCol_NavHighlight]           = ThemeColors::Accent;

    // Geometry & spacing
    style.WindowPadding     = ImVec2(10.0f, 10.0f);
    style.FramePadding      = ImVec2(8.0f, 5.0f);
    style.CellPadding       = ImVec2(6.0f, 4.0f);
    style.ItemSpacing       = ImVec2(8.0f, 6.0f);
    style.ItemInnerSpacing  = ImVec2(6.0f, 4.0f);
    style.IndentSpacing     = 18.0f;
    style.ScrollbarSize     = 12.0f;
    style.GrabMinSize       = 10.0f;

    style.WindowBorderSize  = 1.0f;
    style.ChildBorderSize   = 1.0f;
    style.PopupBorderSize   = 1.0f;
    style.FrameBorderSize   = 0.0f;
    style.TabBorderSize     = 0.0f;
    style.TabBarBorderSize  = 1.0f;

    style.WindowRounding    = 6.0f;
    style.ChildRounding     = 6.0f;
    style.FrameRounding     = 5.0f;
    style.PopupRounding     = 6.0f;
    style.ScrollbarRounding = 6.0f;
    style.GrabRounding      = 4.0f;
    style.TabRounding       = 5.0f;

    style.DockingSeparatorSize = 2.0f;
    style.WindowMenuButtonPosition = ImGuiDir_None;
}

}
