#include "hook/autohide.h"

#include <windows.h>
#include <shellapi.h>

#include <cstddef>
#include <optional>

#include "core/windows_settings.h"

namespace {

constexpr size_t kBottomOnlyFeatureState = 0x254F98;
constexpr LONG kFeatureEnabled = 0x1;
constexpr LONG kFeatureStateCached = 0x6;

std::optional<LONG> original;

}

void allowAutoHideOnAnyEdge(bool allow) {
    auto* const state = reinterpret_cast<volatile LONG*>(
        reinterpret_cast<std::byte*>(GetModuleHandleW(L"taskbar.dll")) + kBottomOnlyFeatureState);
    const LONG current = *state;
    if (allow) {
        const bool lifted = (current & (kFeatureStateCached | kFeatureEnabled)) == kFeatureStateCached;
        if (original && lifted) return;
        original = current;
        InterlockedExchange(state, (current & ~kFeatureEnabled) | kFeatureStateCached);
        setAutoHide(false);
        setAutoHide(true);
    } else if (original) {
        const bool hiding = isAutoHideOn();
        if (hiding) setAutoHide(false);
        InterlockedExchange(state, *original);
        if (hiding) setAutoHide(true);
        original.reset();
    }
}
