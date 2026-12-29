#include "app/window_match.h"

#include <algorithm>
#include <optional>

#include "app/look_watch.h"
#include "core/monitors.h"

namespace {

constexpr UINT kRecheckMs = 100;
constexpr UINT kVerifyMs = 500;
constexpr UINT kSlowMs = 2000;
constexpr UINT kAppearMs = 150;
constexpr UINT kSpacingMs = 80;
constexpr size_t kSeenWindows = 64;
constexpr int kInset = 3;
constexpr int kDepth = 4;
constexpr int kPoints = 64;
constexpr size_t kEnoughPixels = 16 * kDepth;

struct EdgeStrip {
    std::optional<std::vector<unsigned>> pixels;
    bool covered = false;
};

bool isResizableWindow(HWND window) {
    return window && !GetWindow(window, GW_OWNER) && (GetWindowLongPtrW(window, GWL_STYLE) & WS_THICKFRAME) &&
           !(GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TOOLWINDOW);
}

EdgeStrip edgePixels(HWND window, const RECT& area, Edge edge) {
    const bool side = edge == Edge::left || edge == Edge::right;
    RECT strip = area;
    if (edge == Edge::left) strip.left += kInset;
    if (edge == Edge::top) strip.top += kInset;
    if (edge == Edge::right) strip.left = strip.right - kInset - kDepth;
    if (edge == Edge::bottom) strip.top = strip.bottom - kInset - kDepth;
    const int width = side ? kDepth : static_cast<int>(area.right - area.left);
    const int height = side ? static_cast<int>(area.bottom - area.top) : kDepth;

    BITMAPINFO info{};
    info.bmiHeader = {sizeof(info.bmiHeader), width, -height, 1, 32, BI_RGB};
    void* bits = nullptr;
    const HDC screen = GetDC(nullptr);
    const HDC memory = CreateCompatibleDC(screen);
    const HBITMAP bitmap = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    const HGDIOBJ before = bitmap ? SelectObject(memory, bitmap) : nullptr;
    EdgeStrip result;
    int others = 0;
    if (before && BitBlt(memory, 0, 0, width, height, screen, strip.left, strip.top, SRCCOPY)) {
        GdiFlush();
        auto& pixels = result.pixels.emplace();
        const auto* const captured = static_cast<const DWORD*>(bits);
        for (int i = 0; i < kPoints; ++i) {
            const int along = (2 * i + 1) * (side ? height : width) / (2 * kPoints);
            const POINT point{strip.left + (side ? 0 : along), strip.top + (side ? along : 0)};
            const HWND owner = GetAncestor(WindowFromPoint(point), GA_ROOT);
            if (owner != window) {
                others += isResizableWindow(owner);
                continue;
            }
            for (int depth = 0; depth < kDepth; ++depth) {
                const int x = side ? depth : along;
                const int y = side ? along : depth;
                pixels.push_back(captured[y * width + x] & 0xFFFFFF);
            }
        }
        result.covered = IsWindowEnabled(window) && pixels.size() < kEnoughPixels && others > kPoints / 2;
    }
    if (before) SelectObject(memory, before);
    if (bitmap) DeleteObject(bitmap);
    DeleteDC(memory);
    ReleaseDC(nullptr, screen);
    return result;
}

RECT beyondBar(RECT area, const TaskbarInfo& bar) {
    if (bar.edge == Edge::left) area.left = std::max(area.left, bar.bounds.right);
    if (bar.edge == Edge::top) area.top = std::max(area.top, bar.bounds.bottom);
    if (bar.edge == Edge::right) area.right = std::min(area.right, bar.bounds.left);
    if (bar.edge == Edge::bottom) area.bottom = std::min(area.bottom, bar.bounds.top);
    return area;
}

bool overlapsWindows(const MONITORINFO& monitor, Edge edge) {
    if (edge == Edge::left) return monitor.rcWork.left == monitor.rcMonitor.left;
    if (edge == Edge::top) return monitor.rcWork.top == monitor.rcMonitor.top;
    if (edge == Edge::right) return monitor.rcWork.right == monitor.rcMonitor.right;
    return monitor.rcWork.bottom == monitor.rcMonitor.bottom;
}

bool blocksCapture(HWND window) {
    DWORD affinity = WDA_NONE;
    return GetWindowDisplayAffinity(window, &affinity) && affinity != WDA_NONE;
}

bool hiddenBar(HWND bar) {
    RECT box{};
    return GetWindowRgnBox(bar, &box) == NULLREGION;
}

bool lightTaskbar() {
    DWORD value = 0;
    DWORD size = sizeof(value);
    return RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                        L"SystemUsesLightTheme", RRF_RT_REG_DWORD, nullptr, &value, &size) == ERROR_SUCCESS &&
           value != 0;
}

}

