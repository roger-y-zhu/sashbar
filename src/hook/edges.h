#pragma once
#include <windows.h>

#include <span>

struct BarEdge {
    HWND bar;
    int edge;
};

struct BarAlignment {
    HWND bar;
    int alignment;
};

void overrideEdges(std::span<const BarEdge> edges, std::span<const BarAlignment> alignments);
void reloadSettings(HWND bar);
