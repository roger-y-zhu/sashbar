#pragma once
#include <windows.h>

#include <functional>

#include "core/extras.h"
#include "core/mouse_shortcuts.h"

struct ExtrasChoices {
    Extras extras;
    bool seconds = false;
    MouseShortcuts mouse;
    bool operator==(const ExtrasChoices&) const = default;
};

using ExtrasChanged = std::function<void(ExtrasChoices&)>;

void editExtras(HWND owner, const ExtrasChoices& current, ExtrasChanged changed);
