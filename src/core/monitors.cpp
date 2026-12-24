#include "core/monitors.h"

#include <shellscalingapi.h>

#include <algorithm>
#include <stdexcept>

#pragma comment(lib, "shcore")

namespace {

struct Target {
    std::wstring device, path, name;
};

std::vector<Target> activeTargets() {
    std::vector<DISPLAYCONFIG_PATH_INFO> paths;
    std::vector<DISPLAYCONFIG_MODE_INFO> modes;
    LONG result = ERROR_INSUFFICIENT_BUFFER;
    for (int attempt = 0; attempt < 5 && result == ERROR_INSUFFICIENT_BUFFER; ++attempt) {
        UINT32 pathCount = 0, modeCount = 0;
        result = GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &pathCount, &modeCount);
        if (result != ERROR_SUCCESS) break;
        paths.resize(pathCount);
        modes.resize(modeCount);
        result = QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &pathCount, paths.data(), &modeCount, modes.data(), nullptr);
        paths.resize(pathCount);
    }
    if (result != ERROR_SUCCESS) {
        throw std::runtime_error("cannot read the display configuration (Windows error " + std::to_string(result) + ")");
    }

    std::vector<Target> targets;
    for (const auto& path : paths) {
        DISPLAYCONFIG_SOURCE_DEVICE_NAME source{};
        source.header = {DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME, sizeof(source), path.sourceInfo.adapterId,
                         path.sourceInfo.id};
        DISPLAYCONFIG_TARGET_DEVICE_NAME target{};
        target.header = {DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME, sizeof(target), path.targetInfo.adapterId,
                         path.targetInfo.id};
        if (DisplayConfigGetDeviceInfo(&source.header) == ERROR_SUCCESS &&
            DisplayConfigGetDeviceInfo(&target.header) == ERROR_SUCCESS) {
            targets.push_back({source.viewGdiDeviceName, target.monitorDevicePath, target.monitorFriendlyDeviceName});
        }
    }
    return targets;
}

}

std::wstring monitorIdFromPath(std::wstring_view devicePath) {
    const auto first = devicePath.find(L'#');
    const auto last = devicePath.rfind(L'#');
    if (first == std::wstring_view::npos || last == first) return std::wstring(devicePath);
    return std::wstring(devicePath.substr(first + 1, last - first - 1));
}

Edge edgeOf(const RECT& bar, const RECT& monitor) {
    const bool vertical = bar.bottom - bar.top > bar.right - bar.left;
    const LONG barCentre = vertical ? bar.left + bar.right : bar.top + bar.bottom;
    const LONG monitorCentre = vertical ? monitor.left + monitor.right : monitor.top + monitor.bottom;
    if (vertical) return barCentre < monitorCentre ? Edge::left : Edge::right;
    return barCentre < monitorCentre ? Edge::top : Edge::bottom;
}

std::vector<MonitorInfo> listMonitors() {
    const auto targets = activeTargets();
    std::vector<MonitorInfo> monitors;
    EnumDisplayMonitors(
        nullptr, nullptr,
        [](HMONITOR handle, HDC, LPRECT, LPARAM param) -> BOOL {
            MONITORINFOEXW info{};
            info.cbSize = sizeof(info);
            if (GetMonitorInfoW(handle, &info)) {
                MonitorInfo monitor;
                monitor.device = info.szDevice;
                monitor.handle = handle;
                monitor.bounds = info.rcMonitor;
                monitor.primary = (info.dwFlags & MONITORINFOF_PRIMARY) != 0;
                UINT dpiY = 0;
                GetDpiForMonitor(handle, MDT_EFFECTIVE_DPI, &monitor.dpi, &dpiY);
                reinterpret_cast<std::vector<MonitorInfo>*>(param)->push_back(std::move(monitor));
            }
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&monitors));

    for (auto& monitor : monitors) {
        for (const auto& target : targets) {
            if (target.device == monitor.device) {
                monitor.id = monitorIdFromPath(target.path);
                monitor.name = target.name;
                break;
            }
        }
    }
    return monitors;
}

std::vector<std::wstring> displayIds(const std::vector<MonitorInfo>& monitors) {
    std::vector<std::wstring> ids;
    for (const auto& monitor : monitors) {
        if (monitor.id.empty()) return {};
        ids.push_back(monitor.id);
    }
    std::ranges::sort(ids);
    ids.erase(std::ranges::unique(ids).begin(), ids.end());
    return ids;
}

HMONITOR monitorOfTaskbar(HWND bar) {
    const auto monitor = static_cast<HMONITOR>(GetPropW(bar, L"TaskbarMonitor"));
    MONITORINFO info{sizeof(info)};
    return monitor && GetMonitorInfoW(monitor, &info) ? monitor : MonitorFromWindow(bar, MONITOR_DEFAULTTONEAREST);
}

std::vector<TaskbarInfo> listTaskbars() {
    std::vector<TaskbarInfo> bars;
    for (const wchar_t* className : {L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd"}) {
        for (HWND window = nullptr; (window = FindWindowExW(nullptr, window, className, nullptr)) != nullptr;) {
            TaskbarInfo bar;
            bar.window = window;
            bar.monitor = monitorOfTaskbar(window);
            MONITORINFO monitor{sizeof(monitor)};
            if (!GetWindowRect(window, &bar.bounds) || !GetMonitorInfoW(bar.monitor, &monitor)) continue;
            bar.edge = edgeOf(bar.bounds, monitor.rcMonitor);
            bars.push_back(bar);
        }
    }
    return bars;
}

bool showsHiding(bool chosen, bool windowsHides, const std::vector<TaskbarInfo>& bars) {
    return chosen || (windowsHides && std::ranges::all_of(bars, [](const auto& bar) { return bar.edge == Edge::bottom; }));
}

const wchar_t* placeBeside(const RECT& monitor, const RECT& mainMonitor) {
    if (monitor.right <= mainMonitor.left) return L"left of the main display";
    if (monitor.left >= mainMonitor.right) return L"right of the main display";
    return monitor.bottom <= mainMonitor.top ? L"above the main display" : L"below the main display";
}
