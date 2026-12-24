#pragma once
#include <windows.h>

#include <functional>

#include "core/extras.h"

using ExtrasChanged = std::function<void(Extras& extras, bool& seconds)>;

void editExtras(HWND owner, const Extras& extras, bool seconds, ExtrasChanged changed);
