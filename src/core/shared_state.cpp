#include "core/shared_state.h"

#include <algorithm>
#include <cwchar>

#include "core/extras.h"

static_assert(kMaxCornerRadius == kMaxRadius);
static_assert(kMaxBlur == kMaxBlurAmount);

namespace {

bool contains(const std::vector<HMONITOR>& monitors, HMONITOR wanted) {
    return std::ranges::find(monitors, wanted) != monitors.end();
}

bool keepsBar(const Config& config, const MonitorInfo& monitor, bool onAllDisplays) {
    const auto* const settings = config.find(monitor.id);
    return (monitor.primary || onAllDisplays) && !(settings && settings->hideTaskbar);
}

bool mainHidden(const Config& config, const std::vector<MonitorInfo>& monitors, bool onAllDisplays) {
    return std::ranges::any_of(monitors, [&](const auto& monitor) {
        return monitor.primary && taskbarHidden(config, monitors, monitor, onAllDisplays);
    });
}

bool mainWaitsForMaximised(const Config& config, const std::vector<MonitorInfo>& monitors) {
    return std::ranges::any_of(monitors, [&](const auto& monitor) {
        const auto* const settings = config.find(monitor.id);
        return monitor.primary && settings && settings->autoHide == AutoHide::maximised;
    });
}

std::optional<bool> chosenHiding(const Config& config, const MonitorInfo& monitor, const std::vector<HMONITOR>& maximised) {
    const auto* const settings = config.find(monitor.id);
    if (settings && settings->autoHide) {
        return *settings->autoHide == AutoHide::always ||
               (*settings->autoHide == AutoHide::maximised && contains(maximised, monitor.handle));
    }
    return monitor.primary && config.autoHide ? std::optional(true) : std::nullopt;
}

std::optional<bool> barHiding(const Config& config, const std::vector<MonitorInfo>& monitors, const MonitorInfo& monitor,
                              const std::vector<HMONITOR>& maximised, bool onAllDisplays) {
    if (taskbarHidden(config, monitors, monitor, onAllDisplays)) return true;
    const std::optional<bool> chosen = chosenHiding(config, monitor, maximised);
    if (chosen || monitor.primary) return chosen;
    if (mainWaitsForMaximised(config, monitors)) return contains(maximised, monitor.handle);
    if (mainHidden(config, monitors, onAllDisplays)) return config.autoHide;
    return std::nullopt;
}

}

bool taskbarHidden(const Config& config, const std::vector<MonitorInfo>& monitors, const MonitorInfo& monitor,
                   bool onAllDisplays) {
    const auto* const settings = config.find(monitor.id);
    if (!config.enabled || !settings || !settings->hideTaskbar) return false;
    return !monitor.primary || std::ranges::any_of(monitors, [&](const auto& other) {
        return !other.primary && keepsBar(config, other, onAllDisplays);
    });
}

bool canHideTaskbar(const Config& config, const std::vector<MonitorInfo>& monitors, const MonitorInfo& monitor,
                    bool onAllDisplays) {
    return std::ranges::any_of(monitors, [&](const auto& other) {
        return other.id != monitor.id && keepsBar(config, other, onAllDisplays);
    });
}

std::optional<bool> mainHiding(const Config& config, const std::vector<MonitorInfo>& monitors,
                               const std::vector<HMONITOR>& maximised, bool onAllDisplays) {
    for (const auto& monitor : monitors) {
        if (monitor.primary) return barHiding(config, monitors, monitor, maximised, onAllDisplays);
    }
    return config.autoHide ? std::optional(true) : std::nullopt;
}

bool mainHidingIsTemporary(const Config& config, const std::vector<MonitorInfo>& monitors, bool onAllDisplays) {
    if (!config.enabled) return false;
    return std::ranges::any_of(monitors, [&](const auto& monitor) {
        const auto* const settings = config.find(monitor.id);
        return monitor.primary && (taskbarHidden(config, monitors, monitor, onAllDisplays) ||
                                   (settings && settings->autoHide == AutoHide::maximised));
    });
}

