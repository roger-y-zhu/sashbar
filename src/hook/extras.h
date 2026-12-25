#pragma once
#include <windows.h>

#include <span>

#include "hook/protocol.h"

struct BarLook {
    HWND bar;
    int seeThrough;
    int sideWidth;
};

inline constexpr DWORD kFloatBackground = 1;
inline constexpr DWORD kFloatContent = 2;
inline constexpr DWORD kFloatShape = 4;

struct FloatTest {
    DWORD mode;
    DWORD gap;
    DWORD radius;
};

void overrideExtras(std::span<const BarLook> bars, const ExtraState& extras, const FloatTest& floating);
