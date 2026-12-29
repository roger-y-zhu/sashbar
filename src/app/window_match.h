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
    static constexpr UINT kChangedMs = 100;
    static constexpr UINT kSettingMs = 300;

    void watch(HWND window, const Config& config);
    void soon(UINT delay = kSettingMs);
    bool sample(bool early = false);
    bool matching() const { return !monitors_.empty(); }
    std::vector<HWND> followed() const;
    const std::vector<WindowColour>& colours() const { return colours_; }

private:
    HWND window_{};
    bool soon_ = false;
    ULONGLONG verify_ = 0;
    std::map<std::wstring, int> monitors_;
    std::map<HMONITOR, SettledColour> settled_;
    std::map<HMONITOR, ULONGLONG> readAt_;
    std::map<HWND, unsigned> seen_;
    std::vector<WindowColour> colours_;
};
