#pragma once
#include <windows.h>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/config.h"
#include "core/windows_settings.h"

inline constexpr int kKeepSideBarWidth = -1;
inline constexpr int kDefaultSideBarWidth = 0;

struct Layout {
    const wchar_t* name;
    Edge edge;
    Combine combine;
    int sideBarWidth;
    std::optional<DWORD> alignment;
};

inline constexpr Layout kLayouts[] = {
    {L"Slim icons", Edge::left, Combine::always, kDefaultSideBarWidth, {}},
    {L"Side with titles", Edge::left, Combine::never, 170, {}},
    {L"Bottom with labels", Edge::bottom, Combine::never, kKeepSideBarWidth, DWORD{0}},
    {L"Windows standard", Edge::bottom, Combine::always, kDefaultSideBarWidth, DWORD{1}},
};

struct SettingValue {
    WindowsSetting setting;
    DWORD value;
};

struct LayoutChange {
    Config config;
    std::vector<SettingValue> settings;
};

struct LayoutTarget {
    std::wstring_view id;
    bool primary;
    bool onlySecondary;
    Edge mainEdge = Edge::bottom;
    std::vector<std::wstring> secondaries = {};
};

LayoutChange planLayout(const Layout& layout, Config config, const LayoutTarget& target);
LayoutChange reverseOf(const LayoutChange& change, const Config& current, HKEY user = HKEY_CURRENT_USER);
bool isInEffect(const LayoutChange& change, const Config& current, HKEY user = HKEY_CURRENT_USER);
