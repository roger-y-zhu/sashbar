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

struct BarHidden {
    HWND bar;
    int hidden;
    int shown;
    int searchMode;
};

void overrideBarSettings(HWND mainBar, std::span<const BarEdge> edges, std::span<const BarAlignment> alignments,
                         std::span<const BarHidden> hidden);
void reloadSettings(HWND bar);
