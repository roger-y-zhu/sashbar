#include "app/layout_cards.h"

namespace {

constexpr COLORREF kDesktop = RGB(58, 110, 165);
constexpr COLORREF kBar = RGB(243, 243, 243);
constexpr COLORREF kButton = RGB(0, 95, 184);

void fill(HDC dc, const RECT& area, COLORREF colour) {
    SetDCBrushColor(dc, colour);
    FillRect(dc, &area, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}

}

void drawLayoutCard(const DRAWITEMSTRUCT& item, const Layout& layout, bool inEffect, HFONT font, UINT dpi) {
    const auto scaled = [dpi](int value) { return MulDiv(value, static_cast<int>(dpi), 96); };
    const HDC dc = item.hDC;
    const int saved = SaveDC(dc);

    FillRect(dc, &item.rcItem, GetSysColorBrush((item.itemState & ODS_SELECTED) ? COLOR_BTNFACE : COLOR_WINDOW));
    RECT border = item.rcItem;
    const HBRUSH borderBrush = GetSysColorBrush(inEffect ? COLOR_HIGHLIGHT : COLOR_BTNSHADOW);
    for (int i = 0; i < (inEffect ? scaled(2) : 1); ++i) {
        FrameRect(dc, &border, borderBrush);
        InflateRect(&border, -1, -1);
    }

    const RECT screen{item.rcItem.left + scaled(7), item.rcItem.top + scaled(7), item.rcItem.right - scaled(7),
                      item.rcItem.top + scaled(55)};
    const bool disabled = (item.itemState & ODS_DISABLED) != 0;
    fill(dc, screen, disabled ? GetSysColor(COLOR_GRAYTEXT) : kDesktop);

    const bool side = layout.edge == Edge::left;
    const bool labels = layout.combine == Combine::never;
    RECT bar = screen;
    if (side) bar.right = bar.left + scaled(labels ? 28 : 11);
    else bar.top = bar.bottom - scaled(11);
    fill(dc, bar, kBar);

    const int size = scaled(5);
    const int step = side ? scaled(10) : scaled(labels ? 24 : 9);
    const int count = 3;
    int x = bar.left + scaled(3);
    if (!side && layout.alignment == DWORD{1}) x = (bar.left + bar.right - (count - 1) * step - size) / 2;
    int y = bar.top + scaled(3);
    for (int i = 0; i < count; ++i) {
        fill(dc, {x, y, x + size, y + size}, disabled ? GetSysColor(COLOR_GRAYTEXT) : kButton);
        if (labels) fill(dc, {x + size + scaled(2), y + scaled(2), x + size + scaled(side ? 18 : 14), y + scaled(3)}, disabled ? GetSysColor(COLOR_GRAYTEXT) : kButton);
        if (side) y += step;
        else x += step;
    }

    SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, GetSysColor(disabled ? COLOR_GRAYTEXT : COLOR_WINDOWTEXT));
    RECT text{item.rcItem.left + scaled(4), screen.bottom + scaled(4), item.rcItem.right - scaled(4),
              item.rcItem.bottom - scaled(3)};
    DrawTextW(dc, layout.name, -1, &text, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX);

    if ((item.itemState & ODS_FOCUS) && !(item.itemState & ODS_NOFOCUSRECT)) {
        RECT focus = item.rcItem;
        InflateRect(&focus, -scaled(3), -scaled(3));
        SetTextColor(dc, GetSysColor(COLOR_WINDOWTEXT));
        SetBkColor(dc, GetSysColor(COLOR_WINDOW));
        DrawFocusRect(dc, &focus);
    }
    RestoreDC(dc, saved);
}
