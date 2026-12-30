#pragma once
#include <windows.h>

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/config.h"
#include "core/monitors.h"
#include "core/windows_settings.h"
#include "hook/protocol.h"

bool taskbarHidden(const Config& config, const std::vector<MonitorInfo>& monitors, const MonitorInfo& monitor,
                   bool onAllDisplays = true);
bool canHideTaskbar(const Config& config, const std::vector<MonitorInfo>& monitors, const MonitorInfo& monitor,
                    bool onAllDisplays = true);
std::optional<bool> mainHiding(const Config& config, const std::vector<MonitorInfo>& monitors,
                               const std::vector<HMONITOR>& maximised = {}, bool onAllDisplays = true);
bool mainHidingIsTemporary(const Config& config, const std::vector<MonitorInfo>& monitors, bool onAllDisplays = true);

struct Strip {
    std::wstring device;
    Edge edge = Edge::bottom;
    RECT bounds{};
};

std::vector<Strip> reservedStrips(const Config& config, const std::vector<MonitorInfo>& monitors,
                                  const std::vector<TaskbarInfo>& bars, bool windowsHides,
                                  const std::vector<HMONITOR>& maximised = {}, bool onAllDisplays = true);

using WindowColour = std::pair<HMONITOR, unsigned>;

SharedState planState(const Config& config, const std::vector<MonitorInfo>& monitors, const std::vector<TaskbarInfo>& bars,
                      const std::vector<HMONITOR>& maximised, bool standDown, std::wstring_view shortDate,
                      bool onAllDisplays = true,
                      const std::vector<HMONITOR>& hidingMaximised = {},
                      std::optional<unsigned> accent = std::nullopt,
                      const std::vector<WindowColour>& windowColours = {},
                      const WindowsButtons& buttons = {});
