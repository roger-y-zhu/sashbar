#pragma once
#include <windows.h>

inline RECT partOnMonitor(const RECT& window, const RECT& monitor) {
    RECT part{};
    if (!IntersectRect(&part, &window, &monitor)) return {0, 0, window.right - window.left, window.bottom - window.top};
    OffsetRect(&part, -window.left, -window.top);
    return part;
}

inline RECT partOnMonitorThroughMove(const RECT& from, const RECT& to, const RECT& monitor) {
    const RECT before = partOnMonitor(from, monitor);
    const RECT after = partOnMonitor(to, monitor);
    RECT both{};
    IntersectRect(&both, &before, &after);
    return both;
}

inline RECT rectAfter(const RECT& now, const WINDOWPOS& change) {
    const LONG left = (change.flags & SWP_NOMOVE) ? now.left : change.x;
    const LONG top = (change.flags & SWP_NOMOVE) ? now.top : change.y;
    const LONG width = (change.flags & SWP_NOSIZE) ? now.right - now.left : change.cx;
    const LONG height = (change.flags & SWP_NOSIZE) ? now.bottom - now.top : change.cy;
    return {left, top, left + width, top + height};
}
