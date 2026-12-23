#include <windows.h>
#include <commctrl.h>

#include <cwchar>
#include <vector>

#include "core/module_identity.h"
#include "core/taskbar_rules.h"
#include "hook/edges.h"
#include "hook/protocol.h"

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

bool isTaskbar(HWND window) {
    wchar_t name[64]{};
    GetClassNameW(window, name, ARRAYSIZE(name));
    return wcscmp(name, L"Shell_TrayWnd") == 0 || wcscmp(name, L"Shell_SecondaryTrayWnd") == 0;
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

void setBarWidth(HWND bar, int width) {
    if (width == kKeepWidth) return;
    RECT rect;
    MONITORINFO monitor{sizeof(monitor)};
    if (!GetWindowRect(bar, &rect) ||
        !GetMonitorInfoW(MonitorFromWindow(bar, MONITOR_DEFAULTTONEAREST), &monitor)) {
        return;
    }
    WINDOWPOS position{};
    position.x = rect.left;
    position.y = rect.top;
    position.cx = rect.right - rect.left;
    position.cy = rect.bottom - rect.top;
    applySideBarWidth(position, monitor.rcMonitor, width);
    SetWindowPos(bar, nullptr, position.x, position.y, position.cx, position.cy, SWP_NOZORDER | SWP_NOACTIVATE);
}

const BarState* stateFor(HWND bar, MONITORINFOEXW& monitor) {
    monitor.cbSize = sizeof(monitor);
    if (!GetMonitorInfoW(MonitorFromWindow(bar, MONITOR_DEFAULTTONEAREST), &monitor)) return nullptr;
    for (DWORD i = 0; i < state.barCount; ++i) {
        if (wcsncmp(state.bars[i].device, monitor.szDevice, CCHDEVICENAME) == 0) return &state.bars[i];
    }
    return nullptr;
}

void applyEdges() {
    std::vector<BarEdge> edges;
    HWND bar = nullptr;
    while ((bar = FindWindowExW(nullptr, bar, L"Shell_SecondaryTrayWnd", nullptr)) != nullptr) {
        MONITORINFOEXW monitor{};
        const BarState* settings = stateFor(bar, monitor);
        if (settings && settings->edge != kKeepEdge) edges.push_back({bar, settings->edge});
    }
    overrideEdges(edges);
}

void applyToAllBars() {
    EnumThreadWindows(
        GetCurrentThreadId(),
        [](HWND window, LPARAM) -> BOOL {
            if (!isTaskbar(window)) return TRUE;
            DWORD_PTR originalWidth = 0;
            if (!GetWindowSubclass(window, barProc, kSubclassId, &originalWidth)) {
                RECT rect{};
                GetWindowRect(window, &rect);
                const LONG width = rect.right - rect.left;
                originalWidth = static_cast<DWORD_PTR>(width < rect.bottom - rect.top ? width : kKeepWidth);
                if (!SetWindowSubclass(window, barProc, kSubclassId, originalWidth)) return TRUE;
            }
            MONITORINFOEXW monitor{};
            const BarState* bar = stateFor(window, monitor);
            setBarWidth(window, bar && bar->width != kKeepWidth ? bar->width : static_cast<int>(originalWidth));
            return TRUE;
        },
        0);
}

void detachAllBars() {
    stopWatchingApp();
    state.barCount = 0;
    overrideEdges({});
    EnumThreadWindows(
        GetCurrentThreadId(),
        [](HWND window, LPARAM) -> BOOL {
            DWORD_PTR originalWidth = 0;
            if (isTaskbar(window) && GetWindowSubclass(window, barProc, kSubclassId, &originalWidth)) {
                RemoveWindowSubclass(window, barProc, kSubclassId);
                setBarWidth(window, static_cast<int>(originalWidth));
            }
            return TRUE;
        },
        0);
}

LRESULT CALLBACK barProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR, DWORD_PTR) {
    if (message == applyMessage()) {
        if (!readState() || !watchApp()) {
            detachAllBars();
            return 0;
        }
        applyEdges();
        applyToAllBars();
        return kAttached;
    }
    if (message == detachMessage()) {
        if (wParam == state.appProcessId) detachAllBars();
        return 0;
    }
    if (message == WM_WINDOWPOSCHANGING) {
        auto& position = *reinterpret_cast<WINDOWPOS*>(lParam);
        MONITORINFOEXW monitor{};
        const BarState* bar = stateFor(window, monitor);
        RECT rect;
        if (bar && bar->width != kKeepWidth && !(position.flags & SWP_NOSIZE) && GetWindowRect(window, &rect)) {
            if (position.flags & SWP_NOMOVE) {
                position.x = rect.left;
                position.y = rect.top;
                position.flags &= ~SWP_NOMOVE;
            }
            applySideBarWidth(position, monitor.rcMonitor, bar->width);
        }
    } else if (message == WM_NCDESTROY) {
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
    if (!isSupportedTaskbar(moduleIdentity(GetModuleHandleW(L"taskbar.dll")))) return;
    if (!isTaskbar(window) || GetWindowSubclass(window, barProc, kSubclassId, nullptr)) return;
    if (!pinSelfInExplorer()) return;
    mainBar = window;
    if (!readState() || !watchApp()) return;
    applyToAllBars();
    applyEdges();
}

}

extern "C" LRESULT CALLBACK HookProc(int code, WPARAM wParam, LPARAM lParam) {
    if (code == HC_ACTION) {
        const auto& call = *reinterpret_cast<const CWPSTRUCT*>(lParam);
        if (call.message == applyMessage()) attach(call.hwnd);
    }
    return CallNextHookEx(nullptr, code, wParam, lParam);
}
