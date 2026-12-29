#pragma once
#include <windows.h>

#include <map>
#include <string>
#include <vector>

#include "core/config.h"
#include "core/shared_state.h"
#include "core/window_colour.h"

class WindowMatch {
public:
    static constexpr UINT_PTR kTimer = 6;

    void watch(HWND window, const Config& config);
    void soon();
    bool sample();
    const std::vector<WindowColour>& colours() const { return colours_; }

private:
    HWND window_{};
    bool soon_ = false;
    std::vector<std::wstring> monitors_;
    std::map<HMONITOR, SettledColour> settled_;
    std::vector<WindowColour> colours_;
};
