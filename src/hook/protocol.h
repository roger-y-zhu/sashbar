#pragma once
#include <windows.h>

inline constexpr wchar_t kStateName[] = L"Local\\Sashbar.State";
inline constexpr wchar_t kApplyMessage[] = L"Sashbar.Apply";
inline constexpr wchar_t kDetachMessage[] = L"Sashbar.Detach";
inline constexpr LRESULT kAttached = 0x7461736B;
inline constexpr LRESULT kWaitingForBars = 0x7461736B + 1;
inline constexpr DWORD kMaxBars = 16;

inline constexpr int kKeepEdge = -1;
inline constexpr int kKeepWidth = 0;

struct BarState {
    wchar_t device[CCHDEVICENAME];
    int edge;
    int width;
};

struct SharedState {
    DWORD size;
    DWORD appProcessId;
    DWORD barCount;
    DWORD autoHide;
    BarState bars[kMaxBars];
};
