#include "hook/combining.h"

#include <algorithm>
#include <utility>
#include <vector>

#include "hook/edges.h"
#include "hook/explorer_objects.h"
#include "hook/registry.h"

namespace {

constexpr int kBandLoadDepth = 2;
constexpr DWORD kGlom = 0x1;
constexpr DWORD kAlwaysGlom = 0x2;
constexpr DWORD kFlagsForLevel[] = {kGlom | kAlwaysGlom, kGlom, 0};

std::vector<void*> overridden;

}

void overrideCombining(std::span<const BarCombining> combining) {
    std::vector<RegistryOverride> reads;
    std::vector<void*> next;
    std::vector<HWND> changed;
    HWND bar = nullptr;
    while ((bar = FindWindowExW(nullptr, bar, L"Shell_SecondaryTrayWnd", nullptr)) != nullptr) {
        if (GetWindowThreadProcessId(bar, nullptr) != GetCurrentThreadId()) continue;
        void* const band = objectOf(GetParent(taskListOf(bar)));
        if (!band) continue;
        DWORD& flags = field<DWORD>(band, layout->taskBandFlags);
        const auto wanted = std::ranges::find(combining, bar, &BarCombining::bar);
        if (wanted == combining.end()) {
            if (std::ranges::find(overridden, band) != overridden.end()) changed.push_back(bar);
            continue;
        }
        reads.push_back({reinterpret_cast<ULONG_PTR>(&flags), static_cast<DWORD>(wanted->combine)});
        next.push_back(band);
        if ((flags & (kGlom | kAlwaysGlom)) != kFlagsForLevel[wanted->combine]) changed.push_back(bar);
    }
    if (!overrideRegistryReads(L"MMTaskbarGlomLevel", kBandLoadDepth, std::move(reads))) return;
    overridden = std::move(next);
    for (const HWND changedBar : changed) reloadSettings(changedBar);
}