std::vector<Strip> reservedStrips(const Config& config, const std::vector<MonitorInfo>& monitors,
                                  const std::vector<TaskbarInfo>& bars, bool windowsHides,
                                  const std::vector<HMONITOR>& maximised, bool onAllDisplays) {
    std::vector<Strip> strips;
    if (!config.enabled || !windowsHides || mainHiding(config, monitors, maximised, onAllDisplays) == false) return strips;
    for (const auto& monitor : monitors) {
        if (monitor.primary || barHiding(config, monitors, monitor, maximised, onAllDisplays) != false) continue;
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
                      bool onAllDisplays, const std::vector<HMONITOR>& hidingMaximised,
                      std::optional<unsigned> accent, const std::vector<WindowColour>& windowColours,
                      const WindowsButtons& buttons) {
    SharedState next{sizeof(SharedState)};
    next.restoreHiding = kKeepHiding;
    const std::optional<bool> mainHides = mainHiding(config, monitors, hidingMaximised, onAllDisplays);
    const bool canHide = std::ranges::any_of(monitors, [&](const auto& monitor) {
        const auto* const settings = config.find(monitor.id);
        if (taskbarHidden(config, monitors, monitor, onAllDisplays)) return true;
        if (settings && settings->autoHide) return *settings->autoHide != AutoHide::never;
        if (monitor.primary) return config.autoHide;
        return mainWaitsForMaximised(config, monitors) || mainHides.value_or(false);
    });
    next.autoHide = config.enabled && canHide;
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
        if (!monitor.primary) continue;
        for (const auto& bar : bars) {
            if (bar.monitor == monitor.handle) mainEdge = bar.edge;
        }
    }
    for (const auto& monitor : monitors) {
        const auto* settings = config.find(monitor.id);
        const int edge = settings && settings->edge && !monitor.primary ? static_cast<int>(*settings->edge) : kKeepEdge;
        const int width = settings && settings->sideBarWidth ? *settings->sideBarWidth : kKeepWidth;
        const Edge drawn = settings && settings->edge && !monitor.primary ? *settings->edge : mainEdge;
        const bool flat = drawn == Edge::top || drawn == Edge::bottom;
        const int height = flat && settings && settings->barHeight ? *settings->barHeight : kKeepHeight;
        const int combine = settings && settings->combine && !monitor.primary ? static_cast<int>(*settings->combine) : kKeepCombine;
        int hiding = kKeepHiding;
        if (!monitor.primary) {
            const std::optional<bool> own = barHiding(config, monitors, monitor, hidingMaximised, onAllDisplays);
            if (own && own != mainHides) hiding = *own ? 1 : 0;
        }
        const bool gone = taskbarHidden(config, monitors, monitor, onAllDisplays);
        int alignment = kKeepAlignment;
        if (!monitor.primary && settings && settings->alignment) alignment = static_cast<int>(*settings->alignment);
        int hidden = 0;
        int shown = 0;
        const auto button = [&](std::optional<bool> own, bool hiddenByWindows, int flag) {
            if (!own) return;
            if (*own) hidden |= flag;
            else if (hiddenByWindows) shown |= flag;
        };
        if (settings) {
            button(settings->hideSearch, buttons.searchHidden, kHideSearch);
            button(settings->hideTaskView, buttons.taskViewHidden, kHideTaskView);
            button(settings->hideWidgets, buttons.widgetsHidden, kHideWidgets);
        }
        const bool hideStart = settings && settings->hideStart ? *settings->hideStart : extras.hideStart;
        const bool hasBar = std::ranges::any_of(bars, [&](const auto& bar) { return bar.monitor == monitor.handle; });
        const bool changesBar = edge != kKeepEdge || width != kKeepWidth || height != kKeepHeight || combine != kKeepCombine || hiding != kKeepHiding ||
                                alignment != kKeepAlignment ||
                                (gone && hasBar) ||
                                ((extras.changesExplorer() || (settings && (settings->seeThrough || settings->colour || settings->matchWindow || settings->floating || settings->fit)) || hidden || shown || hideStart) &&
                                 hasBar);
        const bool barExpected = hasBar || monitor.primary || onAllDisplays;
        if (!config.enabled || !changesBar || !barExpected || next.barCount == kMaxBars) continue;
        BarState& bar = next.bars[next.barCount++];
        wcsncpy_s(bar.device, monitor.device.c_str(), _TRUNCATE);
        bar.edge = edge;
        bar.width = width;
        bar.height = height;
        bar.combine = combine;
        const bool isMaximised = std::ranges::find(maximised, monitor.handle) != maximised.end();
        bar.seeThrough = seeThroughFor(settings, isMaximised, standDown);
        bar.blur = bar.seeThrough ? settings->blur : 0;
        std::optional<unsigned> colour = settings && !standDown ? settings->colour : std::nullopt;
        if (colour == kAccentColour) colour = accent;
        if (settings && settings->matchWindow && !standDown) {
            const auto match = std::ranges::find(windowColours, monitor.handle, &WindowColour::first);
            if (match != windowColours.end()) colour = match->second;
        }
        bar.colour = colour ? static_cast<int>(*colour) : kKeepColour;
        bar.autoHide = hiding;
        bar.floating = settings && settings->floating && !(settings->squareWhenMaximised && isMaximised);
        bar.radius = bar.floating ? settings->cornerRadius : 0;
        bar.fit = settings && settings->fit && !isMaximised;
        bar.alignment = alignment;
        bar.hidden = hidden;
        bar.shown = shown;
        bar.searchMode = buttons.searchMode;
        bar.hideStart = hideStart;
        bar.gone = gone;
    }
    return next;
}
