#pragma once
#include <windows.h>

inline constexpr wchar_t kStateName[] = L"Local\\TaskbarHook.State";
inline constexpr wchar_t kApplyMessage[] = L"TaskbarHook.Apply";
inline constexpr wchar_t kDetachMessage[] = L"TaskbarHook.Detach";
inline constexpr LRESULT kAttached = 0x7461736B;
inline constexpr DWORD kMaxBars = 16;

struct BarState {
    wchar_t device[CCHDEVICENAME];
    int width;
};

struct SharedState {
    DWORD size;
    DWORD appProcessId;
    DWORD barCount;
    BarState bars[kMaxBars];
};
