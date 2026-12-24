#include "hook/autohide.h"

#include <windows.h>

#include <array>
#include <cstddef>
#include <optional>

#include "core/windows_settings.h"

namespace {

constexpr std::array<size_t, 2> kBottomOnlyFeatureStates = {0x254F98, 0x254AC0};
constexpr LONG kFeatureEnabled = 0x1;
constexpr LONG kFeatureStateCached = 0x6;

std::optional<std::array<LONG, kBottomOnlyFeatureStates.size()>> originals;

volatile LONG* featureState(size_t offset) {
    return reinterpret_cast<volatile LONG*>(reinterpret_cast<std::byte*>(GetModuleHandleW(L"taskbar.dll")) + offset);
}

bool isLifted() {
    for (const size_t offset : kBottomOnlyFeatureStates) {
        if ((*featureState(offset) & (kFeatureStateCached | kFeatureEnabled)) != kFeatureStateCached) return false;
    }
    return true;
}

void lift() {
    decltype(originals)::value_type previous{};
    for (size_t i = 0; i < previous.size(); ++i) {
        volatile LONG* const state = featureState(kBottomOnlyFeatureStates[i]);
        previous[i] = *state;
        InterlockedExchange(state, (previous[i] & ~kFeatureEnabled) | kFeatureStateCached);
    }
    if (!originals) originals = previous;
}

void putBack() {
    for (size_t i = 0; i < originals->size(); ++i) {
        InterlockedExchange(featureState(kBottomOnlyFeatureStates[i]), (*originals)[i]);
    }
    originals.reset();
}

}

void allowAutoHideOnAnyEdge(bool allow) {
    if (allow) {
        if (originals && isLifted()) return;
        lift();
        if (isAutoHideOn()) {
            setAutoHide(false);
            setAutoHide(true);
        }
    } else if (originals) {
        const bool hiding = isAutoHideOn();
        if (hiding) setAutoHide(false);
        putBack();
        if (hiding) setAutoHide(true);
    }
}
