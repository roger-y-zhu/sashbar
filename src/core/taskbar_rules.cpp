#include "core/taskbar_rules.h"

#include <algorithm>
#include <cmath>

namespace {

constexpr int kTrayCellWidth = 32;
constexpr int kNetworkCellWidth = 24;
constexpr int kPercentageCellWidth = 56;
constexpr double kStackedRowSpacing = 4;
constexpr double kWindowsClockButtonHeight = 44;
constexpr int kMostTrayColumns = 3;
constexpr int kClockPadding = 8;
constexpr double kClockCharacterWidth = 6.3;
constexpr double kClockTextSize = 12;
constexpr double kSmallestClockSize = 7;
constexpr double kClockSizeStepsPerPoint = 2;

}

int iconSizeFor(int barHeight) {
    constexpr int kWindowsHeight = 48;
    constexpr int kWindowsIcon = 24;
    constexpr int kLargestThatFits = 32;
    if (barHeight <= kWindowsHeight) return 0;
    return std::min(kLargestThatFits, kWindowsIcon + (barHeight - kWindowsHeight) / 2);
}

int trayColumns(int barWidth, int icons) {
    return std::clamp(barWidth / kTrayCellWidth, 1, std::clamp(icons, 1, kMostTrayColumns));
}

int networkColumns(int barWidth, int icons, bool percentage) {
    return std::clamp(barWidth / (percentage ? kPercentageCellWidth : kNetworkCellWidth), 1, std::max(icons, 1));
}

double stackedButtonHeight(double rowHeights, int rows) {
    return std::max(kWindowsClockButtonHeight, std::ceil(rowHeights + kStackedRowSpacing * (rows + 1)));
}

double clockFontSize(int barWidth, double preferred, std::wstring_view text) {
    size_t longest = 1;
    for (size_t word = 0; const wchar_t character : text) {
        word = character == L' ' ? 0 : word + 1;
        longest = std::max(longest, word);
    }
    const double fitting = kClockTextSize * (barWidth - kClockPadding) / (kClockCharacterWidth * static_cast<double>(longest));
    const double stepped = std::floor(fitting * kClockSizeStepsPerPoint) / kClockSizeStepsPerPoint;
    return std::clamp(stepped, kSmallestClockSize, preferred);
}

bool CrashGuard::explorerExited(ULONGLONG now) {
    if (!attachedAt_) return quickExits_ < 2;
    const bool quick = now - *attachedAt_ < kWindowMs;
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
