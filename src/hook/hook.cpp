#include <windows.h>
#include <commctrl.h>

#include <cwchar>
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
#include "hook/widths.h"

namespace {

constexpr UINT_PTR kSubclassId = 1;

SharedState state{};
HWND mainBar{};
HANDLE appProcess{};
HANDLE appWait{};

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

bool applySettings() {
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
    overrideExtras(looks, state.extras);
    overrideCombining(combining);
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
