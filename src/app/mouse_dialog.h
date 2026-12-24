#pragma once
#include <windows.h>

#include <functional>

#include "core/mouse_shortcuts.h"

void showMouseDialog(HWND owner, const MouseShortcuts& current, const std::function<void(const MouseShortcuts&)>& changed);
