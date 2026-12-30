#include <windows.h>
#include <commctrl.h>

#include <algorithm>
#include <cwchar>
#include <optional>
#include <utility>
#include <vector>

#include "core/module_identity.h"
#include "core/monitors.h"
#include "core/taskbar_layout.h"
#include "core/taskbar_rules.h"
#include "core/windows_settings.h"
#include "hook/autohide.h"
#include "hook/combining.h"
#include "hook/edges.h"
#include "hook/extras.h"
#include "hook/explorer_objects.h"
#include "hook/protocol.h"
#include "hook/thickness.h"
#include "hook/visible_part.h"
#include "hook/widths.h"

namespace {

constexpr UINT_PTR kSubclassId = 1;
constexpr UINT_PTR kEmptiedId = 2;
constexpr UINT_PTR kReleaseTimer = 0x53617368;
constexpr UINT kReleaseMs = 500;
constexpr int kReleasePasses = 6;

SharedState state{};
HWND mainBar{};
HANDLE appProcess{};
HANDLE appWait{};
std::optional<POINT> pinnedFrom{};
int releasePasses = 0;
std::vector<HWND> emptied;

UINT applyMessage() {
    static const UINT message = RegisterWindowMessageW(kApplyMessage);
    return message;
}

UINT detachMessage() {
    static const UINT message = RegisterWindowMessageW(kDetachMessage);
    return message;
}

LRESULT CALLBACK barProc(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);

bool isMainTaskbar(HWND window) {
    wchar_t name[64]{};
    GetClassNameW(window, name, ARRAYSIZE(name));
    return wcscmp(name, L"Shell_TrayWnd") == 0;
}

bool readState() {
    const HANDLE mapping = OpenFileMappingW(FILE_MAP_READ, FALSE, kStateName);
    if (!mapping) return false;
    bool valid = false;
    if (const void* view = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, sizeof(SharedState))) {
        SharedState copy;
        CopyMemory(&copy, view, sizeof(copy));
        UnmapViewOfFile(view);
        valid = copy.size == sizeof(copy) && copy.barCount <= kMaxBars && copy.restoreHiding >= kKeepHiding &&
                copy.restoreHiding <= 1;
        for (DWORD i = 0; valid && i < copy.barCount; ++i) {
            valid = (copy.bars[i].height == kKeepHeight ||
                     (copy.bars[i].height >= kMinBarHeight && copy.bars[i].height <= kMaxBarHeight)) &&
                    copy.bars[i].combine >= kKeepCombine && copy.bars[i].combine <= 2 && copy.bars[i].seeThrough >= 0 &&
                    copy.bars[i].seeThrough <= 100 && copy.bars[i].blur >= 0 && copy.bars[i].blur <= kMaxBlurAmount &&
                    copy.bars[i].colour >= kKeepColour && copy.bars[i].colour <= 0xFFFFFF && copy.bars[i].autoHide >= kKeepHiding && copy.bars[i].autoHide <= 1 &&
                    copy.bars[i].floating >= 0 && copy.bars[i].floating <= 1 && copy.bars[i].radius >= 0 &&
                    copy.bars[i].radius <= kMaxRadius && copy.bars[i].fit >= 0 && copy.bars[i].fit <= 1 && copy.bars[i].alignment >= kKeepAlignment && copy.bars[i].alignment <= 1 &&
                    copy.bars[i].hidden >= 0 && copy.bars[i].hidden <= (kHideSearch | kHideTaskView | kHideWidgets) &&
                    copy.bars[i].shown >= 0 && copy.bars[i].shown <= (kHideSearch | kHideTaskView | kHideWidgets) &&
                    copy.bars[i].searchMode >= 0 && copy.bars[i].searchMode <= 3 &&
                    copy.bars[i].hideStart >= 0 && copy.bars[i].hideStart <= 1 && copy.bars[i].gone >= 0 &&
                    copy.bars[i].gone <= 1;
        }
        if (valid) state = copy;
    }
    CloseHandle(mapping);
    return valid;
}

void stopWatchingApp() {
    if (appWait) UnregisterWaitEx(appWait, INVALID_HANDLE_VALUE);
    if (appProcess) CloseHandle(appProcess);
    appWait = appProcess = nullptr;
}

bool watchApp() {
    static DWORD watchedProcessId = 0;
    if (appWait && watchedProcessId == state.appProcessId) return true;
    stopWatchingApp();
    watchedProcessId = state.appProcessId;
    appProcess = OpenProcess(SYNCHRONIZE, FALSE, watchedProcessId);
    const auto appEnded = [](PVOID processId, BOOLEAN) {
        PostMessageW(mainBar, detachMessage(), reinterpret_cast<WPARAM>(processId), 0);
    };
    if (appProcess && RegisterWaitForSingleObject(&appWait, appProcess, appEnded, ULongToPtr(watchedProcessId),
                                                  INFINITE, WT_EXECUTEONLYONCE)) {
        return true;
    }
    appWait = nullptr;
    stopWatchingApp();
    return false;
}

