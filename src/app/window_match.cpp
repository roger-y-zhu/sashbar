#include "app/window_match.h"

#include <algorithm>
#include <optional>

#include "app/look_watch.h"
#include "core/monitors.h"

namespace {

constexpr UINT kSoonMs = 300;
constexpr UINT kSlowMs = 2000;
constexpr int kInset = 3;
constexpr int kDepth = 4;
constexpr int kPoints = 64;
constexpr size_t kEnoughPixels = 16 * kDepth;

std::optional<std::vector<unsigned>> edgePixels(HWND window, const RECT& monitor, const TaskbarInfo& bar) {
    const bool side = bar.edge == Edge::left || bar.edge == Edge::right;
    const LONG inset = kInset + (side ? bar.bounds.right - bar.bounds.left : bar.bounds.bottom - bar.bounds.top);
    RECT strip = monitor;
    if (bar.edge == Edge::left) strip.left += inset;
    if (bar.edge == Edge::top) strip.top += inset;
    if (bar.edge == Edge::right) strip.left = strip.right - inset - kDepth;
    if (bar.edge == Edge::bottom) strip.top = strip.bottom - inset - kDepth;
    const int width = side ? kDepth : static_cast<int>(monitor.right - monitor.left);
    const int height = side ? static_cast<int>(monitor.bottom - monitor.top) : kDepth;

    BITMAPINFO info{};
    info.bmiHeader = {sizeof(info.bmiHeader), width, -height, 1, 32, BI_RGB};
    void* bits = nullptr;
    const HDC screen = GetDC(nullptr);
    const HDC memory = CreateCompatibleDC(screen);
    const HBITMAP bitmap = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    const HGDIOBJ before = bitmap ? SelectObject(memory, bitmap) : nullptr;
    std::optional<std::vector<unsigned>> pixels;
    if (before && BitBlt(memory, 0, 0, width, height, screen, strip.left, strip.top, SRCCOPY)) {
        GdiFlush();
        pixels.emplace();
        const auto* const captured = static_cast<const DWORD*>(bits);
        for (int i = 0; i < kPoints; ++i) {
            const int along = (2 * i + 1) * (side ? height : width) / (2 * kPoints);
            const POINT point{strip.left + (side ? 0 : along), strip.top + (side ? along : 0)};
            if (GetAncestor(WindowFromPoint(point), GA_ROOT) != window) continue;
            for (int depth = 0; depth < kDepth; ++depth) {
                const int x = side ? depth : along;
                const int y = side ? along : depth;
                pixels->push_back(captured[y * width + x] & 0xFFFFFF);
            }
        }
    }
    if (before) SelectObject(memory, before);
    if (bitmap) DeleteObject(bitmap);
    DeleteDC(memory);
    ReleaseDC(nullptr, screen);
    return pixels;
}

bool blocksCapture(HWND window) {
    DWORD affinity = WDA_NONE;
    return GetWindowDisplayAffinity(window, &affinity) && affinity != WDA_NONE;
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
    std::vector<std::wstring> wanted;
    for (const auto& monitor : config.monitors) {
        if (config.enabled && monitor.matchWindow) wanted.push_back(monitor.id);
    }
    if (wanted == monitors_) return;
    monitors_ = std::move(wanted);
    soon();
}

void WindowMatch::soon() {
    if (soon_ || !window_ || (monitors_.empty() && colours_.empty())) return;
    soon_ = SetTimer(window_, kTimer, kSoonMs, nullptr) != 0;
}

bool WindowMatch::sample() {
    KillTimer(window_, kTimer);
    soon_ = false;
    std::map<HMONITOR, SettledColour> settled;
    std::vector<WindowColour> colours;
    bool confirm = false;
    bool following = false;
    if (!monitors_.empty()) {
        const auto windows = topMaximisedWindows();
        const auto bars = listTaskbars();
        const bool light = lightTaskbar();
        for (const auto& monitor : listMonitors()) {
            if (std::ranges::find(monitors_, monitor.id) == monitors_.end()) continue;
            const auto window = std::ranges::find(windows, monitor.handle, &MaximisedWindow::monitor);
            const auto bar = std::ranges::find(bars, monitor.handle, &TaskbarInfo::monitor);
            if (window == windows.end() || bar == bars.end()) continue;
            following = true;
            if (blocksCapture(window->window)) continue;
            SettledColour colour = settled_[monitor.handle];
            const auto pixels = edgePixels(window->window, monitor.bounds, *bar);
            const bool waiting = colour.candidate.has_value();
            if (pixels && pixels->size() >= kEnoughPixels) colour.offer(*dominantColour(*pixels));
            confirm |= !waiting && colour.candidate.has_value();
            if (colour.shown) colours.emplace_back(monitor.handle, readableColour(*colour.shown, light));
            settled.emplace(monitor.handle, colour);
        }
    }
    settled_ = std::move(settled);
    if (confirm) soon();
    else if (following) SetTimer(window_, kTimer, kSlowMs, nullptr);
    if (colours == colours_) return false;
    colours_ = std::move(colours);
    return true;
}
