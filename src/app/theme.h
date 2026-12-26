#pragma once
#include <windows.h>
#include <commctrl.h>

struct Palette {
    bool dark = false;
    bool highContrast = false;
    COLORREF text{};
    COLORREF greyed{};
    COLORREF background{};
    COLORREF field{};
    COLORREF selected{};
    COLORREF selectedText{};
    HBRUSH backgroundBrush{};
    HBRUSH fieldBrush{};
    HBRUSH lineBrush{};
};

const Palette& refreshPalette();
const Palette& palette();
void themeWindow(HWND window);
void themeControl(HWND control, const wchar_t* darkTheme = L"DarkMode_Explorer");
void drawCheckBox(const NMCUSTOMDRAW& draw, HFONT font);
void drawPageItem(const DRAWITEMSTRUCT& item, int accentWidth, int indent);
int textScale();
