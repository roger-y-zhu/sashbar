#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <windowsx.h>
#include <winrt/base.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "app/look_watch.h"
#include "app/mouse_input.h"
#include "app/resource.h"
#include "app/restart_explorer.h"
#include "app/settings_window.h"
#include "app/startup.h"
#include "core/config.h"
#include "core/loaded_module.h"
#include "core/module_identity.h"
#include "core/monitors.h"
#include "core/taskbar_layout.h"
#include "core/taskbar_rules.h"
#include "core/windows_settings.h"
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

constexpr wchar_t kHookName[] = L"sashbar-hook.dll";

std::filesystem::path hookFile() { return executablePath().parent_path() / kHookName; }

bool otherVersionLoaded(DWORD explorer) {
    const auto mine = fileStamp(hookFile());
    return mine && hasOtherCopy(explorer, kHookName, *mine);
}

void diagnose() {
    const std::string identity = installedTaskbarIdentity();
    const TaskbarLayout* const build = findLayout(identity);
    const wchar_t* const support = !build ? L"not supported, so the DLL would do nothing"
                                   : build->tested ? L"supported"
                                                   : L"untested, and switched on only because this is a test build";
    wprintf(L"Taskbar.dll build: %hs (%s)\n", identity.empty() ? "unknown" : identity.c_str(), support);
    DWORD explorer = 0;
    GetWindowThreadProcessId(FindWindowW(L"Shell_TrayWnd", nullptr), &explorer);
    wprintf(L"Another Sashbar version loaded in Explorer: %s\n\n", explorer && otherVersionLoaded(explorer) ? L"yes" : L"no");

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

constexpr LRESULT kStopped = -1;
constexpr LRESULT kUnsupported = -2;
constexpr LRESULT kNothingToDo = -3;
constexpr LRESULT kOtherVersionLoaded = -4;

class Attachment {
public:
    explicit Attachment(Config config) : config_(std::move(config)) {
        mapping_.attach(
            CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(SharedState), kStateName));
        if (!mapping_) winrt::throw_last_error();
        if (GetLastError() == ERROR_ALREADY_EXISTS) throw std::runtime_error("the app is already attached");
        state_ = static_cast<SharedState*>(MapViewOfFile(mapping_.get(), FILE_MAP_WRITE, 0, 0, sizeof(SharedState)));
        if (!state_) winrt::throw_last_error();
        library_ = LoadLibraryW(hookFile().c_str());
        if (library_) hookProc_ = reinterpret_cast<HOOKPROC>(GetProcAddress(library_, "HookProc"));
        if (!hookProc_) winrt::throw_last_error();
    }
    ~Attachment() {
        if (const HWND bar = mainBar()) send(bar, RegisterWindowMessageW(kDetachMessage), GetCurrentProcessId());
    }
    Attachment(const Attachment&) = delete;
    Attachment& operator=(const Attachment&) = delete;

    const Config& config() const { return config_; }
    DWORD explorer() const { return explorer_; }
    void setConfig(Config config) { config_ = std::move(config); }

    LRESULT apply(const LookConditions& looks) {
        const HWND bar = mainBar();
        DWORD processId = 0;
        const DWORD thread = bar ? GetWindowThreadProcessId(bar, &processId) : 0;
        if (!thread) return 0;

        if (explorer_ && explorer_ != processId && !guard_.explorerExited(GetTickCount64())) {
            stopped_ = true;
        }
        if (stopped_) return kStopped;

        publish(looks);
        if (!attached_ && state_->barCount == 0 && !state_->autoHide) return kNothingToDo;
        const UINT message = RegisterWindowMessageW(kApplyMessage);
        if (attached_ && explorer_ == processId) return send(bar, message, 0).value_or(kWaitingForBars);

        if (!findLayout(installedTaskbarIdentity())) {
            const bool windowsCanHide = state_->barCount == 0 && readSetting(kMainPosition) == static_cast<DWORD>(Edge::bottom);
            return windowsCanHide ? kNothingToDo : kUnsupported;
        }
        if (otherVersionLoaded(processId)) return kOtherVersionLoaded;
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
    void publish(const LookConditions& looks) {
        SharedState next{sizeof(SharedState), GetCurrentProcessId()};
        next.autoHide = config_.enabled && config_.autoHide;
        const Extras& extras = config_.extras;
        const auto bars = listTaskbars();
        const auto monitors = listMonitors();
        const auto displays = displayIds(monitors);
        wchar_t shortDate[80]{};
        GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_SSHORTDATE, shortDate, ARRAYSIZE(shortDate));
        if (config_.enabled) {
            next.extras.flags = (extras.compactClock ? kCompactClock : 0) | (extras.tighterTray ? kTighterTray : 0) |
                                (extras.hideStart ? kHideStart : 0);
            Extras wide = extras;
            wide.compactClock = false;
            wcsncpy_s(next.extras.dateFormat, clockDateFormat(wide, shortDate).c_str(), _TRUNCATE);
            wcsncpy_s(next.extras.sideDateFormat, clockDateFormat(extras, shortDate).c_str(), _TRUNCATE);
        }
        for (const auto& monitor : monitors) {
            const auto* settings = config_.find(monitor.id, displays);
            const int edge = settings && settings->edge && !monitor.primary ? static_cast<int>(*settings->edge) : kKeepEdge;
            const int width = settings && settings->sideBarWidth ? *settings->sideBarWidth : kKeepWidth;
            const int combine = settings && settings->combine && !monitor.primary ? static_cast<int>(*settings->combine) : kKeepCombine;
            const bool hasBar = std::ranges::any_of(bars, [&](const auto& bar) { return bar.monitor == monitor.handle; });
            const bool changesBar = edge != kKeepEdge || width != kKeepWidth || combine != kKeepCombine ||
                                    ((extras.changesExplorer() || (settings && settings->seeThrough)) && hasBar);
            if (!config_.enabled || !changesBar || next.barCount == kMaxBars) continue;
            BarState& bar = next.bars[next.barCount++];
            wcsncpy_s(bar.device, monitor.device.c_str(), _TRUNCATE);
            bar.edge = edge;
            bar.width = width;
            bar.combine = combine;
            bar.seeThrough = seeThroughFor(settings, std::ranges::find(looks.maximised, monitor.handle) != looks.maximised.end(),
                                           looks.translucentTb || looks.highContrast);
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
constexpr UINT_PTR kSwitchTimer = 2;
constexpr UINT kSwitchDelayMs = 2000;
constexpr int kMaxSwitchRetries = 15;
constexpr UINT kRetryMs = 250;
constexpr int kMaxRetries = 480;
constexpr UINT kSettleMs = 1000;
constexpr int kPassesAfterDisplayChange = 10;
constexpr UINT kTrayMessage = WM_APP;
constexpr wchar_t kAppClass[] = L"Sashbar.App";

DWORD mainThread = 0;

const wchar_t* statusText(LRESULT result, bool enabled) {
    constexpr const wchar_t* off = L"Off. Windows controls the widths, and other displays follow the main one.";
    switch (result) {
        case kAttached: return enabled ? L"On. Sashbar keeps working after you close this window." : off;
        case kNothingToDo: return enabled ? L"Ready. Changes apply as you make them." : off;
        case kWaitingForBars: return L"Partly on. Sashbar could not find every taskbar. To try again, clear the box above and select it again.";
        case kStopped: return L"Stopped. Windows Explorer closed twice soon after Sashbar started. To try again, exit Sashbar from its icon near the clock, then open it.";
        case kUnsupported: return L"Unavailable. Custom widths, separate positions, separate combining, see-through, mouse shortcuts, hiding on the sides or top and some extras have not been tested with this version of Windows, so they are not in use. The other settings still work. A newer version of Sashbar may support them.";
        case kOtherVersionLoaded: return L"Not on yet. Explorer still has another Sashbar version loaded. Restarting it turns your settings on and closes open folder windows.";
        default: return L"Not on. Sashbar could not reach the Windows taskbar. To try again, clear the box above and select it again.";
    }
}

class App {
public:
    App(Config config, std::filesystem::path configFile) : attachment_(std::move(config)), configFile_(std::move(configFile)) {
        WNDCLASSW windowClass{};
        windowClass.hInstance = GetModuleHandleW(nullptr);
        windowClass.lpszClassName = kAppClass;
        windowClass.lpfnWndProc = [](HWND window, UINT message, WPARAM wParam, LPARAM lParam) -> LRESULT {
            auto* app = reinterpret_cast<App*>(GetWindowLongPtrW(window, GWLP_USERDATA));
            return app ? app->handle(message, wParam, lParam) : DefWindowProcW(window, message, wParam, lParam);
        };
        if (!RegisterClassW(&windowClass)) winrt::throw_last_error();
        window_ = CreateWindowExW(0, kAppClass, L"Sashbar", WS_OVERLAPPED, 0, 0, 0, 0, nullptr, nullptr,
                                  windowClass.hInstance, nullptr);
        if (!window_) winrt::throw_last_error();
        SetWindowLongPtrW(window_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
        addTrayIcon();
        setMouseShortcuts();
        if (!followSetup()) switchSoon(kSwitchDelayMs);
        applySoon();
    }
    ~App() {
        NOTIFYICONDATAW icon = trayIcon();
        Shell_NotifyIconW(NIM_DELETE, &icon);
        SetWindowLongPtrW(window_, GWLP_USERDATA, 0);
        DestroyWindow(window_);
    }
    App(const App&) = delete;
    App& operator=(const App&) = delete;

    void openSettings() {
        showSettings(attachment_.config(), configFile_, status_, [this](const Config& config) {
            const Config& old = attachment_.config();
            const bool activated = config.layoutPerSetup && config.enabled && !(old.layoutPerSetup && old.enabled);
            attachment_.setConfig(config);
            setMouseShortcuts();
            if (activated) {
                displays_.clear();
                switchSoon(0);
            }
            applySoon();
        });
    }

private:
    LRESULT handle(UINT message, WPARAM wParam, LPARAM lParam) {
        if (message == taskbarCreated_) addTrayIcon();
        if (message == WM_DISPLAYCHANGE) settlingPasses_ = kPassesAfterDisplayChange;
        if (message == WM_DISPLAYCHANGE && attachment_.config().layoutPerSetup) switchSoon(kSwitchDelayMs);
        if (message == taskbarCreated_ || message == WM_DISPLAYCHANGE) applySoon();
        if (message == WM_TIMER && wParam == kSwitchTimer) {
            KillTimer(window_, kSwitchTimer);
            if (!followSetup() && switchRetries_-- > 0) SetTimer(window_, kSwitchTimer, kSwitchDelayMs, nullptr);
            return 0;
        }
        if ((message == WM_TIMER && (wParam == LookWatch::kChangedTimer || wParam == LookWatch::kPollTimer)) ||
            message == WM_SETTINGCHANGE) {
            const bool windowsOnly = message == WM_TIMER && wParam == LookWatch::kChangedTimer;
            if (windowsOnly ? looks_.refreshMaximised() : looks_.refresh()) applySoon();
            if (message == WM_TIMER) return 0;
        }
        if (message == WM_TIMER && wParam == kApplyTimer) {
            apply();
            return 0;
        }
        if (message == WM_COMMAND) {
            if (LOWORD(wParam) == kCommandSettings) openSettings();
            if (LOWORD(wParam) == kCommandExit) PostQuitMessage(0);
            if (LOWORD(wParam) == kCommandRestore) stopFollowingSetups();
            if (LOWORD(wParam) == kCommandRestartExplorer) restartOldExplorer();
            if (LOWORD(wParam) == kCommandExplorerRestarted) {
                restarting_ = false;
                applySoon();
            }
            return 0;
        }
        if (message == kTrayMessage) {
            const UINT event = LOWORD(lParam);
            if (event == NIN_SELECT || event == NIN_KEYSELECT || event == NIN_BALLOONUSERCLICK) openSettings();
            if (event == WM_CONTEXTMENU) showMenu(GET_X_LPARAM(wParam), GET_Y_LPARAM(wParam));
            return 0;
        }
        return DefWindowProcW(window_, message, wParam, lParam);
    }

    NOTIFYICONDATAW trayIcon() const {
        NOTIFYICONDATAW icon{sizeof(icon)};
        icon.hWnd = window_;
        icon.uID = 1;
        return icon;
    }

    void addTrayIcon() {
        NOTIFYICONDATAW icon = trayIcon();
        icon.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP | NIF_SHOWTIP;
        icon.uCallbackMessage = kTrayMessage;
        icon.hIcon = static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(kAppIcon), IMAGE_ICON,
                                                   GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON),
                                                   LR_SHARED));
        wcscpy_s(icon.szTip, L"Sashbar");
        Shell_NotifyIconW(NIM_ADD, &icon);
        icon.uVersion = NOTIFYICON_VERSION_4;
        Shell_NotifyIconW(NIM_SETVERSION, &icon);
    }

    void updateTrayIcon(bool notify) {
        NOTIFYICONDATAW icon = trayIcon();
        icon.uFlags = NIF_TIP | NIF_SHOWTIP;
        const std::wstring_view status = status_;
        wcsncpy_s(icon.szTip, (L"Sashbar: " + std::wstring(status.substr(0, status.find(L'.')))).c_str(), _TRUNCATE);
        if (notify) {
            icon.uFlags |= NIF_INFO;
            icon.dwInfoFlags = NIIF_WARNING;
            wcscpy_s(icon.szInfoTitle, L"Your custom taskbar layout is not in use");
            wcsncpy_s(icon.szInfo, status_, _TRUNCATE);
        }
        Shell_NotifyIconW(NIM_MODIFY, &icon);
    }

    void showMenu(int x, int y) {
        const HMENU menu = CreatePopupMenu();
        AppendMenuW(menu, MF_STRING, kCommandSettings, L"&Settings");
        AppendMenuW(menu, MF_STRING, kCommandExit, L"E&xit and turn off custom widths, positions and combining");
        SetMenuDefaultItem(menu, kCommandSettings, FALSE);
        SetForegroundWindow(window_);
        TrackPopupMenuEx(menu, TPM_RIGHTBUTTON, x, y, window_, nullptr);
        DestroyMenu(menu);
    }

    void restartOldExplorer() {
        DWORD explorer = 0;
        GetWindowThreadProcessId(FindWindowW(L"Shell_TrayWnd", nullptr), &explorer);
        if (restarting_ || lastResult_ != kOtherVersionLoaded || !explorer) return;
        restarting_ = true;
        offerExplorerRestart(false);
        restartThread_ = std::jthread([explorer, window = window_] {
            restartExplorer(explorer);
            PostMessageW(window, WM_COMMAND, kCommandExplorerRestarted, 0);
        });
    }

    void setMouseShortcuts() {
        const Config& config = attachment_.config();
        mouse_.set(supported_ && config.enabled ? config.mouse : MouseShortcuts{});
    }

    void stopFollowingSetups() try {
        Config config = attachment_.config();
        if (!holdRestore(config)) return;
        discardSettings();
        attachment_.setConfig(config);
        setMouseShortcuts();
        applySoon();
        saveConfig(configFile_, config);
    } catch (const std::exception& error) {
        fprintf(stderr, "Error: %s\n", error.what());
    }

    void switchSoon(UINT delay) {
        switchRetries_ = kMaxSwitchRetries;
        SetTimer(window_, kSwitchTimer, delay, nullptr);
    }

    bool followSetup() try {
        const Config& config = attachment_.config();
        if (!config.layoutPerSetup || !config.enabled) return true;
        const auto displays = displayIds(listMonitors());
        if (displays.empty()) return false;
        if (displays == displays_) return true;
        const Setup* const setup = config.setupFor(displays);
        const bool moved = setup && setup->mainEdge && changeSetting(kMainPosition, static_cast<DWORD>(*setup->mainEdge));
        displays_ = displays;
        if (moved) {
            announceSettings();
            refreshSettings();
        }
        return true;
    } catch (const std::exception& error) {
        fprintf(stderr, "Error: %s\n", error.what());
        return false;
    }

    void applySoon() {
        retries_ = kMaxRetries;
        SetTimer(window_, kApplyTimer, 0, nullptr);
    }

    bool watchLooks() {
        const Config& config = attachment_.config();
        bool looks = false;
        bool maximised = false;
        const auto monitors = listMonitors();
        const auto displays = displayIds(monitors);
        for (const auto& monitor : monitors) {
            const auto* const settings = config.find(monitor.id, displays);
            if (!supported_ || !config.enabled || !settings || !settings->seeThrough) continue;
            looks = true;
            maximised |= settings->solidWhenMaximised;
        }
        looks_.watch(window_, looks, maximised);
        looks_.refresh();
        return looks;
    }

    void apply() {
        const bool looks = watchLooks();
        const LRESULT result = attachment_.apply(looks_.conditions());
        if (result == kWaitingForBars && retries_-- > 0) {
            SetTimer(window_, kApplyTimer, kRetryMs, nullptr);
            return;
        }
        if (settlingPasses_ > 0) {
            --settlingPasses_;
            SetTimer(window_, kApplyTimer, kSettleMs, nullptr);
        } else {
            KillTimer(window_, kApplyTimer);
        }
        const Config& config = attachment_.config();
        const LRESULT shown = !supported_ && config.enabled && config.mouse.any() ? kUnsupported : result;
        if (result == kAttached || result == kWaitingForBars) keepHiding();
        status_ = statusText(shown, config.enabled);
        if (looks && shown == kAttached && looks_.conditions().translucentTb) {
            status_ = L"On. TranslucentTB is running, so Sashbar leaves see-through to it.";
        } else if (looks && shown == kAttached && looks_.conditions().highContrast) {
            status_ = L"On. High contrast is on, so Sashbar keeps the taskbars solid.";
        }
        offerExplorerRestart(shown == kOtherVersionLoaded && !restarting_);
        showStatus(status_);
        const bool warns = shown == kStopped || shown == kUnsupported || shown == kOtherVersionLoaded;
        updateTrayIcon(shown != lastResult_ && warns && !settingsOpen());
        lastResult_ = shown;
        wprintf(L"%s\n", status_);
    }

    void keepHiding() {
        const Config& config = attachment_.config();
        if (!config.enabled || !config.autoHide) {
            hidingIn_ = 0;
            return;
        }
        if (hidingIn_ == attachment_.explorer()) return;
        hidingIn_ = attachment_.explorer();
        try {
            changeAutoHide(true);
        } catch (const std::exception& error) {
            wprintf(L"%hs\n", error.what());
        }
    }

    Attachment attachment_;
    MouseInput mouse_;
    LookWatch looks_;
    const bool supported_ = findLayout(installedTaskbarIdentity()) != nullptr;
    std::filesystem::path configFile_;
    std::vector<std::wstring> displays_;
    int switchRetries_ = 0;
    DWORD hidingIn_ = 0;
    HWND window_{};
    UINT taskbarCreated_ = RegisterWindowMessageW(L"TaskbarCreated");
    const wchar_t* status_ = L"Starting.";
    LRESULT lastResult_ = 0;
    int retries_ = 0;
    int settlingPasses_ = 0;
    bool restarting_ = false;
    std::jthread restartThread_;
};

std::filesystem::path defaultConfigFile() {
    PWSTR folder = nullptr;
    const HRESULT result = SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &folder);
    const std::filesystem::path path = folder ? folder : L"";
    CoTaskMemFree(folder);
    winrt::check_hresult(result);
    return path / L"Sashbar" / L"config.json";
}

