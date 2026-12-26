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

std::vector<Strip> reservedStrips(const Config& config, const std::vector<MonitorInfo>& monitors,
                                  const std::vector<TaskbarInfo>& bars, bool windowsHides) {
    std::vector<Strip> strips;
    if (!config.enabled || !windowsHides || mainHiding(config, monitors) == false) return strips;
    for (const auto& monitor : monitors) {
        const auto* const settings = config.find(monitor.id);
        if (monitor.primary || !settings || settings->autoHide != AutoHide::never) continue;
        for (const auto& bar : bars) {
            RECT visible{};
            if (bar.monitor != monitor.handle || !IntersectRect(&visible, &bar.bounds, &monitor.bounds) ||
                !EqualRect(&visible, &bar.bounds)) {
                continue;
            }
            const bool side = bar.edge == Edge::left || bar.edge == Edge::right;
            const LONG thickness = 1 + (side ? bar.bounds.right - bar.bounds.left : bar.bounds.bottom - bar.bounds.top);
            RECT strip = monitor.bounds;
            if (bar.edge == Edge::left) strip.right = strip.left + thickness;
            if (bar.edge == Edge::top) strip.bottom = strip.top + thickness;
            if (bar.edge == Edge::right) strip.left = strip.right - thickness;
            if (bar.edge == Edge::bottom) strip.top = strip.bottom - thickness;
            strips.push_back({monitor.device, bar.edge, strip});
            break;
        }
    }
    return strips;
}

SharedState planState(const Config& config, const std::vector<MonitorInfo>& monitors, const std::vector<TaskbarInfo>& bars,
                      const std::vector<HMONITOR>& maximised, bool standDown, std::wstring_view shortDate,
                      bool onAllDisplays) {
    SharedState next{sizeof(SharedState)};
    const std::optional<bool> mainHides = mainHiding(config, monitors);
    const bool anyHides = std::ranges::any_of(monitors, [&](const auto& monitor) {
        const auto* const settings = config.find(monitor.id);
        return settings && settings->autoHide ? *settings->autoHide == AutoHide::always : mainHides.value_or(false);
    });
    next.autoHide = config.enabled && anyHides;
    const Extras& extras = config.extras;
    if (config.enabled) {
        next.extras.flags = (extras.compactClock ? kCompactClock : 0) | (extras.tighterTray ? kTighterTray : 0) |
                            (extras.hideStart ? kHideStart : 0);
        Extras wide = extras;
        wide.compactClock = false;
        wcsncpy_s(next.extras.dateFormat, clockDateFormat(wide, shortDate).c_str(), _TRUNCATE);
        wcsncpy_s(next.extras.sideDateFormat, clockDateFormat(extras, shortDate).c_str(), _TRUNCATE);
    }
    Edge mainEdge = Edge::bottom;
    for (const auto& monitor : monitors) {
        for (const auto& bar : bars) {
            if (monitor.primary && bar.monitor == monitor.handle) mainEdge = bar.edge;
        }
    }
    for (const auto& monitor : monitors) {
        const auto* settings = config.find(monitor.id);
        const int edge = settings && settings->edge && !monitor.primary ? static_cast<int>(*settings->edge) : kKeepEdge;
        const int width = settings && settings->sideBarWidth ? *settings->sideBarWidth : kKeepWidth;
        const int combine = settings && settings->combine && !monitor.primary ? static_cast<int>(*settings->combine) : kKeepCombine;
        int hiding = kKeepHiding;
        if (!monitor.primary && settings && settings->autoHide) {
            const bool hides = *settings->autoHide == AutoHide::always;
            if (mainHides != hides) hiding = hides ? 1 : 0;
        }
        int alignment = kKeepAlignment;
        if (!monitor.primary && settings && settings->alignment) {
            const Edge drawn = settings->edge.value_or(mainEdge);
            if (drawn == Edge::top || drawn == Edge::bottom) alignment = static_cast<int>(*settings->alignment);
        }
        const int hidden = !settings ? 0
                                     : (settings->hideSearch ? kHideSearch : 0) |
                                           (settings->hideTaskView ? kHideTaskView : 0) |
                                           (settings->hideWidgets ? kHideWidgets : 0);
        const bool hasBar = std::ranges::any_of(bars, [&](const auto& bar) { return bar.monitor == monitor.handle; });
        const bool changesBar = edge != kKeepEdge || width != kKeepWidth || combine != kKeepCombine || hiding != kKeepHiding ||
                                alignment != kKeepAlignment ||
                                ((extras.changesExplorer() || (settings && (settings->seeThrough || settings->floating || settings->fit)) || hidden) &&
                                 hasBar);
        const bool barExpected = hasBar || monitor.primary || onAllDisplays;
        if (!config.enabled || !changesBar || !barExpected || next.barCount == kMaxBars) continue;
        BarState& bar = next.bars[next.barCount++];
        wcsncpy_s(bar.device, monitor.device.c_str(), _TRUNCATE);
        bar.edge = edge;
        bar.width = width;
        bar.combine = combine;
        const bool isMaximised = std::ranges::find(maximised, monitor.handle) != maximised.end();
        bar.seeThrough = seeThroughFor(settings, isMaximised, standDown);
        bar.autoHide = hiding;
        bar.floating = settings && settings->floating;
        bar.fit = settings && settings->fit && !isMaximised;
        bar.alignment = alignment;
        bar.hidden = hidden;
    }
    return next;
}