const BarState* stateFor(HWND bar) {
    MONITORINFOEXW monitor{};
    monitor.cbSize = sizeof(monitor);
    if (!GetMonitorInfoW(monitorOfTaskbar(bar), &monitor)) return nullptr;
    for (DWORD i = 0; i < state.barCount; ++i) {
        if (wcsncmp(state.bars[i].device, monitor.szDevice, CCHDEVICENAME) == 0) return &state.bars[i];
    }
    return nullptr;
}

int hidingOf(HWND bar) {
    const BarState* settings = stateFor(bar);
    return settings ? settings->autoHide : kKeepHiding;
}

bool isEmptied(HWND bar) { return std::ranges::find(emptied, bar) != emptied.end(); }

void emptyRegion(HWND bar) {
    RECT box{};
    if (GetWindowRgnBox(bar, &box) == NULLREGION) return;
    const HRGN region = CreateRectRgn(0, 0, 0, 0);
    if (region && !SetWindowRgn(bar, region, TRUE)) DeleteObject(region);
}

LRESULT CALLBACK emptiedProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR, DWORD_PTR) {
    const LRESULT result = DefSubclassProc(window, message, wParam, lParam);
    if (message == WM_WINDOWPOSCHANGED && isEmptied(window)) emptyRegion(window);
    if (message == WM_NCDESTROY) {
        std::erase(emptied, window);
        RemoveWindowSubclass(window, emptiedProc, kEmptiedId);
    }
    return result;
}

void hideBar(HWND bar, bool hide) {
    if (hide) {
        if (!isEmptied(bar)) {
            if (!SetWindowSubclass(bar, emptiedProc, kEmptiedId, 0)) return;
            emptied.push_back(bar);
            if (bar == mainBar) pinnedFrom.reset();
        }
        emptyRegion(bar);
    } else if (std::erase(emptied, bar)) {
        RemoveWindowSubclass(bar, emptiedProc, kEmptiedId);
        SetWindowRgn(bar, nullptr, TRUE);
    }
}

void hideBars() {
    const auto apply = [](HWND bar) {
        const BarState* settings = stateFor(bar);
        hideBar(bar, settings && settings->gone);
    };
    apply(mainBar);
    for (const HWND bar : secondaryBars()) apply(bar);
}

void clipTo(HWND bar, RECT part, LONG width) {
    if (GetWindowLongW(bar, GWL_EXSTYLE) & WS_EX_LAYOUTRTL) part = {width - part.right, part.top, width - part.left, part.bottom};
    const HRGN region = CreateRectRgnIndirect(&part);
    if (region && !SetWindowRgn(bar, region, TRUE)) DeleteObject(region);
}

void unclip(HWND bar) {
    if (std::exchange(pinnedFrom, std::nullopt)) SetWindowRgn(bar, nullptr, TRUE);
}

bool reachesAnotherMonitor(const RECT& area, HMONITOR own) {
    struct Search {
        HMONITOR own;
        bool found;
    } search{own, false};
    EnumDisplayMonitors(
        nullptr, &area,
        [](HMONITOR monitor, HDC, LPRECT, LPARAM data) -> BOOL {
            auto& wanted = *reinterpret_cast<Search*>(data);
            wanted.found = wanted.found || monitor != wanted.own;
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&search));
    return search.found;
}

void keepOnOwnMonitor(HWND bar, WINDOWPOS& change) {
    if (isEmptied(bar)) return;
    if ((change.flags & (SWP_NOMOVE | SWP_NOSIZE)) == (SWP_NOMOVE | SWP_NOSIZE)) return;
    RECT now{};
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    const HMONITOR own = monitorOfTaskbar(bar);
    if (!GetWindowRect(bar, &now) || !GetMonitorInfoW(own, &monitor)) return;
    if (pinnedFrom) OffsetRect(&now, pinnedFrom->x - now.left, pinnedFrom->y - now.top);
    const RECT wanted = rectAfter(now, change);
    auto confined = confine(wanted, monitor.rcMonitor);
    if (confined && !reachesAnotherMonitor(wanted, own)) confined.reset();
    if (!confined && !pinnedFrom) return;
    change.x = confined ? confined->at.x : wanted.left;
    change.y = confined ? confined->at.y : wanted.top;
    change.flags &= ~static_cast<UINT>(SWP_NOMOVE);
    if (confined) {
        pinnedFrom = POINT{wanted.left, wanted.top};
        clipTo(bar, confined->part, wanted.right - wanted.left);
    } else {
        unclip(bar);
    }
}

