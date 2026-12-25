#pragma once
#include <windows.h>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/config.h"
#include "core/monitors.h"
#include "hook/protocol.h"

std::optional<bool> mainHiding(const Config& config, const std::vector<MonitorInfo>& monitors);

struct Strip {
    std::wstring device;
    Edge edge = Edge::bottom;
    RECT bounds{};
};

std::vector<Strip> reservedStrips(const Config& config, const std::vector<MonitorInfo>& monitors,
                                  const std::vector<TaskbarInfo>& bars, bool windowsHides);

SharedState planState(const Config& config, const std::vector<MonitorInfo>& monitors, const std::vector<TaskbarInfo>& bars,
                      const std::vector<HMONITOR>& maximised, bool standDown, std::wstring_view shortDate,
                      bool onAllDisplays = true);
