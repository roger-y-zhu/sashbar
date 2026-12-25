#include "app/reservations.h"

#include <shellapi.h>

#include <algorithm>

namespace {

APPBARDATA appBar(HWND window) {
    APPBARDATA data{sizeof(data)};
    data.hWnd = window;
    return data;
}

}

void Reservations::set(const std::vector<Strip>& strips) {
    std::erase_if(held_, [&](const auto& entry) {
        if (std::ranges::any_of(strips, [&](const Strip& strip) { return strip.device == entry.first; })) return false;
        APPBARDATA data = appBar(entry.second.window);
        SHAppBarMessage(ABM_REMOVE, &data);
        DestroyWindow(entry.second.window);
        return true;
    });
    for (const Strip& strip : strips) {
        auto held = held_.find(strip.device);
        if (held == held_.end()) {
            const HWND window = CreateWindowExW(WS_EX_TOOLWINDOW, L"STATIC", nullptr, WS_POPUP, 0, 0, 0, 0, nullptr,
                                                nullptr, GetModuleHandleW(nullptr), nullptr);
            if (!window) continue;
            APPBARDATA data = appBar(window);
            data.uCallbackMessage = WM_APP;
            if (!SHAppBarMessage(ABM_NEW, &data)) {
                DestroyWindow(window);
                continue;
            }
            held = held_.emplace(strip.device, Held{window}).first;
        } else if (held->second.strip.edge == strip.edge && EqualRect(&held->second.strip.bounds, &strip.bounds)) {
            continue;
        }
        held->second.strip = strip;
        APPBARDATA data = appBar(held->second.window);
        data.uEdge = strip.edge == Edge::left    ? ABE_LEFT
                     : strip.edge == Edge::top   ? ABE_TOP
                     : strip.edge == Edge::right ? ABE_RIGHT
                                                 : ABE_BOTTOM;
        data.rc = strip.bounds;
        SHAppBarMessage(ABM_SETPOS, &data);
    }
}
