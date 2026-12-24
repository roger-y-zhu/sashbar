#pragma once
#include <windows.h>

#include <span>

struct BarCombining {
    HWND bar;
    int combine;
};

void overrideCombining(std::span<const BarCombining> combining);
