#pragma once
#include <windows.h>

using HidingChoice = int (*)(HWND bar);

void allowAutoHideOnAnyEdge(bool allow);
void overrideHiding(HidingChoice choice);
void releaseHiddenSpace();
