#pragma once
#include <windows.h>

#include <string>
#include <string_view>

std::string moduleIdentity(HMODULE module);

bool isSupportedTaskbar(std::string_view identity);