void run(Config config, const std::filesystem::path& configFile, bool withSettings) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    App app(std::move(config), std::filesystem::absolute(configFile));
    if (withSettings) app.openSettings();
    mainThread = GetCurrentThreadId();
    SetConsoleCtrlHandler([](DWORD) -> BOOL { return PostThreadMessageW(mainThread, WM_QUIT, 0, 0); }, TRUE);
    for (MSG message; GetMessageW(&message, nullptr, 0, 0) > 0;) {
        if (isSettingsMessage(message)) continue;
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
}

void open() {
    if (const HWND running = FindWindowW(kAppClass, nullptr)) {
        DWORD processId = 0;
        GetWindowThreadProcessId(running, &processId);
        AllowSetForegroundWindow(processId);
        PostMessageW(running, WM_COMMAND, kCommandSettings, 0);
        return;
    }
    const auto file = defaultConfigFile();
    Config config;
    if (std::filesystem::exists(file)) {
        try {
            config = loadConfig(file);
        } catch (const std::exception& error) {
            auto copy = file;
            copy.replace_filename(L"config.damaged.json");
            std::filesystem::copy_file(file, copy, std::filesystem::copy_options::overwrite_existing);
            const std::wstring text = L"Sashbar could not read your saved widths and positions, so it is starting without them. "
                                      L"Choose them again in the settings window.\n\nThe old file was kept as " +
                                      copy.wstring() + L"\n\nDetails: " + std::wstring(winrt::to_hstring(error.what()));
            MessageBoxW(nullptr, text.c_str(), L"Sashbar", MB_ICONWARNING);
        }
    }
    run(std::move(config), file, true);
}

}

