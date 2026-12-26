#pragma once
#include <cstddef>
#include <span>
#include <string_view>

struct TaskbarLayout {
    std::string_view identity;
    std::string_view version;
    bool tested;

    size_t trayUiVtable;
    size_t getMinSizeSlot;
    size_t updateSecondarySizeSlot;
    size_t getMinSize;
    size_t updateSecondarySize;
    size_t sharedThickness;

    size_t siteVtables[2];
    size_t getTaskbarHostSlot;
    size_t hostFrame;

    size_t taskListModel;
    size_t modelSettings;
    size_t settingsLocationItem;
    size_t settingsAlignmentItem;
    size_t settingsSearchItem;
    size_t settingsTaskViewItem;
    size_t settingsWidgetsItem;
    size_t settingsChangedEvents[2];

    size_t taskBandFlags;
    size_t bottomOnlyFeatureStates[2];

    size_t getAutoHideFlagsSlot;
    size_t getAutoHideFlags;
    size_t secondaryTrayVtable;
    size_t checkSizeSlot;
    size_t secondaryInterface;
    size_t secondaryAutoHideFlags;
};

std::span<const TaskbarLayout> knownLayouts();
const TaskbarLayout* findLayout(std::span<const TaskbarLayout> layouts, std::string_view identity, bool allowUntested);
const TaskbarLayout* findLayout(std::string_view identity);
