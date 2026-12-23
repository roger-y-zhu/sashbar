#include "core/taskbar_rules.h"

bool CrashGuard::explorerExited(ULONGLONG now) {
    const bool quick = attachedAt_ && now - *attachedAt_ < kWindowMs;
    attachedAt_.reset();
    quickExits_ = quick ? quickExits_ + 1 : 0;
    return quickExits_ < 2;
}
