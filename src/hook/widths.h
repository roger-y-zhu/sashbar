#pragma once
#include <windows.h>

#include <span>

struct BarWidth {
    HWND bar;
    int width;
    bool height = false;
};

bool isBarReady(HWND bar);
void overrideWidths(std::span<const BarWidth> widths);
