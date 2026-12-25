#pragma once
#include <windows.h>

#include <string>
#include <string_view>
#include <vector>

#include "core/config.h"

struct MonitorInfo {
    std::wstring id;
    std::wstring name;
    std::wstring device;
    HMONITOR handle{};
    RECT bounds{};
    UINT dpi = 96;
    bool primary = false;
};

struct TaskbarInfo {
    HWND window{};
    HMONITOR monitor{};
    RECT bounds{};
    Edge edge = Edge::bottom;
};

std::vector<MonitorInfo> listMonitors();
std::vector<TaskbarInfo> listTaskbars();
bool showsHiding(bool chosen, bool windowsHides, const std::vector<TaskbarInfo>& bars);
HMONITOR monitorOfTaskbar(HWND bar);
std::vector<std::wstring> displayIds(const std::vector<MonitorInfo>& monitors);

std::wstring monitorIdFromPath(std::wstring_view devicePath);
Edge edgeOf(const RECT& bar, const RECT& monitor);
const wchar_t* placeBeside(const RECT& monitor, const RECT& mainMonitor);
