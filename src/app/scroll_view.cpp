#include "app/scroll_view.h"

#include <commctrl.h>

#include <algorithm>

#include "core/scroll_math.h"

namespace {

constexpr UINT_PTR kWindowSubclass = 1;
constexpr UINT_PTR kChildSubclass = 2;
constexpr int kLine = 34;

SIZE clientSize(HWND window) {
    RECT client{};
    GetClientRect(window, &client);
    return {client.right, client.bottom};
}

void showPosition(HWND window, const ScrollView& view) {
    const SIZE page = clientSize(window);
    const DWORD style = static_cast<DWORD>(GetWindowLongPtrW(window, GWL_STYLE));
    SCROLLINFO info{sizeof(info), SIF_RANGE | SIF_PAGE | SIF_POS};
    if (style & WS_HSCROLL) {
        info.nMax = view.content.cx - 1;
        info.nPage = static_cast<UINT>(page.cx);
        info.nPos = view.offset.x;
        SetScrollInfo(window, SB_HORZ, &info, TRUE);
    }
    if (style & WS_VSCROLL) {
        info.nMax = view.content.cy - 1;
        info.nPage = static_cast<UINT>(page.cy);
        info.nPos = view.offset.y;
        SetScrollInfo(window, SB_VERT, &info, TRUE);
    }
}

int positionAfter(HWND window, int bar, int request, int offset, int page, int line) {
    switch (request) {
        case SB_LINEUP: return offset - line;
        case SB_LINEDOWN: return offset + line;
        case SB_PAGEUP: return offset - page;
        case SB_PAGEDOWN: return offset + page;
        case SB_TOP: return 0;
        case SB_BOTTOM: return MAXLONG / 2;
        case SB_THUMBTRACK:
        case SB_THUMBPOSITION: {
            SCROLLINFO info{sizeof(info), SIF_TRACKPOS};
            GetScrollInfo(window, bar, &info);
            return info.nTrackPos;
        }
        default: return offset;
    }
}

LRESULT CALLBACK childProc(HWND child, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR, DWORD_PTR data) {
    if (message == WM_NCDESTROY) RemoveWindowSubclass(child, childProc, kChildSubclass);
    if ((message == WM_MOUSEWHEEL || message == WM_MOUSEHWHEEL) && !SendMessageW(child, CB_GETDROPPEDSTATE, 0, 0) &&
        (GetWindowLongPtrW(GetParent(child), GWL_STYLE) & (WS_HSCROLL | WS_VSCROLL))) {
        return SendMessageW(GetParent(child), message, wParam, lParam);
    }
    if (message == WM_SETFOCUS && GetKeyState(VK_LBUTTON) >= 0) {
        auto& view = *reinterpret_cast<ScrollView*>(data);
        const HWND window = GetParent(child);
        RECT area{};
        GetWindowRect(child, &area);
        MapWindowPoints(nullptr, window, reinterpret_cast<POINT*>(&area), 2);
        const SIZE page = clientSize(window);
        scrollTo(window, view,
                 {revealScroll(view.offset.x, page.cx, area.left + view.offset.x, area.right + view.offset.x, view.content.cx),
                  revealScroll(view.offset.y, page.cy, area.top + view.offset.y, area.bottom + view.offset.y, view.content.cy)});
    }
    return DefSubclassProc(child, message, wParam, lParam);
}

LRESULT CALLBACK windowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR, DWORD_PTR data) {
    auto& view = *reinterpret_cast<ScrollView*>(data);
    const SIZE page = clientSize(window);
    const int line = MulDiv(kLine, static_cast<int>(GetDpiForWindow(window)), 96);
    if (message == WM_NCDESTROY) RemoveWindowSubclass(window, windowProc, kWindowSubclass);
    if (message == WM_VSCROLL && !lParam) {
        scrollTo(window, view, {view.offset.x, positionAfter(window, SB_VERT, LOWORD(wParam), view.offset.y, page.cy, line)});
        return 0;
    }
    if (message == WM_HSCROLL && !lParam) {
        scrollTo(window, view, {positionAfter(window, SB_HORZ, LOWORD(wParam), view.offset.x, page.cx, line), view.offset.y});
        return 0;
    }
    if (message == WM_MOUSEWHEEL || message == WM_MOUSEHWHEEL) {
        const int distance = MulDiv(GET_WHEEL_DELTA_WPARAM(wParam), 2 * line, WHEEL_DELTA);
        const bool sideways = message == WM_MOUSEHWHEEL || view.content.cy <= page.cy;
        const int across = message == WM_MOUSEHWHEEL ? distance : -distance;
        scrollTo(window, view, sideways ? POINT{view.offset.x + across, view.offset.y} : POINT{view.offset.x, view.offset.y - distance});
        return TRUE;
    }
    return DefSubclassProc(window, message, wParam, lParam);
}

}

void scrollTo(HWND window, ScrollView& view, POINT offset) {
    const SIZE page = clientSize(window);
    const POINT next{clampScroll(offset.x, page.cx, view.content.cx), clampScroll(offset.y, page.cy, view.content.cy)};
    if (next.x == view.offset.x && next.y == view.offset.y) return;
    const int across = view.offset.x - next.x;
    const int down = view.offset.y - next.y;
    view.offset = next;
    ScrollWindowEx(window, across, down, nullptr, nullptr, nullptr, nullptr, SW_SCROLLCHILDREN | SW_INVALIDATE | SW_ERASE);
    showPosition(window, view);
}

SIZE fitScrolling(HWND panel, ScrollView& view, SIZE content, SIZE available) {
    view.content = content;
    SetWindowSubclass(panel, windowProc, kWindowSubclass, reinterpret_cast<DWORD_PTR>(&view));
    EnumChildWindows(panel, [](HWND child, LPARAM data) -> BOOL {
        SetWindowSubclass(child, childProc, kChildSubclass, static_cast<DWORD_PTR>(data));
        return TRUE;
    }, reinterpret_cast<LPARAM>(&view));

    const UINT dpi = GetDpiForWindow(panel);
    const Fit fit = fitWindow(content, {}, available,
                              {GetSystemMetricsForDpi(SM_CXVSCROLL, dpi), GetSystemMetricsForDpi(SM_CYHSCROLL, dpi)});
    ShowScrollBar(panel, SB_HORZ, fit.horizontal);
    ShowScrollBar(panel, SB_VERT, fit.vertical);
    SetWindowPos(panel, nullptr, 0, 0, fit.window.cx, fit.window.cy, SWP_NOZORDER | SWP_NOACTIVATE);
    showPosition(panel, view);
    return fit.window;
}
