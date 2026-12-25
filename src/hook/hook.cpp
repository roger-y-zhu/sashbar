#include <windows.h>
#include <commctrl.h>

#include <cwchar>
#include <optional>
#include <utility>
#include <vector>

#include "core/module_identity.h"
#include "core/monitors.h"
#include "core/taskbar_layout.h"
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

SharedState state{};
HWND mainBar{};
HANDLE appProcess{};
HANDLE appWait{};
std::optional<POINT> pinnedFrom{};
std::vector<HWND> shaped;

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
        valid = copy.size == sizeof(copy) && copy.barCount <= kMaxBars;
        for (DWORD i = 0; valid && i < copy.barCount; ++i) {
            valid = copy.bars[i].combine >= kKeepCombine && copy.bars[i].combine <= 2 && copy.bars[i].seeThrough >= 0 &&
                    copy.bars[i].seeThrough <= 100;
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

DWORD testValue(const wchar_t* name, DWORD fallback) {
    DWORD value = 0;
    DWORD size = sizeof(value);
    const LSTATUS read =
        RegGetValueW(HKEY_CURRENT_USER, L"Software\\SashbarFloatTest", name, RRF_RT_REG_DWORD, nullptr, &value, &size);
    return read == ERROR_SUCCESS ? value : fallback;
}

void shape(HWND bar, const FloatTest& floating) {
    RECT bounds{};
    if (!GetWindowRect(bar, &bounds)) return;
    const UINT dpi = GetDpiForWindow(bar);
    const int gap = MulDiv(floating.gap, dpi, 96);
    const int corner = 2 * MulDiv(floating.radius, dpi, 96);
    const HRGN region = CreateRoundRectRgn(gap, gap, bounds.right - bounds.left - gap + 1,
                                           bounds.bottom - bounds.top - gap + 1, corner, corner);
    if (!region) return;
    if (SetWindowRgn(bar, region, TRUE)) {
        shaped.push_back(bar);
    } else {
        DeleteObject(region);
    }
}

bool applySettings() {
    const FloatTest floating{testValue(L"Mode", 0), testValue(L"Gap", 6), testValue(L"Radius", 8)};
    for (const HWND window : std::exchange(shaped, {})) SetWindowRgn(window, nullptr, TRUE);
    if (!state.autoHide) allowAutoHideOnAnyEdge(false);
    std::vector<BarEdge> edges;
    std::vector<BarWidth> widths;
    std::vector<BarLook> looks;
    std::vector<BarCombining> combining;
    DWORD readyBars = 0;
    const auto add = [&](HWND bar) {
        const BarState* settings = stateFor(bar);
        if (!settings || !isBarReady(bar)) return;
        ++readyBars;
        looks.push_back({bar, settings->seeThrough, settings->width});
        if (floating.mode & kFloatShape) shape(bar, floating);
        if (bar != mainBar && settings->edge != kKeepEdge) edges.push_back({bar, settings->edge});
        if (bar != mainBar && settings->combine != kKeepCombine) combining.push_back({bar, settings->combine});
        if (settings->width != kKeepWidth) widths.push_back({bar, settings->width});
    };
    add(mainBar);
    HWND bar = nullptr;
    while ((bar = FindWindowExW(nullptr, bar, L"Shell_SecondaryTrayWnd", nullptr)) != nullptr) {
        if (GetWindowThreadProcessId(bar, nullptr) == GetCurrentThreadId()) add(bar);
    }
    keepThicknessPerBar(!edges.empty() || !widths.empty());
    overrideEdges(edges);
    overrideWidths(widths);
    overrideExtras(looks, state.extras, floating);
    overrideCombining(combining);
    keepOnOwnMonitor(mainBar);
    const bool mainReady = !state.autoHide || isBarReady(mainBar);
    if (state.autoHide && mainReady) allowAutoHideOnAnyEdge(true);
    return mainReady && readyBars == state.barCount;
}

void detach() {
    stopWatchingApp();
    state.barCount = 0;
    state.autoHide = 0;
    state.extras = {};
    applySettings();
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
