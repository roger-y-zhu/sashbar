#pragma once
#include <windows.h>

#include <span>

#include "hook/protocol.h"

void overrideExtras(std::span<const HWND> bars, const ExtraState& extras);
