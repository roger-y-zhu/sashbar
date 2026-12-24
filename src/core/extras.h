#pragma once
#include <cstddef>
#include <string>
#include <string_view>

inline constexpr size_t kMaxDateFormatLength = 63;

struct Extras {
    bool compactClock = false;
    bool weekday = false;
    bool tighterTray = false;
    bool hideStart = false;
    std::wstring dateFormat;
    bool operator==(const Extras&) const = default;
    bool changesExplorer() const { return *this != Extras{}; }
};

std::wstring clockDateFormat(const Extras& extras, std::wstring_view shortDate);
