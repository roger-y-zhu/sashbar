#include "app/theme.h"

#include <dwmapi.h>
#include <uxtheme.h>
#include <vsstyle.h>

#include <algorithm>
#include <string>

namespace {

Palette current;

DWORD userValue(const wchar_t* key, const wchar_t* name, DWORD fallback) {
    DWORD value = 0;
    DWORD size = sizeof(value);
    const LSTATUS status = RegGetValueW(HKEY_CURRENT_USER, key, name, RRF_RT_REG_DWORD, nullptr, &value, &size);
    return status == ERROR_SUCCESS ? value : fallback;
}

bool highContrastOn() {
    HIGHCONTRASTW contrast{sizeof(contrast)};
    return SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0) && (contrast.dwFlags & HCF_HIGHCONTRASTON);
}

}

const Palette& refreshPalette() {
    if (current.dark) {
        DeleteObject(current.backgroundBrush);
        DeleteObject(current.fieldBrush);
        DeleteObject(current.lineBrush);
    }
    current = {};
    current.highContrast = highContrastOn();
    current.dark = !current.highContrast &&
                   userValue(L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"AppsUseLightTheme", 1) == 0;
    if (current.dark) {
        current.text = RGB(255, 255, 255);
        current.greyed = RGB(128, 128, 128);
        current.background = RGB(32, 32, 32);
        current.field = RGB(45, 45, 45);
        current.selected = RGB(61, 61, 61);
        current.selectedText = current.text;
        current.backgroundBrush = CreateSolidBrush(current.background);
        current.fieldBrush = CreateSolidBrush(current.field);
        current.lineBrush = CreateSolidBrush(current.selected);
    } else {
        current.text = GetSysColor(COLOR_WINDOWTEXT);
        current.greyed = GetSysColor(COLOR_GRAYTEXT);
        current.background = GetSysColor(COLOR_WINDOW);
        current.field = current.background;
        current.selected = GetSysColor(current.highContrast ? COLOR_HIGHLIGHT : COLOR_3DFACE);
        current.selectedText = GetSysColor(current.highContrast ? COLOR_HIGHLIGHTTEXT : COLOR_WINDOWTEXT);
        current.backgroundBrush = GetSysColorBrush(COLOR_WINDOW);
        current.fieldBrush = GetSysColorBrush(COLOR_WINDOW);
        current.lineBrush = GetSysColorBrush(current.highContrast ? COLOR_WINDOWTEXT : COLOR_3DLIGHT);
    }
    return current;
}

const Palette& palette() { return current; }

void themeControl(HWND control, const wchar_t* darkTheme) {
    SetWindowTheme(control, current.dark ? darkTheme : nullptr, nullptr);
}

void themeWindow(HWND window) {
    const BOOL dark = current.dark;
    DwmSetWindowAttribute(window, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
    themeControl(window);
}

void drawCheckBox(const NMCUSTOMDRAW& draw, HFONT font) {
    const HWND box = draw.hdr.hwndFrom;
    const HDC dc = draw.hdc;
    RECT area{};
    GetClientRect(box, &area);
    FillRect(dc, &area, current.backgroundBrush);

    const bool disabled = !IsWindowEnabled(box);
    int state = disabled ? CBS_UNCHECKEDDISABLED
                : draw.uItemState & CDIS_SELECTED ? CBS_UNCHECKEDPRESSED
                : draw.uItemState & CDIS_HOT ? CBS_UNCHECKEDHOT
                                             : CBS_UNCHECKEDNORMAL;
    if (SendMessageW(box, BM_GETCHECK, 0, 0) == BST_CHECKED) state += CBS_CHECKEDNORMAL - CBS_UNCHECKEDNORMAL;

    const int dpi = static_cast<int>(GetDpiForWindow(box));
    SIZE glyph{MulDiv(13, dpi, 96), MulDiv(13, dpi, 96)};
    const HTHEME theme = OpenThemeData(box, L"Button");
    if (theme) GetThemePartSize(theme, dc, BP_CHECKBOX, state, nullptr, TS_DRAW, &glyph);
    RECT mark{area.left, (area.top + area.bottom - glyph.cy) / 2, area.left + glyph.cx, 0};
    mark.bottom = mark.top + glyph.cy;
    if (theme) {
        DrawThemeBackground(theme, dc, BP_CHECKBOX, state, &mark, nullptr);
        CloseThemeData(theme);
    }

    std::wstring text(static_cast<size_t>(GetWindowTextLengthW(box)) + 1, L'\0');
    text.resize(static_cast<size_t>(GetWindowTextW(box, text.data(), static_cast<int>(text.size()))));
    const LRESULT cues = SendMessageW(box, WM_QUERYUISTATE, 0, 0);
    const UINT format = DT_SINGLELINE | DT_VCENTER | (cues & UISF_HIDEACCEL ? DT_HIDEPREFIX : 0);
    RECT label{mark.right + MulDiv(6, dpi, 96), area.top, area.right, area.bottom};
    const HGDIOBJ previous = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, disabled ? current.greyed : current.text);
    DrawTextW(dc, text.c_str(), -1, &label, format);
    if ((draw.uItemState & CDIS_FOCUS) && !(cues & UISF_HIDEFOCUS)) {
        RECT measured = label;
        DrawTextW(dc, text.c_str(), -1, &measured, format | DT_CALCRECT);
        const int height = measured.bottom - measured.top;
        RECT focus{label.left - 1, (area.top + area.bottom - height) / 2, std::min(measured.right + 1, area.right), 0};
        focus.bottom = focus.top + height;
        SetTextColor(dc, current.text);
        SetBkColor(dc, current.background);
        DrawFocusRect(dc, &focus);
    }
    SelectObject(dc, previous);
}

void drawPageItem(const DRAWITEMSTRUCT& item, int accentWidth, int indent) {
    if (item.itemID == static_cast<UINT>(-1)) return;
    const bool selected = (item.itemState & ODS_SELECTED) != 0;
    const HBRUSH fill = CreateSolidBrush(selected ? current.selected : current.background);
    FillRect(item.hDC, &item.rcItem, fill);
    DeleteObject(fill);
    if (selected) {
        RECT accent = item.rcItem;
        accent.right = accent.left + accentWidth;
        FillRect(item.hDC, &accent, GetSysColorBrush(current.highContrast ? COLOR_HIGHLIGHTTEXT : COLOR_HIGHLIGHT));
    }
    wchar_t text[128]{};
    if (SendMessageW(item.hwndItem, LB_GETTEXTLEN, item.itemID, 0) < static_cast<LRESULT>(ARRAYSIZE(text))) {
        SendMessageW(item.hwndItem, LB_GETTEXT, item.itemID, reinterpret_cast<LPARAM>(text));
    }
    RECT label = item.rcItem;
    label.left += indent;
    SetBkMode(item.hDC, TRANSPARENT);
    SetTextColor(item.hDC, selected ? current.selectedText : current.text);
    DrawTextW(item.hDC, text, -1, &label, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
    if ((item.itemState & ODS_FOCUS) && !(item.itemState & ODS_NOFOCUSRECT)) {
        SetTextColor(item.hDC, current.selectedText);
        DrawFocusRect(item.hDC, &item.rcItem);
    }
}

int textScale() {
    return static_cast<int>(std::clamp<DWORD>(userValue(L"Software\\Microsoft\\Accessibility", L"TextScaleFactor", 100), 100, 225));
}
