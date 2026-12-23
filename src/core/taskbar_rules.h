#pragma once
#include <windows.h>

#include <optional>

class CrashGuard {
public:
    static constexpr ULONGLONG kWindowMs = 60'000;
    void attached(ULONGLONG now) { attachedAt_ = now; }
    bool explorerExited(ULONGLONG now);

private:
    std::optional<ULONGLONG> attachedAt_;
    int quickExits_ = 0;
};
