#pragma once
#include <windows.h>

#include <algorithm>
#include <optional>

struct Confined {
    POINT at;
    RECT part;
};

inline std::optional<Confined> confine(const RECT& wanted, const RECT& monitor) {
    RECT part{};
    if (!IntersectRect(&part, &wanted, &monitor) || EqualRect(&part, &wanted)) return std::nullopt;
    const POINT at{(std::max)(monitor.left, (std::min)(wanted.left, monitor.right - (wanted.right - wanted.left))),
                   (std::max)(monitor.top, (std::min)(wanted.top, monitor.bottom - (wanted.bottom - wanted.top)))};
    OffsetRect(&part, -at.x, -at.y);
    return Confined{at, part};
}

inline RECT rectAfter(const RECT& now, const WINDOWPOS& change) {
    const LONG left = (change.flags & SWP_NOMOVE) ? now.left : change.x;
    const LONG top = (change.flags & SWP_NOMOVE) ? now.top : change.y;
    const LONG width = (change.flags & SWP_NOSIZE) ? now.right - now.left : change.cx;
    const LONG height = (change.flags & SWP_NOSIZE) ? now.bottom - now.top : change.cy;
    return {left, top, left + width, top + height};
}
