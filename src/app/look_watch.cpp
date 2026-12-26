#include "app/look_watch.h"

#include <dwmapi.h>
#include <tlhelp32.h>
#include <winrt/base.h>

#include <algorithm>
#include <cwchar>

namespace {

constexpr UINT kSettleMs = 150;
constexpr UINT kPollMs = 5000;
constexpr std::pair<DWORD, DWORD> kWindowEvents[] = {
    {EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_MINIMIZEEND},
    {EVENT_OBJECT_DESTROY, EVENT_OBJECT_HIDE},
    {EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE},
    {EVENT_OBJECT_CLOAKED, EVENT_OBJECT_UNCLOAKED}};

HWND notified{};
bool pending = false;

void CALLBACK windowChanged(HWINEVENTHOOK, DWORD, HWND window, LONG object, LONG child, DWORD, DWORD) {
    if (!window || object != OBJID_WINDOW || child != CHILDID_SELF || pending) return;
    pending = SetTimer(notified, LookWatch::kChangedTimer, kSettleMs, nullptr) != 0;
}

bool isFullScreen(HWND window) {
    if (GetWindowLongPtrW(window, GWL_STYLE) & (WS_CAPTION | WS_THICKFRAME)) return false;
    RECT bounds{};
    MONITORINFO monitor{sizeof(monitor)};
    return GetWindowRect(window, &bounds) &&
           GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor) &&
           bounds.left <= monitor.rcMonitor.left && bounds.top <= monitor.rcMonitor.top &&
           bounds.right >= monitor.rcMonitor.right && bounds.bottom >= monitor.rcMonitor.bottom;
}

BOOL CALLBACK addMaximised(HWND window, LPARAM found) {
    if (!IsWindowVisible(window) || !IsZoomed(window) || IsIconic(window) || isFullScreen(window)) return TRUE;
    const LONG_PTR style = GetWindowLongPtrW(window, GWL_EXSTYLE);
    if ((style & (WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE)) && !(style & WS_EX_APPWINDOW)) return TRUE;
    DWORD cloaked = 0;
    DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked));
    if (cloaked) return TRUE;
    reinterpret_cast<std::vector<HMONITOR>*>(found)->push_back(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST));
    return TRUE;
}

HMONITOR fullScreenMonitor() {
    const HWND window = GetForegroundWindow();
    if (!window || window == GetShellWindow() || !isFullScreen(window)) return nullptr;
    wchar_t name[16]{};
    GetClassNameW(window, name, static_cast<int>(std::size(name)));
    if (wcscmp(name, L"WorkerW") == 0 || wcscmp(name, L"Progman") == 0) return nullptr;
    return MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST);
}

bool isHighContrast() {
    HIGHCONTRASTW contrast{sizeof(contrast)};
    return SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0) &&
           (contrast.dwFlags & HCF_HIGHCONTRASTON);
}

bool isRunning(const wchar_t* program) {
    const winrt::file_handle snapshot{CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0)};
    if (!snapshot) return false;
    PROCESSENTRY32W entry{sizeof(entry)};
    for (BOOL more = Process32FirstW(snapshot.get(), &entry); more; more = Process32NextW(snapshot.get(), &entry)) {
        if (_wcsicmp(entry.szExeFile, program) == 0) return true;
    }
    return false;
}

}

LookWatch::~LookWatch() { watch(window_, false, false); }

void LookWatch::watch(HWND window, bool looks, bool maximised) {
    window_ = notified = window;
    if (looks != looks_) {
        looks_ = looks;
        if (looks) SetTimer(window, kPollTimer, kPollMs, nullptr);
        else KillTimer(window, kPollTimer);
    }
    if (maximised && hooks_.empty()) {
        for (const auto& [first, last] : kWindowEvents) {
            if (const HWINEVENTHOOK hook = SetWinEventHook(first, last, nullptr, windowChanged, 0, 0,
                                                           WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS)) {
                hooks_.push_back(hook);
            }
        }
    } else if (!maximised && !hooks_.empty()) {
        for (const HWINEVENTHOOK hook : hooks_) UnhookWinEvent(hook);
        hooks_.clear();
        KillTimer(window, kChangedTimer);
        pending = false;
    }
}

bool LookWatch::refresh() {
    LookConditions now = conditions_;
    now.translucentTb = looks_ && isRunning(L"TranslucentTB.exe");
    now.highContrast = looks_ && isHighContrast();
    const bool changed = update(std::move(now));
    const bool maximisedChanged = refreshMaximised();
    return changed || maximisedChanged;
}

bool LookWatch::refreshMaximised() {
    KillTimer(window_, kChangedTimer);
    pending = false;
    LookConditions now = conditions_;
    now.maximised.clear();
    if (!hooks_.empty()) {
        EnumWindows(addMaximised, reinterpret_cast<LPARAM>(&now.maximised));
        if (const HMONITOR covered = fullScreenMonitor()) {
            std::erase(now.maximised, covered);
            if (std::ranges::find(conditions_.maximised, covered) != conditions_.maximised.end()) {
                now.maximised.push_back(covered);
            }
        }
        std::ranges::sort(now.maximised);
        const auto repeated = std::ranges::unique(now.maximised);
        now.maximised.erase(repeated.begin(), repeated.end());
    }
    return update(std::move(now));
}

bool LookWatch::update(LookConditions now) {
    if (now == conditions_) return false;
    conditions_ = std::move(now);
    return true;
}
