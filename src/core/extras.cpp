#include "core/extras.h"

std::wstring clockDateFormat(const Extras& extras, std::wstring_view shortDate) {
    if (!extras.dateFormat.empty()) return extras.dateFormat;
    if (extras.compactClock) return extras.weekday ? L"ddd d" : L"d MMM";
    if (extras.weekday) return L"ddd " + std::wstring(shortDate);
    return {};
}
