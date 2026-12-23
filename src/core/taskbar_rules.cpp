#include "core/taskbar_rules.h"

#include "core/monitors.h"

void applySideBarWidth(WINDOWPOS& position, const RECT& monitor, int width) {
    const RECT bar{position.x, position.y, position.x + position.cx, position.y + position.cy};
    if (position.cy <= position.cx) return;
    if (edgeOf(bar, monitor) == Edge::right) position.x += position.cx - width;
    position.cx = width;
}

bool CrashGuard::explorerExited(ULONGLONG now) {
    const bool quick = attachedAt_ && now - *attachedAt_ < kWindowMs;
    attachedAt_.reset();
    quickExits_ = quick ? quickExits_ + 1 : 0;
    return quickExits_ < 2;
}
