#pragma once
#include <windows.h>

#include <optional>
#include <string_view>

#include "core/config.h"

class CrashGuard {
public:
    static constexpr ULONGLONG kWindowMs = 60'000;
    void attached(ULONGLONG now) { attachedAt_ = now; }
    bool explorerExited(ULONGLONG now);

private:
    std::optional<ULONGLONG> attachedAt_;
    int quickExits_ = 0;
};

class MoveCheck {
public:
    static constexpr int kMisses = 2;
    bool observe(DWORD requested, std::optional<Edge> actual);
    void restart() { misses_ = 0; }
    bool ignored() const { return ignored_; }

private:
    int misses_ = 0;
    bool ignored_ = false;
};

inline constexpr int kWindowsSideTrayWidth = 160;

int iconSizeFor(int barHeight);
int trayColumns(int barWidth, int icons);
int networkColumns(int barWidth, int icons, bool percentage = false);
double stackedButtonHeight(double rowHeights, int rows);
double clockFontSize(int barWidth, double preferred, std::wstring_view text);
