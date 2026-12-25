#include "core/shared_state.h"

#include <algorithm>
#include <cwchar>

#include "core/extras.h"

std::optional<bool> mainHiding(const Config& config, const std::vector<MonitorInfo>& monitors) {
    for (const auto& monitor : monitors) {
        const auto* const settings = config.find(monitor.id);
        if (monitor.primary && settings && settings->autoHide) return *settings->autoHide == AutoHide::always;
    }
    return config.autoHide ? std::optional(true) : std::nullopt;
}

SharedState planState(const Config& config, const std::vector<MonitorInfo>& monitors, const std::vector<TaskbarInfo>& bars,
                      const std::vector<HMONITOR>& maximised, bool standDown, std::wstring_view shortDate,
                      bool onAllDisplays) {
    SharedState next{sizeof(SharedState)};
    const bool anyHides = std::ranges::any_of(monitors, [&](const auto& monitor) {
        const auto* const settings = config.find(monitor.id);
        return settings && settings->autoHide ? *settings->autoHide == AutoHide::always : config.autoHide;
    });
    next.autoHide = config.enabled && anyHides;
    const bool mainChosen = std::ranges::any_of(monitors, [&](const auto& monitor) {
        const auto* const settings = config.find(monitor.id);
        return monitor.primary && settings && settings->autoHide;
    });
    const Extras& extras = config.extras;
    if (config.enabled) {
        next.extras.flags = (extras.compactClock ? kCompactClock : 0) | (extras.tighterTray ? kTighterTray : 0) |
                            (extras.hideStart ? kHideStart : 0);
        Extras wide = extras;
        wide.compactClock = false;
        wcsncpy_s(next.extras.dateFormat, clockDateFormat(wide, shortDate).c_str(), _TRUNCATE);
        wcsncpy_s(next.extras.sideDateFormat, clockDateFormat(extras, shortDate).c_str(), _TRUNCATE);
    }
    for (const auto& monitor : monitors) {
        const auto* settings = config.find(monitor.id);
        const int edge = settings && settings->edge && !monitor.primary ? static_cast<int>(*settings->edge) : kKeepEdge;
        const int width = settings && settings->sideBarWidth ? *settings->sideBarWidth : kKeepWidth;
        const int combine = settings && settings->combine && !monitor.primary ? static_cast<int>(*settings->combine) : kKeepCombine;
        const bool hidingChosen = !monitor.primary && (mainChosen || (settings && settings->autoHide));
        const int hiding = !hidingChosen ? kKeepHiding
                           : (settings && settings->autoHide ? *settings->autoHide == AutoHide::always : config.autoHide) ? 1
                           : 0;
        const bool hasBar = std::ranges::any_of(bars, [&](const auto& bar) { return bar.monitor == monitor.handle; });
        const bool changesBar = edge != kKeepEdge || width != kKeepWidth || combine != kKeepCombine || hiding != kKeepHiding ||
                                ((extras.changesExplorer() || (settings && settings->seeThrough)) && hasBar);
        const bool barExpected = hasBar || monitor.primary || onAllDisplays;
        if (!config.enabled || !changesBar || !barExpected || next.barCount == kMaxBars) continue;
        BarState& bar = next.bars[next.barCount++];
        wcsncpy_s(bar.device, monitor.device.c_str(), _TRUNCATE);
        bar.edge = edge;
        bar.width = width;
        bar.combine = combine;
        bar.seeThrough = seeThroughFor(settings, std::ranges::find(maximised, monitor.handle) != maximised.end(),
                                       standDown);
        bar.autoHide = hiding;
    }
    return next;
}
