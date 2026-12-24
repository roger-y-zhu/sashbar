#pragma once
#include <windows.h>

#include <span>

struct BarEdge {
    HWND bar;
    int edge;
};

void overrideEdges(std::span<const BarEdge> edges);
void reloadSettings(HWND bar);
