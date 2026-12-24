#include "core/layouts.h"

#include <algorithm>

LayoutChange planLayout(const Layout& layout, Config config, const LayoutTarget& target) {
    LayoutChange change;
    config.enabled = true;

    auto entry = std::ranges::find(config.monitors, target.id, &MonitorConfig::id);
    if (entry == config.monitors.end()) {
        entry = config.monitors.insert(entry, MonitorConfig{std::wstring(target.id)});
    }
    const auto combining = static_cast<DWORD>(layout.combine);
    if (target.primary) {
        change.settings.push_back({kMainPosition, static_cast<DWORD>(layout.edge)});
        change.settings.push_back({kMainCombining, combining});
        if (layout.alignment) change.settings.push_back({kAlignment, *layout.alignment});
    } else {
        entry->edge = layout.edge;
        if (target.onlySecondary) {
            change.settings.push_back({kOtherCombining, combining});
            entry->combine.reset();
        } else {
            entry->combine = layout.combine;
        }
    }
    if (layout.sideBarWidth == kDefaultSideBarWidth) entry->sideBarWidth.reset();
    else if (layout.sideBarWidth != kKeepSideBarWidth) entry->sideBarWidth = layout.sideBarWidth;
    if (!entry->edge && !entry->sideBarWidth && !entry->combine) config.monitors.erase(entry);

    change.config = std::move(config);
    return change;
}

LayoutChange reverseOf(const LayoutChange& change, const Config& current, HKEY user) {
    LayoutChange reverse{current, {}};
    for (const auto& [setting, value] : change.settings) {
        reverse.settings.push_back({setting, readSetting(setting, user)});
    }
    return reverse;
}

bool isInEffect(const LayoutChange& change, const Config& current, HKEY user) {
    return change.config == current && std::ranges::all_of(change.settings, [user](const SettingValue& wanted) {
               return readSetting(wanted.setting, user) == wanted.value;
           });
}
