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
        .version = "10.0.26100.10248",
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
        .bottomOnlyFeatureStates = {0x254F98, 0x254AC0},
    },
    {
        .identity = "BC84517F46503E706DC8B79B524522FC1",
        .version = "10.0.26100.10068",
        .tested = false,
        .trayUiVtable = 0x1E27D8,
        .getMinSizeSlot = 0x168,
        .updateSecondarySizeSlot = 0x3F8,
        .getMinSize = 0x86C60,
        .updateSecondarySize = 0xFF420,
        .sharedThickness = 0x330,
        .siteVtables = {0x1D2C28, 0x1D6630},
        .getTaskbarHostSlot = 0xE0,
        .hostFrame = 0x10,
        .taskListModel = 0x230,
        .modelSettings = 0x48,
        .settingsLocationItem = 0x178,
        .settingsChangedEvents = {0x88, 0xA0},
        .taskBandFlags = 0x68,
        .bottomOnlyFeatureStates = {0x253FA0, 0x253AC0},
    },
    {
        .identity = "63C1425A7856E31E2D8C1BCEE438EF9E1",
        .version = "10.0.26100.9974",
        .tested = false,
        .trayUiVtable = 0x1E0E90,
        .getMinSizeSlot = 0x168,
        .updateSecondarySizeSlot = 0x3F8,
        .getMinSize = 0x3B8C0,
        .updateSecondarySize = 0x102120,
        .sharedThickness = 0x330,
        .siteVtables = {0x1CFA30, 0x1D2A48},
        .getTaskbarHostSlot = 0xE0,
        .hostFrame = 0x10,
        .taskListModel = 0x230,
        .modelSettings = 0x48,
        .settingsLocationItem = 0x180,
        .settingsChangedEvents = {0x88, 0xA0},
        .taskBandFlags = 0x68,
        .bottomOnlyFeatureStates = {0x24DF48, 0x24DA68},
    },
    {
        .identity = "DAB69A79FEE033F0D81E023FBF172B511",
        .version = "10.0.26100.9711",
        .tested = false,
        .trayUiVtable = 0x1CDAE8,
        .getMinSizeSlot = 0x168,
        .updateSecondarySizeSlot = 0x3F8,
        .getMinSize = 0x73B80,
        .updateSecondarySize = 0xE59D0,
        .sharedThickness = 0x330,
        .siteVtables = {0x1CF0C8, 0x1C14C8},
        .getTaskbarHostSlot = 0xE0,
        .hostFrame = 0x10,
        .taskListModel = 0x230,
        .modelSettings = 0x48,
        .settingsLocationItem = 0x170,
        .settingsChangedEvents = {0x80, 0x98},
        .taskBandFlags = 0x68,
        .bottomOnlyFeatureStates = {0x23BF30, 0x23BA48},
    },
    {
        .identity = "0A5DD95BEF53208B28B2F3D8586E64261",
        .version = "10.0.26100.9549",
        .tested = false,
        .trayUiVtable = 0x1CDBD8,
        .getMinSizeSlot = 0x168,
        .updateSecondarySizeSlot = 0x3F8,
        .getMinSize = 0x73B60,
        .updateSecondarySize = 0xE59B0,
        .sharedThickness = 0x330,
        .siteVtables = {0x1CF2B0, 0x1C1548},
        .getTaskbarHostSlot = 0xE0,
        .hostFrame = 0x10,
        .taskListModel = 0x230,
        .modelSettings = 0x48,
        .settingsLocationItem = 0x170,
        .settingsChangedEvents = {0x80, 0x98},
        .taskBandFlags = 0x68,
        .bottomOnlyFeatureStates = {0x23BF68, 0x23BA88},
    },
    {
        .identity = "483327DB5FAC66CA1D844F9D8F5054CB1",
        .version = "10.0.26100.9444",
        .tested = false,
        .trayUiVtable = 0x1CA9B0,
        .getMinSizeSlot = 0x168,
        .updateSecondarySizeSlot = 0x3F8,
        .getMinSize = 0x75340,
        .updateSecondarySize = 0xE4960,
        .sharedThickness = 0x330,
        .siteVtables = {0x1CBF50, 0x1BFFB8},
        .getTaskbarHostSlot = 0xE0,
        .hostFrame = 0x10,
        .taskListModel = 0x230,
        .modelSettings = 0x48,
        .settingsLocationItem = 0x170,
        .settingsChangedEvents = {0x80, 0x98},
        .taskBandFlags = 0x68,
        .bottomOnlyFeatureStates = {0x237E90, 0x237A48},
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