void keepOnOwnMonitor(HWND bar) {
    RECT now{};
    if (!GetWindowRect(bar, &now)) return;
    const POINT at = pinnedFrom.value_or(POINT{now.left, now.top});
    SetWindowPos(bar, nullptr, at.x, at.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

void releaseLater() {
    releasePasses = kReleasePasses;
    SetTimer(mainBar, kReleaseTimer, kReleaseMs, nullptr);
}

bool isTaskbarSettingsChange(UINT message, LPARAM lParam) {
    const auto* const area = reinterpret_cast<const wchar_t*>(lParam);
    return message == WM_SETTINGCHANGE && area && wcscmp(area, L"TraySettings") == 0;
}

void releaseAgain() {
    releaseHiddenSpace();
    if (--releasePasses <= 0) KillTimer(mainBar, kReleaseTimer);
}

bool applySettings() {
    if (!state.autoHide) allowAutoHideOnAnyEdge(false);
    std::vector<BarEdge> edges;
    std::vector<BarSize> sizes;
    std::vector<BarAlignment> alignments;
    std::vector<BarHidden> hidden;
    std::vector<BarLook> looks;
    std::vector<BarCombining> combining;
    DWORD readyBars = 0;
    const auto add = [&](HWND bar) {
        const BarState* settings = stateFor(bar);
        if (!settings || !isBarReady(bar)) return;
        ++readyBars;
        looks.push_back({bar, settings->seeThrough, settings->width, settings->floating != 0, settings->fit != 0,
                         settings->alignment, settings->radius, iconSizeFor(settings->height), settings->blur,
                         settings->colour, settings->hideStart != 0});
        if (settings->height != kKeepHeight) sizes.push_back({bar, settings->height, true});
        if (settings->hidden || settings->shown) {
            hidden.push_back({bar, settings->hidden, settings->shown, settings->searchMode});
        }
        if (bar != mainBar && settings->alignment != kKeepAlignment) alignments.push_back({bar, settings->alignment});
        if (bar != mainBar && settings->edge != kKeepEdge) edges.push_back({bar, settings->edge});
        if (bar != mainBar && settings->combine != kKeepCombine) combining.push_back({bar, settings->combine});
        if (settings->width != kKeepWidth) sizes.push_back({bar, settings->width});
    };
    add(mainBar);
    for (const HWND bar : secondaryBars()) add(bar);
    keepThicknessPerBar(!edges.empty() || !sizes.empty());
    overrideBarSettings(mainBar, edges, alignments, hidden);
    overrideSizes(sizes);
    overrideExtras(looks, state.extras);
    overrideCombining(combining);
    hideBars();
    keepOnOwnMonitor(mainBar);
    const bool mainReady = !state.autoHide || isBarReady(mainBar);
    if (state.autoHide && mainReady) allowAutoHideOnAnyEdge(true);
    if (mainReady) {
        overrideHiding(hidingOf);
        releaseHiddenSpace();
        releaseLater();
    }
    return mainReady && readyBars == state.barCount;
}

void detach() {
    stopWatchingApp();
    state.barCount = 0;
    state.autoHide = 0;
    state.extras = {};
    applySettings();
    if (const int restore = std::exchange(state.restoreHiding, kKeepHiding); restore != kKeepHiding) {
        setAutoHide(restore != 0);
        try {
            releaseAutoHide(false);
        } catch (...) {
        }
    }
    KillTimer(mainBar, kReleaseTimer);
    RemoveWindowSubclass(mainBar, barProc, kSubclassId);
    unclip(mainBar);
}

LRESULT CALLBACK barProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR, DWORD_PTR) {
    if (message == applyMessage()) {
        if (!readState() || !watchApp()) {
            detach();
            return 0;
        }
        return applySettings() ? kAttached : kWaitingForBars;
    }
    if (message == detachMessage()) {
        if (wParam == state.appProcessId) detach();
        return 0;
    }
    if (message == WM_TIMER && wParam == kReleaseTimer) {
        releaseAgain();
        return 0;
    }
    if (isTaskbarSettingsChange(message, lParam)) releaseLater();
    if (message == WM_WINDOWPOSCHANGING) {
        const LRESULT result = DefSubclassProc(window, message, wParam, lParam);
        keepOnOwnMonitor(window, *reinterpret_cast<WINDOWPOS*>(lParam));
        return result;
    }
    if (message == WM_NCDESTROY) {
        RemoveWindowSubclass(window, barProc, kSubclassId);
    }
    return DefSubclassProc(window, message, wParam, lParam);
}

bool pinSelfInExplorer() {
    HMODULE self;
    return GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                              reinterpret_cast<LPCWSTR>(&pinSelfInExplorer), &self) != FALSE;
}

void attach(HWND window) {
    layout = findLayout(moduleIdentity(GetModuleHandleW(L"taskbar.dll")));
    if (!layout) return;
    if (!isMainTaskbar(window) || GetWindowSubclass(window, barProc, kSubclassId, nullptr)) return;
    if (!pinSelfInExplorer()) return;
    mainBar = window;
    if (!readState() || !watchApp()) return;
    if (!SetWindowSubclass(window, barProc, kSubclassId, 0)) return;
    applySettings();
}

}

extern "C" LRESULT CALLBACK HookProc(int code, WPARAM wParam, LPARAM lParam) {
    if (code == HC_ACTION) {
        const auto& call = *reinterpret_cast<const CWPSTRUCT*>(lParam);
        if (call.message == applyMessage()) attach(call.hwnd);
    }
    return CallNextHookEx(nullptr, code, wParam, lParam);
}
