#pragma once
#include <windows.h>

#include <span>

struct BarSize {
    HWND bar;
    int size;
    bool height = false;
};

bool isBarReady(HWND bar);
void overrideSizes(std::span<const BarSize> sizes);
