#include "core/taskbar_rules.h"

bool CrashGuard::explorerExited(ULONGLONG now) {
    const bool quick = attachedAt_ && now - *attachedAt_ < kWindowMs;
    attachedAt_.reset();
    quickExits_ = quick ? quickExits_ + 1 : 0;
    return quickExits_ < 2;
}

bool MoveCheck::observe(DWORD requested, std::optional<Edge> actual) {
    if (!actual) return false;
    if (*actual != Edge::bottom) ignored_ = false;
    if (*actual != Edge::bottom || requested == static_cast<DWORD>(Edge::bottom)) {
        misses_ = 0;
        return false;
    }
    if (++misses_ < kMisses) return true;
    ignored_ = true;
    return false;
}
