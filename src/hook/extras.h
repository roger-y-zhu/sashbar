#pragma once
#include <windows.h>

#include <span>

#include "hook/protocol.h"

struct BarLook {
    HWND bar;
    int seeThrough;
    int sideWidth;
    bool floating = false;
    bool fit = false;
};

void overrideExtras(std::span<const BarLook> bars, const ExtraState& extras);
