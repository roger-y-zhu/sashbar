#define SECURITY_WIN32
#include <windows.h>
#include <comdef.h>
#include <security.h>
#include <taskschd.h>
#include <winrt/base.h>

#include <cstdio>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>

#include "core/config.h"
#include "core/module_identity.h"
#include "core/monitors.h"
#include "core/taskbar_rules.h"
#include "hook/protocol.h"

namespace {

std::filesystem::path pathOf(const wchar_t* fileInSystem32) {
    wchar_t folder[MAX_PATH]{};
    GetSystemDirectoryW(folder, ARRAYSIZE(folder));
    return std::filesystem::path(folder) / fileInSystem32;
}

std::string installedTaskbarIdentity() {
    const HMODULE module = LoadLibraryExW(pathOf(L"taskbar.dll").c_str(), nullptr, LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    if (!module) return {};
    const std::string identity = moduleIdentity(module);
    FreeLibrary(module);
    return identity;
}

void diagnose() {
    const std::string identity = installedTaskbarIdentity();
    wprintf(L"Taskbar.dll build: %hs (%s)\n\n", identity.empty() ? "unknown" : identity.c_str(),
            isSupportedTaskbar(identity) ? L"supported" : L"not supported, so the DLL would do nothing");

    const auto bars = listTaskbars();
    for (const auto& monitor : listMonitors()) {
        const RECT& b = monitor.bounds;
        wprintf(L"%s%s\n  id:      %s\n  screen:  %ldx%ld at %ld,%ld, %u%% scale\n",
                monitor.name.empty() ? L"(unnamed monitor)" : monitor.name.c_str(),
                monitor.primary ? L" (primary)" : L"", monitor.id.c_str(), b.right - b.left, b.bottom - b.top, b.left,
                b.top, monitor.dpi * 100 / 96);
        for (const auto& bar : bars) {
            if (bar.monitor != monitor.handle) continue;
            wprintf(L"  taskbar: %s, %ldx%ld px, thread %lu\n", edgeName(bar.edge), bar.bounds.right - bar.bounds.left,
                    bar.bounds.bottom - bar.bounds.top, GetWindowThreadProcessId(bar.window, nullptr));
        }
    }
}

std::filesystem::path executablePath() {
    std::wstring path(32768, L'\0');
    path.resize(GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size())));
    return path;
}

std::wstring currentUser() {
    std::wstring name(512, L'\0');
    ULONG size = static_cast<ULONG>(name.size());
    if (!GetUserNameExW(NameSamCompatible, name.data(), &size)) winrt::throw_last_error();
    name.resize(size);
    return name;
}

_bstr_t startupTaskName(const std::wstring& user) {
    return (L"Sashbar " + user.substr(user.find(L'\\') + 1)).c_str();
}

winrt::com_ptr<ITaskFolder> taskFolder() {
    const auto service = winrt::create_instance<ITaskService>(__uuidof(TaskScheduler));
    winrt::check_hresult(service->Connect(_variant_t(), _variant_t(), _variant_t(), _variant_t()));
    winrt::com_ptr<ITaskFolder> folder;
    winrt::check_hresult(service->GetFolder(_bstr_t(L"\\"), folder.put()));
    return folder;
}

std::wstring xmlText(std::wstring_view text) {
    std::wstring result;
    for (const wchar_t c : text) {
        if (c == L'&') result += L"&amp;";
        else if (c == L'<') result += L"&lt;";
        else if (c == L'>') result += L"&gt;";
        else result += c;
    }
    return result;
}

