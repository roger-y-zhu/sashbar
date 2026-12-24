#include "app/restart_explorer.h"

#include <restartmanager.h>
#include <winrt/base.h>

#include <string>

namespace {

constexpr int kShellChecks = 100;
constexpr DWORD kShellCheckMs = 100;

void shutDownAndRestart(DWORD processId) {
    const winrt::handle process{OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, processId)};
    if (!process) return;
    RM_UNIQUE_PROCESS target{processId};
    FILETIME exited{}, kernel{}, user{};
    if (!GetProcessTimes(process.get(), &target.ProcessStartTime, &exited, &kernel, &user)) return;
    DWORD session = 0;
    wchar_t key[CCH_RM_SESSION_KEY + 1]{};
    if (RmStartSession(&session, 0, key) != ERROR_SUCCESS) return;
    if (RmRegisterResources(session, 0, nullptr, 1, &target, 0, nullptr) == ERROR_SUCCESS) {
        UINT needed = 0;
        UINT count = 0;
        DWORD reasons = 0;
        RmGetList(session, &needed, &count, nullptr, &reasons);
        RmShutdown(session, RmForceShutdown, nullptr);
        RmRestart(session, 0, nullptr);
    }
    RmEndSession(session);
}

void startShellIfMissing() {
    for (int check = 0; check < kShellChecks; ++check) {
        if (FindWindowW(L"Shell_TrayWnd", nullptr)) return;
        Sleep(kShellCheckMs);
    }
    wchar_t windows[MAX_PATH]{};
    GetWindowsDirectoryW(windows, ARRAYSIZE(windows));
    const std::wstring explorer = std::wstring(windows) + L"\\explorer.exe";
    STARTUPINFOW startup{sizeof(startup)};
    PROCESS_INFORMATION started{};
    if (CreateProcessW(explorer.c_str(), nullptr, nullptr, nullptr, FALSE, 0, nullptr, windows, &startup, &started)) {
        CloseHandle(started.hThread);
        CloseHandle(started.hProcess);
    }
}

}

void restartExplorer(DWORD processId) {
    shutDownAndRestart(processId);
    startShellIfMissing();
}
