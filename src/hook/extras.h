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
    int alignment = kKeepAlignment;
    int radius = 0;
    int iconSize = 0;
    int blur = 0;
    int colour = kKeepColour;
    bool hideStart = false;
};

void overrideExtras(std::span<const BarLook> bars, const ExtraState& extras);
