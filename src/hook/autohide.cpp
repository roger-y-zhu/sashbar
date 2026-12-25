#include "hook/autohide.h"

#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <iterator>
#include <optional>
#include <utility>
#include <vector>

#include "core/monitors.h"
#include "core/windows_settings.h"
#include "hook/edges.h"
#include "hook/explorer_objects.h"
#include "hook/protocol.h"

namespace {

constexpr LONG kFeatureEnabled = 0x1;
constexpr LONG kFeatureStateCached = 0x6;
constexpr int kFlagsCallerDepth = 1;
constexpr UINT kHidingFlag = 0x1;
constexpr ULONG_PTR kSettingsInterface = 0x10;
constexpr UINT kAppBarCallback = WM_USER + 1;
constexpr LPARAM kTaskbarAppBar = 0x42;

using GetAutoHideFlags = UINT (*)(void* host);
using CheckSize = void (*)(void* secondaryTray, int force);

HidingChoice hidingChoice = nullptr;
DWORD taskbarThread = 0;
std::vector<HWND> overridden;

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

std::byte* taskbarModule() { return reinterpret_cast<std::byte*>(GetModuleHandleW(L"taskbar.dll")); }

bool isBarOfCaller(HWND bar, const CallerRegisters& caller) {
    const auto tray = static_cast<ULONG_PTR>(GetWindowLongPtrW(bar, 0));
    if (!tray) return false;
    if (caller.rbx == tray || caller.rbx == tray + layout->secondaryInterface) return true;
    const auto settings = reinterpret_cast<ULONG_PTR>(taskbarSettingsOf(taskListOf(bar)));
    return settings && caller.rdi == settings - kSettingsInterface;
}

__declspec(noinline) UINT autoHideFlags(void* host) {
    const auto original = reinterpret_cast<GetAutoHideFlags>(taskbarModule() + layout->getAutoHideFlags);
    if (GetCurrentThreadId() != taskbarThread) return original(host);
    const CallerRegisters caller = registersOfCaller(kFlagsCallerDepth);
    for (const HWND bar : secondaryBars()) {
        if (!isBarOfCaller(bar, caller)) continue;
        const int choice = hidingChoice(bar);
        if (choice == kKeepHiding) break;
        return (original(host) & ~kHidingFlag) | static_cast<UINT>(choice);
    }
    return original(host);
}

bool replaceFlags(bool replace) {
    void** const slot = reinterpret_cast<void**>(taskbarModule() + layout->trayUiVtable + layout->getAutoHideFlagsSlot);
    void* from = taskbarModule() + layout->getAutoHideFlags;
    void* to = reinterpret_cast<void*>(&autoHideFlags);
    if (!replace) std::swap(from, to);
    return *slot == to || (*slot == from && writePointer(slot, to));
}

void* secondaryOf(void* tray) {
    if (!tray) return nullptr;
    void* const secondary = &field<std::byte>(tray, layout->secondaryInterface);
    return vtableOf(secondary) == taskbarModule() + layout->secondaryTrayVtable ? secondary : nullptr;
}

void releaseSpace(HWND bar) {
    MONITORINFO monitor{sizeof(monitor)};
    if (!GetMonitorInfoW(monitorOfTaskbar(bar), &monitor)) return;
    APPBARDATA data{sizeof(data)};
    data.hWnd = bar;
    data.uCallbackMessage = kAppBarCallback;
    data.uEdge = ABE_TOP;
    data.lParam = kTaskbarAppBar;
    data.rc = {monitor.rcMonitor.left, monitor.rcMonitor.top, monitor.rcMonitor.left + 1, monitor.rcMonitor.top + 1};
    SHAppBarMessage(ABM_NEW, &data);
    SHAppBarMessage(ABM_SETPOS, &data);
    SHAppBarMessage(ABM_REMOVE, &data);
}

void syncHiding(HWND bar, int choice) {
    void* const tray = objectOf(bar);
    void* const secondary = secondaryOf(tray);
    if (!secondary) return;
    const DWORD before = field<DWORD>(tray, layout->secondaryAutoHideFlags) & kHidingFlag;
    if (choice != kKeepHiding && before == static_cast<DWORD>(choice)) return;
    const auto* const methods = static_cast<const std::byte*>(vtableOf(secondary));
    (*reinterpret_cast<const CheckSize*>(methods + layout->checkSizeSlot))(secondary, 0);
    if ((field<DWORD>(tray, layout->secondaryAutoHideFlags) & kHidingFlag) != before) reloadSettings(bar);
}

}

void overrideHiding(HidingChoice choice) {
    hidingChoice = choice;
    taskbarThread = GetCurrentThreadId();
    const auto bars = secondaryBars();
    std::vector<HWND> chosen;
    for (const HWND bar : bars) {
        if (choice(bar) != kKeepHiding) chosen.push_back(bar);
    }
    if (chosen.empty() && overridden.empty()) return;
    if (!chosen.empty() && !replaceFlags(true)) return;
    for (const HWND bar : bars) {
        if (choice(bar) != kKeepHiding || std::ranges::find(overridden, bar) != overridden.end()) {
            syncHiding(bar, choice(bar));
        }
    }
    overridden = std::move(chosen);
    if (overridden.empty()) replaceFlags(false);
}

void releaseHiddenSpace() {
    for (const HWND bar : secondaryBars()) {
        void* const tray = objectOf(bar);
        if (secondaryOf(tray) && (field<DWORD>(tray, layout->secondaryAutoHideFlags) & kHidingFlag)) releaseSpace(bar);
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