void report(const wchar_t* error, bool inWindow) {
    if (inWindow) MessageBoxW(nullptr, (L"Sashbar could not start. Restart your PC, then open it again.\n\nDetails: " + std::wstring(error)).c_str(), L"Sashbar", MB_ICONERROR);
    else fwprintf(stderr, L"Error: %s\n", error);
}

int wmain(int argc, wchar_t** argv) try {
    winrt::init_apartment(winrt::apartment_type::single_threaded);
    const std::wstring command = argc > 1 ? argv[1] : L"";
    if (command.empty()) {
        open();
    } else if (command == L"diagnose" && argc == 2) {
        diagnose();
    } else if (command == L"diagnose" && argc == 3 && argv[2] == std::wstring_view(L"buttons")) {
        printTaskbarElements();
    } else if (command == L"check" && argc == 3) {
        wprintf(L"Valid configuration for %zu monitor(s).\n", loadConfig(argv[2]).monitors.size());
    } else if (command == L"attach" && argc == 3) {
        run(loadConfig(argv[2]), argv[2], false);
    } else if (command == L"startup" && argc == 4 && argv[2] == std::wstring_view(L"on")) {
        startWithWindows(argv[3]);
        wprintf(L"Sashbar will start when you sign in.\n");
    } else if (command == L"startup" && argc == 3 && argv[2] == std::wstring_view(L"off")) {
        stopStartingWithWindows();
        wprintf(L"Sashbar will not start when you sign in.\n");
    } else if (command == L"restore" && argc == 2) {
        stopStartingWithWindows();
        if (const HWND running = FindWindowW(kAppClass, nullptr)) {
            SendMessageTimeoutW(running, WM_COMMAND, kCommandRestore, 0, SMTO_ABORTIFHUNG, 5000, nullptr);
        }
        try {
            holdRestore(defaultConfigFile());
        } catch (const std::exception& error) {
            fwprintf(stderr, L"The settings file was not changed: %hs\n", error.what());
        }
        if (restoreSettings()) announceSettings();
        wprintf(L"The original Windows taskbar settings are back, and Sashbar will not start when you sign in.\n");
    } else {
        fwprintf(stderr, L"Usage: sashbar [diagnose [buttons] | check <config.json> | attach <config.json> | startup on <config.json> | startup off | restore]\n");
        return 2;
    }
    return 0;
} catch (const winrt::hresult_error& error) {
    report(error.message().c_str(), argc < 2);
    return 1;
} catch (const std::exception& error) {
    report(winrt::to_hstring(error.what()).c_str(), argc < 2);
    return 1;
}
