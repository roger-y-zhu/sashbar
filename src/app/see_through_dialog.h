#pragma once
#include <windows.h>

#include <functional>
#include <string>
#include <vector>

struct DisplayLook {
    std::wstring id;
    std::wstring name;
    int strength = 0;
    bool solidWhenMaximised = false;
    bool operator==(const DisplayLook&) const = default;
};

using LookChanged = std::function<void(const DisplayLook&)>;

void editSeeThrough(HWND owner, std::vector<DisplayLook> displays, LookChanged changed);
