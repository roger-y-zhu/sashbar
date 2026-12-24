#include "hook/autohide.h"

#include <windows.h>

#include <array>
#include <cstddef>
#include <iterator>
#include <optional>

#include "core/windows_settings.h"
#include "hook/explorer_objects.h"

namespace {

constexpr LONG kFeatureEnabled = 0x1;
constexpr LONG kFeatureStateCached = 0x6;

std::optional<std::array<LONG, std::size(TaskbarLayout{}.bottomOnlyFeatureStates)>> originals;

volatile LONG* featureState(size_t offset) {
    return reinterpret_cast<volatile LONG*>(reinterpret_cast<std::byte*>(GetModuleHandleW(L"taskbar.dll")) + offset);
}

bool isLifted() {
    for (const size_t offset : layout->bottomOnlyFeatureStates) {
        if ((*featureState(offset) & (kFeatureStateCached | kFeatureEnabled)) != kFeatureStateCached) return false;
    }
    return true;
}

void lift() {
    decltype(originals)::value_type previous{};
    for (size_t i = 0; i < previous.size(); ++i) {
        volatile LONG* const state = featureState(layout->bottomOnlyFeatureStates[i]);
        previous[i] = *state;
        InterlockedExchange(state, (previous[i] & ~kFeatureEnabled) | kFeatureStateCached);
    }
    if (!originals) originals = previous;
}

void putBack() {
    for (size_t i = 0; i < originals->size(); ++i) {
        InterlockedExchange(featureState(layout->bottomOnlyFeatureStates[i]), (*originals)[i]);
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
