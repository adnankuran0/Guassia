#pragma once
#include "imgui.h"

namespace gs::ui {

struct ThemeColors
{
    static constexpr ImVec4 Accent        = ImVec4(0.24f, 0.52f, 0.96f, 1.00f);
    static constexpr ImVec4 AccentHover   = ImVec4(0.32f, 0.59f, 1.00f, 1.00f);
    static constexpr ImVec4 AccentActive  = ImVec4(0.18f, 0.44f, 0.86f, 1.00f);
    static constexpr ImVec4 TextPrimary   = ImVec4(0.92f, 0.94f, 0.96f, 1.00f);
    static constexpr ImVec4 TextMuted     = ImVec4(0.56f, 0.60f, 0.66f, 1.00f);
    static constexpr ImVec4 Success       = ImVec4(0.25f, 0.78f, 0.52f, 1.00f);
    static constexpr ImVec4 Warning       = ImVec4(0.95f, 0.72f, 0.25f, 1.00f);
};

void LoadFonts();
void ApplyModernDarkTheme();
void ApplyModernLightTheme();
void ApplyTheme(bool lightMode);

}