void startWithWindows(const std::filesystem::path& configFile) {
    loadConfig(configFile);
    const std::wstring user = currentUser();
    const std::wstring xml =
        LR"(<Task version="1.2" xmlns="http://schemas.microsoft.com/windows/2004/02/mit/task"><Triggers><LogonTrigger><UserId>)" +
        xmlText(user) + LR"(</UserId></LogonTrigger></Triggers><Principals><Principal id="user"><UserId>)" + xmlText(user) +
        LR"(</UserId><LogonType>InteractiveToken</LogonType><RunLevel>LeastPrivilege</RunLevel></Principal></Principals>)"
        LR"(<Settings><DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries><StopIfGoingOnBatteries>false</StopIfGoingOnBatteries>)"
        LR"(<ExecutionTimeLimit>PT0S</ExecutionTimeLimit><Priority>5</Priority></Settings>)"
        LR"(<Actions Context="user"><Exec><Command>)" + xmlText(executablePath().wstring()) +
        LR"(</Command><Arguments>attach ")" + xmlText(std::filesystem::absolute(configFile).wstring()) +
        LR"("</Arguments></Exec></Actions></Task>)";
    winrt::com_ptr<IRegisteredTask> task;
    winrt::check_hresult(taskFolder()->RegisterTask(startupTaskName(user), _bstr_t(xml.c_str()), TASK_CREATE_OR_UPDATE,
                                                    _variant_t(), _variant_t(), TASK_LOGON_INTERACTIVE_TOKEN,
                                                    _variant_t(), task.put()));
    wprintf(L"Sashbar will start when you sign in.\n");
}

void stopStartingWithWindows() {
    const HRESULT result = taskFolder()->DeleteTask(startupTaskName(currentUser()), 0);
    if (result != HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND)) winrt::check_hresult(result);
    wprintf(L"Sashbar will not start when you sign in.\n");
}

class Attachment {
public:
    explicit Attachment(Config config) : config_(std::move(config)) {
        mapping_.attach(
            CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(SharedState), kStateName));
        if (!mapping_) winrt::throw_last_error();
        if (GetLastError() == ERROR_ALREADY_EXISTS) throw std::runtime_error("the app is already attached");
        state_ = static_cast<SharedState*>(MapViewOfFile(mapping_.get(), FILE_MAP_WRITE, 0, 0, sizeof(SharedState)));
        if (!state_) winrt::throw_last_error();
        library_ = LoadLibraryW((executablePath().parent_path() / L"sashbar-hook.dll").c_str());
        if (library_) hookProc_ = reinterpret_cast<HOOKPROC>(GetProcAddress(library_, "HookProc"));
        if (!hookProc_) winrt::throw_last_error();
    }
    ~Attachment() {
        if (const HWND bar = mainBar()) send(bar, RegisterWindowMessageW(kDetachMessage), GetCurrentProcessId());
    }
    Attachment(const Attachment&) = delete;
    Attachment& operator=(const Attachment&) = delete;

    LRESULT apply() {
        const HWND bar = mainBar();
        DWORD processId = 0;
        const DWORD thread = bar ? GetWindowThreadProcessId(bar, &processId) : 0;
        if (!thread) return 0;

        if (explorer_ && explorer_ != processId && !guard_.explorerExited(GetTickCount64())) {
            stopped_ = true;
            wprintf(L"Explorer stopped twice soon after attaching. Staying detached.\n");
        }
        if (stopped_) return 0;

        publish();
        const UINT message = RegisterWindowMessageW(kApplyMessage);
        if (attached_ && explorer_ == processId) return send(bar, message, 0).value_or(kWaitingForBars);

        if (!isSupportedTaskbar(installedTaskbarIdentity())) {
            wprintf(L"This Taskbar.dll build has not been tested. Leaving the normal taskbar alone.\n");
            return 0;
        }
        const HHOOK hook = SetWindowsHookExW(WH_CALLWNDPROC, hookProc_, library_, thread);
        if (!hook) return 0;
        guard_.attached(GetTickCount64());
        explorer_ = processId;
        const auto result = send(bar, message, 0) ? send(bar, message, 0) : std::nullopt;
        UnhookWindowsHookEx(hook);
        attached_ = result.value_or(0) != 0;
        return result.value_or(kWaitingForBars);
    }

private:
    static HWND mainBar() { return FindWindowW(L"Shell_TrayWnd", nullptr); }
    static std::optional<LRESULT> send(HWND window, UINT message, WPARAM wParam) {
        DWORD_PTR result = 0;
        if (!SendMessageTimeoutW(window, message, wParam, 0, SMTO_ABORTIFHUNG, 5000, &result)) return std::nullopt;
        return static_cast<LRESULT>(result);
    }
    void publish() {
        SharedState next{sizeof(SharedState), GetCurrentProcessId()};
        for (const auto& monitor : listMonitors()) {
            const auto* settings = config_.find(monitor.id);
            if (!config_.enabled || !settings || (!settings->sideBarWidth && !settings->edge) || next.barCount == kMaxBars) continue;
            BarState& bar = next.bars[next.barCount++];
            wcsncpy_s(bar.device, monitor.device.c_str(), _TRUNCATE);
            bar.edge = settings->edge && !monitor.primary ? static_cast<int>(*settings->edge) : kKeepEdge;
            bar.width = settings->sideBarWidth ? *settings->sideBarWidth : kKeepWidth;
        }
        *state_ = next;
    }

    Config config_;
    winrt::handle mapping_;
    SharedState* state_{};
    HMODULE library_{};
    HOOKPROC hookProc_{};
    CrashGuard guard_;
    DWORD explorer_ = 0;
    bool attached_ = false;
    bool stopped_ = false;
};

