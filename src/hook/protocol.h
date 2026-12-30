#pragma once
#include <windows.h>

inline constexpr wchar_t kStateName[] = L"Local\\Sashbar.State.16";
inline constexpr wchar_t kApplyMessage[] = L"Sashbar.Apply";
inline constexpr wchar_t kDetachMessage[] = L"Sashbar.Detach";
inline constexpr LRESULT kAttached = 0x7461736B;
inline constexpr LRESULT kWaitingForBars = 0x7461736B + 1;
inline constexpr DWORD kMaxBars = 16;

inline constexpr int kKeepEdge = -1;
inline constexpr int kKeepWidth = 0;
inline constexpr int kKeepHeight = 0;
inline constexpr int kKeepCombine = -1;
inline constexpr int kKeepHiding = -1;
inline constexpr int kKeepAlignment = -1;
inline constexpr int kMaxRadius = 20;
inline constexpr int kMaxBlurAmount = 60;
inline constexpr int kKeepColour = -1;

inline constexpr int kHideSearch = 1;
inline constexpr int kHideTaskView = 2;
inline constexpr int kHideWidgets = 4;

struct BarState {
    wchar_t device[CCHDEVICENAME];
    int edge;
    int width;
    int height;
    int combine;
    int seeThrough;
    int blur;
    int colour;
    int autoHide;
    int floating;
    int radius;
    int fit;
    int alignment;
    int hidden;
    int shown;
    int searchMode;
    int hideStart;
    int gone;
};

inline constexpr DWORD kCompactClock = 1;
inline constexpr DWORD kTighterTray = 2;
inline constexpr DWORD kHideStart = 4;

struct ExtraState {
    DWORD flags;
    wchar_t dateFormat[64];
    wchar_t sideDateFormat[64];
};

struct SharedState {
    DWORD size;
    DWORD appProcessId;
    DWORD barCount;
    DWORD autoHide;
    BarState bars[kMaxBars];
    ExtraState extras;
    int restoreHiding = -1;
};
