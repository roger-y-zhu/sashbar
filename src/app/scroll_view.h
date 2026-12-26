#pragma once
#include <windows.h>

struct ScrollView {
    SIZE content{};
    POINT offset{};
};

SIZE fitScrolling(HWND panel, ScrollView& view, SIZE content, SIZE available);
void scrollTo(HWND window, ScrollView& view, POINT offset);
