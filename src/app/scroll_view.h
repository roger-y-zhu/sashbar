#pragma once
#include <windows.h>

struct ScrollView {
    SIZE content{};
    POINT offset{};
    bool followsDpi = false;
    bool refitOnRestore = false;
};

void fitScrolling(HWND window, ScrollView& view, SIZE content);
void scrollTo(HWND window, ScrollView& view, POINT offset);
