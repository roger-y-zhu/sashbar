#pragma once
#include <windows.h>

struct Fit {
    SIZE window{};
    bool horizontal = false;
    bool vertical = false;
};

Fit fitWindow(SIZE content, SIZE frame, SIZE available, SIZE bars);
int clampScroll(int offset, int page, int content);
int revealScroll(int offset, int page, int start, int end, int content);
