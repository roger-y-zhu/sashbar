#include "hook/thickness.h"

#include <windows.h>

#include <algorithm>
#include <map>

#include "hook/explorer_objects.h"

namespace {

constexpr size_t kTrayUiVtable = 0x1E3A30;
constexpr size_t kGetMinSizeSlot = 0x168;
constexpr size_t kUpdateSecondarySizeSlot = 0x3F8;
constexpr size_t kGetMinSize = 0x86C60;
constexpr size_t kUpdateSecondarySize = 0xFF410;
constexpr size_t kSharedThickness = 0x330;

using GetMinSize = void (*)(void*, HMONITOR, SIZE*);
using UpdateSecondarySize = void (*)(void*, int, HMONITOR);

bool replaced = false;
bool releasing = false;
std::map<HMONITOR, int> thicknesses;

constexpr int kNotReported = -1;

std::byte* taskbarModule() { return reinterpret_cast<std::byte*>(GetModuleHandleW(L"taskbar.dll")); }

void getMinSize(void* tray, HMONITOR monitor, SIZE* size) {
    int& shared = field<int>(tray, kSharedThickness);
    const int previous = shared;
    if (const auto own = thicknesses.find(monitor); own != thicknesses.end() && own->second != kNotReported) {
        shared = own->second;
    }
    reinterpret_cast<GetMinSize>(taskbarModule() + kGetMinSize)(tray, monitor, size);
    shared = previous;
}

bool replaceMethods(bool replace);

void restoreWhenEqual() {
    const auto differs = [](const auto& bar) { return bar.second != thicknesses.begin()->second; };
    if (std::ranges::none_of(thicknesses, differs) && replaceMethods(false)) thicknesses.clear();
}

void updateSecondarySize(void* tray, int thickness, HMONITOR monitor) {
    int& shared = field<int>(tray, kSharedThickness);
    for (auto& [bar, own] : thicknesses) {
        if (own == kNotReported) own = shared;
    }
    if (const auto own = thicknesses.find(monitor); own != thicknesses.end()) shared = own->second;
    thicknesses[monitor] = thickness;
    reinterpret_cast<UpdateSecondarySize>(taskbarModule() + kUpdateSecondarySize)(tray, thickness, monitor);
    if (releasing) restoreWhenEqual();
}

bool replaceMethod(size_t slotOffset, void* from, void* to) {
    void** const slot = reinterpret_cast<void**>(taskbarModule() + kTrayUiVtable + slotOffset);
    return *slot == to || (*slot == from && writePointer(slot, to));
}

bool replaceMethods(bool replace) {
    void* const theirs[] = {taskbarModule() + kGetMinSize, taskbarModule() + kUpdateSecondarySize};
    void* const ours[] = {reinterpret_cast<void*>(&getMinSize), reinterpret_cast<void*>(&updateSecondarySize)};
    const auto& from = replace ? theirs : ours;
    const auto& to = replace ? ours : theirs;
    const bool done = replaceMethod(kGetMinSizeSlot, from[0], to[0]) &&
                      replaceMethod(kUpdateSecondarySizeSlot, from[1], to[1]);
    if (done) replaced = replace;
    return done;
}

}

void keepThicknessPerBar(bool enabled) {
    releasing = !enabled;
    std::erase_if(thicknesses, [](const auto& bar) {
        MONITORINFO info{sizeof(info)};
        return !GetMonitorInfoW(bar.first, &info);
    });
    if (!enabled || replaced || !replaceMethods(true)) return;
    HWND bar = nullptr;
    while ((bar = FindWindowExW(nullptr, bar, L"Shell_SecondaryTrayWnd", nullptr)) != nullptr) {
        thicknesses.emplace(MonitorFromWindow(bar, MONITOR_DEFAULTTONEAREST), kNotReported);
    }
}