void WindowMatch::watch(HWND window, const Config& config) {
    window_ = window;
    std::map<std::wstring, int> wanted;
    for (const auto& monitor : config.monitors) {
        const int seeThrough = seeThroughFor(&monitor, true, false);
        if (config.enabled && monitor.matchWindow && seeThrough < 100) wanted.emplace(monitor.id, seeThrough);
    }
    if (wanted == monitors_) return;
    monitors_ = std::move(wanted);
    soon();
}

void WindowMatch::soon(UINT delay) {
    if (soon_ || !window_ || (monitors_.empty() && colours_.empty())) return;
    soon_ = SetTimer(window_, kTimer, delay, nullptr) != 0;
}

std::vector<HWND> WindowMatch::followed() const {
    std::vector<HWND> windows;
    for (const auto& [monitor, colour] : settled_) {
        windows.push_back(static_cast<HWND>(const_cast<void*>(colour.window)));
    }
    return windows;
}

bool WindowMatch::sample(bool early) {
    KillTimer(window_, kTimer);
    soon_ = false;
    std::map<HMONITOR, SettledColour> settled;
    std::vector<WindowColour> colours;
    bool confirm = false;
    bool following = false;
    const ULONGLONG now = GetTickCount64();
    ULONGLONG wait = kSlowMs;
    if (!monitors_.empty()) {
        const auto windows = topMaximisedWindows();
        const auto bars = listTaskbars();
        const bool light = lightTaskbar();
        for (const auto& monitor : listMonitors()) {
            const auto wanted = monitors_.find(monitor.id);
            if (wanted == monitors_.end()) continue;
            const auto window = std::ranges::find(windows, monitor.handle, &MaximisedWindow::monitor);
            const auto bar = std::ranges::find(bars, monitor.handle, &TaskbarInfo::monitor);
            MONITORINFO info{sizeof(info)};
            const bool measured = GetMonitorInfoW(monitor.handle, &info);
            const int seeThrough = measured && bar != bars.end() && overlapsWindows(info, bar->edge) ? wanted->second : 0;
            const auto tint = [&](unsigned rgb) { return readableColour(rgb, light, seeThrough); };
            const auto last = settled_.find(monitor.handle);
            if (early && window == windows.end() && last != settled_.end() &&
                IsZoomed(static_cast<HWND>(const_cast<void*>(last->second.window)))) {
                following = true;
                if (last->second.shown) colours.emplace_back(monitor.handle, tint(*last->second.shown));
                settled.insert(*last);
                continue;
            }
            if (window == windows.end() || bar == bars.end() || hiddenBar(bar->window) || !measured) continue;
            following = true;
            if (blocksCapture(window->window)) continue;
            SettledColour colour = settled_[monitor.handle];
            const auto seen = seen_.find(window->window);
            const bool appeared = colour.follow(window->window,
                                                seen == seen_.end() ? std::nullopt : std::optional(seen->second));
            ULONGLONG& readAt = readAt_[monitor.handle];
            if (appeared) readAt = early ? now + kAppearMs : now;
            if (now < readAt) {
                wait = std::min(wait, readAt - now);
                if (colour.shown) colours.emplace_back(monitor.handle, tint(*colour.shown));
                settled.emplace(monitor.handle, colour);
                continue;
            }
            readAt = now + kSpacingMs;
            EdgeStrip strip = edgePixels(window->window, info.rcWork, bar->edge);
            const RECT inner = beyondBar(info.rcWork, *bar);
            const auto enough = [&] { return strip.pixels && strip.pixels->size() >= kEnoughPixels; };
            if ((!colour.shown || colour.inherited) && !strip.covered && !enough() && !EqualRect(&inner, &info.rcWork)) {
                strip = edgePixels(window->window, inner, bar->edge);
            }
            confirm |= strip.covered ? colour.cover()
                                     : colour.offer(enough() ? dominantColour(*strip.pixels) : std::nullopt);
            if (colour.covered && !colour.shown) seen_.erase(window->window);
            else if (colour.shown && !colour.inherited && !colour.candidate) seen_[window->window] = *colour.shown;
            if (colour.shown) colours.emplace_back(monitor.handle, tint(*colour.shown));
            settled.emplace(monitor.handle, colour);
        }
    }
    if (seen_.size() > kSeenWindows) std::erase_if(seen_, [](const auto& entry) { return !IsWindow(entry.first); });
    settled_ = std::move(settled);
    const bool changed = colours != colours_;
    if (changed) verify_ = now + kVerifyMs;
    else if (now >= verify_) verify_ = 0;
    if (confirm) soon(kRecheckMs);
    else if (following) {
        if (verify_) wait = std::min(wait, verify_ - now);
        SetTimer(window_, kTimer, static_cast<UINT>(wait), nullptr);
    }
    if (changed) colours_ = std::move(colours);
    return changed;
}