constexpr UINT_PTR kApplyTimer = 1;
constexpr UINT kRetryMs = 250;
constexpr int kMaxRetries = 480;

DWORD mainThread = 0;

void attach(Config config) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    for (const auto& monitor : listMonitors()) {
        const auto* settings = config.find(monitor.id);
        if (monitor.primary && settings && settings->edge) {
            wprintf(L"Note: the main taskbar follows the position in Windows Settings, so its 'edge' is ignored.\n");
        }
    }
    static Attachment attachment(std::move(config));
    static const UINT taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");

    WNDCLASSW windowClass{};
    windowClass.hInstance = GetModuleHandleW(nullptr);
    windowClass.lpszClassName = L"Sashbar.App";
    windowClass.lpfnWndProc = [](HWND window, UINT message, WPARAM wParam, LPARAM lParam) -> LRESULT {
        static int retries = 0;
        if (message == taskbarCreated || message == WM_DISPLAYCHANGE || message == WM_CREATE) {
            retries = kMaxRetries;
            SetTimer(window, kApplyTimer, 0, nullptr);
        }
        if (message == WM_TIMER && wParam == kApplyTimer) {
            const LRESULT result = attachment.apply();
            if (result == kWaitingForBars && retries-- > 0) {
                SetTimer(window, kApplyTimer, kRetryMs, nullptr);
            } else {
                KillTimer(window, kApplyTimer);
                wprintf(L"%s\n", result == kAttached         ? L"Active."
                                 : result == kWaitingForBars ? L"Active, but not every taskbar was found."
                                                             : L"Not active.");
            }
        }
        return DefWindowProcW(window, message, wParam, lParam);
    };
    if (!RegisterClassW(&windowClass) || !CreateWindowExW(0, windowClass.lpszClassName, L"", WS_OVERLAPPED, 0, 0, 0, 0,
                                                          nullptr, nullptr, windowClass.hInstance, nullptr)) {
        winrt::throw_last_error();
    }
    mainThread = GetCurrentThreadId();
    SetConsoleCtrlHandler([](DWORD) -> BOOL { return PostThreadMessageW(mainThread, WM_QUIT, 0, 0); }, TRUE);

    wprintf(L"Press Ctrl+C to detach.\n");
    for (MSG message; GetMessageW(&message, nullptr, 0, 0) > 0;) DispatchMessageW(&message);
}

}

int wmain(int argc, wchar_t** argv) try {
    winrt::init_apartment(winrt::apartment_type::single_threaded);
    const std::wstring command = argc > 1 ? argv[1] : L"diagnose";
    if (command == L"diagnose" && argc <= 2) {
        diagnose();
    } else if (command == L"check" && argc == 3) {
        wprintf(L"Valid configuration for %zu monitor(s).\n", loadConfig(argv[2]).monitors.size());
    } else if (command == L"attach" && argc == 3) {
        attach(loadConfig(argv[2]));
    } else if (command == L"startup" && argc == 4 && argv[2] == std::wstring_view(L"on")) {
        startWithWindows(argv[3]);
    } else if (command == L"startup" && argc == 3 && argv[2] == std::wstring_view(L"off")) {
        stopStartingWithWindows();
    } else {
        fwprintf(stderr, L"Usage: sashbar [diagnose | check <config.json> | attach <config.json> | startup on <config.json> | startup off]\n");
        return 2;
    }
    return 0;
} catch (const winrt::hresult_error& error) {
    fwprintf(stderr, L"Error: %s\n", error.message().c_str());
    return 1;
} catch (const std::exception& error) {
    fwprintf(stderr, L"Error: %hs\n", error.what());
    return 1;
}
