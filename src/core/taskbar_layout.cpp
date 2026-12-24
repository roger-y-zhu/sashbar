#include "core/taskbar_layout.h"

namespace {

#ifdef SASHBAR_CANDIDATE_BUILDS
constexpr bool kAllowUntested = true;
#else
constexpr bool kAllowUntested = false;
#endif

constexpr TaskbarLayout kLayouts[] = {
    {
        .identity = "786A3A161D8FA48D74B7D7EE48508A9D1",
        .tested = true,
        .trayUiVtable = 0x1E3A30,
        .getMinSizeSlot = 0x168,
        .updateSecondarySizeSlot = 0x3F8,
        .getMinSize = 0x86C60,
        .updateSecondarySize = 0xFF410,
        .sharedThickness = 0x330,
        .siteVtables = {0x1D3C28, 0x1D7630},
        .getTaskbarHostSlot = 0xE0,
        .hostFrame = 0x10,
        .taskListModel = 0x230,
        .modelSettings = 0x48,
        .settingsLocationItem = 0x178,
        .settingsChangedEvents = {0x88, 0xA0},
        .taskBandFlags = 0x68,
    },
};

}

std::span<const TaskbarLayout> knownLayouts() {
    return kLayouts;
}

const TaskbarLayout* findLayout(std::span<const TaskbarLayout> layouts, std::string_view identity, bool allowUntested) {
    if (identity.empty()) return nullptr;
    for (const auto& layout : layouts) {
        if (layout.identity == identity && (layout.tested || allowUntested)) return &layout;
    }
    return nullptr;
}

const TaskbarLayout* findLayout(std::string_view identity) {
    return findLayout(kLayouts, identity, kAllowUntested);
}
