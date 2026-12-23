#pragma once
#include <windows.h>

#include <optional>

#include "core/config.h"

void applySideBarWidth(WINDOWPOS& position, const RECT& monitor, int width);

class CrashGuard {
public:
    static constexpr ULONGLONG kWindowMs = 60'000;
    void attached(ULONGLONG now) { attachedAt_ = now; }
    bool explorerExited(ULONGLONG now);

private:
    std::optional<ULONGLONG> attachedAt_;
    int quickExits_ = 0;
};
