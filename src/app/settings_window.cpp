#include "app/settings_window.h"

#include <initguid.h>
#include <commctrl.h>
#include <oleacc.h>
#include <uiautomation.h>
#include <winrt/base.h>

#include <algorithm>
#include <initializer_list>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "app/resource.h"
#include "app/startup.h"
#include "core/monitors.h"
#include "core/windows_settings.h"

namespace {

constexpr wchar_t kClass[] = L"Sashbar.Settings";
constexpr DWORD kStyle = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
constexpr int kContentWidth = 430;
constexpr int kMargin = 16;
constexpr int kLabelWidth = 190;
constexpr int kRow = 34;
constexpr int kFieldWidth = kContentWidth - kLabelWidth;
constexpr int kColumnGap = 32;
constexpr int kMaxSectionsInOneColumn = 3;
constexpr int kRestore = 10;
constexpr int kCheckbox = 11;
constexpr int kList = 12;
constexpr int kWidth = 13;
constexpr UINT_PTR kApplyTimer = 1;
constexpr UINT kApplyDelayMs = 500;

struct MonitorControls {
    std::wstring id;
    std::wstring name;
    HWND edge{};
    HWND width{};
};

struct WindowsChoice {
    WindowsSetting setting;
    HWND list{};
    LRESULT shown{};
};

struct Choices {
    bool enabled = false;
    std::vector<LRESULT> windows;
    bool operator==(const Choices&) const = default;
};

struct Settings {
    HWND window{};
    HFONT font{};
    HFONT heading{};
    HWND enabled{};
    HWND startup{};
    HWND perSetup{};
    HWND status{};
    HWND restore{};
    HWND mainPosition{};
    HWND focus{};
    winrt::com_ptr<IAccPropServices> accessibility;
    std::vector<MonitorControls> monitors;
    std::vector<WindowsChoice> windowsChoices;
    std::vector<std::wstring> displays;
    Config config;
    std::filesystem::path configFile;
    std::function<void(const Config&)> saved;
    std::wstring statusText;
    std::wstring problem;
    std::optional<Choices> beforeRestore;
    bool busy = false;
    int width = 0;
    int height = 0;
};

Settings settings;

int scaled(int value) { return MulDiv(value, static_cast<int>(GetDpiForWindow(settings.window)), 96); }

HWND add(const wchar_t* type, const wchar_t* text, DWORD style, int x, int y, int width, int height, int id = 0,
         DWORD extendedStyle = 0) {
    const HWND control = CreateWindowExW(extendedStyle, type, text, WS_CHILD | WS_VISIBLE | style, scaled(x), scaled(y),
                                         scaled(width), scaled(height), settings.window,
                                         reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), GetModuleHandleW(nullptr), nullptr);
    SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(settings.font), FALSE);
    return control;
}

void createFonts() {
    NONCLIENTMETRICSW metrics{sizeof(metrics)};
    SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0, GetDpiForWindow(settings.window));
    if (settings.font) DeleteObject(settings.font);
    if (settings.heading) DeleteObject(settings.heading);
    settings.font = CreateFontIndirectW(&metrics.lfMessageFont);
    metrics.lfMessageFont.lfWeight = FW_SEMIBOLD;
    settings.heading = CreateFontIndirectW(&metrics.lfMessageFont);
}

HWND addHeading(const std::wstring& text, int x, int y) {
    const HWND heading = add(WC_STATICW, text.c_str(), SS_NOPREFIX | SS_ENDELLIPSIS, x, y, kContentWidth, 20);
    SendMessageW(heading, WM_SETFONT, reinterpret_cast<WPARAM>(settings.heading), FALSE);
    return heading;
}

void addLabel(const wchar_t* text, int x, int y) { add(WC_STATICW, text, 0, x, y + 4, kLabelWidth, 20); }

void describe(HWND control, const std::wstring& label, const std::wstring& section) {
    if (settings.accessibility) {
        settings.accessibility->SetHwndPropStr(control, static_cast<DWORD>(OBJID_CLIENT), CHILDID_SELF, PROPID_ACC_NAME,
                                               (label + L", " + section).c_str());
    }
}

HWND addList(const wchar_t* label, std::initializer_list<const wchar_t*> names, const std::wstring& section, int x, int y) {
    addLabel(label, x, y);
    const HWND list = add(WC_COMBOBOXW, L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, x + kLabelWidth, y, kFieldWidth, 200, kList);
    describe(list, label, section);
    for (const wchar_t* name : names) SendMessageW(list, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(name));
    return list;
}

void showWindowsChoices() {
    for (auto& choice : settings.windowsChoices) {
        SendMessageW(choice.list, CB_SETCURSEL, readSetting(choice.setting), 0);
        choice.shown = SendMessageW(choice.list, CB_GETCURSEL, 0, 0);
    }
}

void addCombining(const WindowsSetting& setting, const std::wstring& section, int x, int y) {
    settings.windowsChoices.push_back(
        {setting, addList(L"Combine buttons, hide labels", {L"Always", L"When the taskbar is full", L"Never"}, section, x, y)});
}

int addMonitor(const MonitorInfo& monitor, const RECT& mainBounds, int x, int y) {
    const auto* const current = settings.config.find(monitor.id, settings.displays);
    const RECT& bounds = monitor.bounds;
    MonitorControls controls{monitor.id, (monitor.name.empty() ? L"Display" : monitor.name) + L", " +
                                             (monitor.primary ? L"main display" : placeBeside(bounds, mainBounds))};
    const std::wstring section = controls.name + L", " +
                                 std::to_wstring(bounds.right - bounds.left) + L" x " + std::to_wstring(bounds.bottom - bounds.top);
    addHeading(section, x, y);
    y += 26;

    if (monitor.primary) {
        settings.mainPosition = addList(L"Taskbar position", {L"Left", L"Top", L"Right", L"Bottom"}, section, x, y);
        settings.windowsChoices.push_back({kMainPosition, settings.mainPosition});
    } else {
        controls.edge = addList(L"Taskbar position", {L"Same as main display", L"Left", L"Top", L"Right", L"Bottom"}, section, x, y);
        const WPARAM selected = current && current->edge ? static_cast<WPARAM>(*current->edge) + 1 : 0;
        SendMessageW(controls.edge, CB_SETCURSEL, selected, 0);
    }
    y += kRow;

    const std::wstring label = L"Width when on a side (" + std::to_wstring(kMinSideBarWidth) + L" to " +
                               std::to_wstring(kMaxSideBarWidth) + L")";
    addLabel(label.c_str(), x, y);
    const std::wstring width = current && current->sideBarWidth ? std::to_wstring(*current->sideBarWidth) : L"";
    controls.width = add(WC_EDITW, width.c_str(), WS_TABSTOP | ES_NUMBER | ES_AUTOHSCROLL, x + kLabelWidth, y, kFieldWidth,
                         24, kWidth, WS_EX_CLIENTEDGE);
    describe(controls.width, label, section);
    SendMessageW(controls.width, EM_SETLIMITTEXT, 3, 0);
    SendMessageW(controls.width, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"Windows default"));
    settings.monitors.push_back(std::move(controls));
    y += kRow;

    if (monitor.primary) {
        addCombining(kMainCombining, section, x, y);
        y += kRow;
    }
    return y + 12;
}

int addOtherDisplays(int x, int y) {
    const std::wstring section = L"All other displays";
    addHeading(section, x, y);
    y += 26;
    addCombining(kOtherCombining, section, x, y);
    y += kRow;
    settings.windowsChoices.push_back(
        {kWindowsShownOn, addList(L"Show windows on",
                                  {L"All taskbars", L"Main taskbar and where open", L"Taskbar where open"}, section, x, y)});
    return y + kRow + 12;
}

int addSections(const std::vector<MonitorInfo>& monitors, size_t columns, int y) {
    const bool others = monitors.size() > 1;
    const size_t sections = monitors.size() + (others ? 1 : 0);
    const auto mainMonitor = std::find_if(monitors.begin(), monitors.end(), [](const auto& monitor) { return monitor.primary; });
    const RECT mainBounds = mainMonitor == monitors.end() ? RECT{} : mainMonitor->bounds;
    settings.width = static_cast<int>(columns) * (kContentWidth + kColumnGap) - kColumnGap;
    int top = y;
    int bottom = top;
    for (size_t i = 0; i < sections; ++i) {
        const size_t column = i % columns;
        if (column == 0) top = bottom;
        const int x = kMargin + static_cast<int>(column) * (kContentWidth + kColumnGap);
        bottom = std::max(bottom, i < monitors.size() ? addMonitor(monitors[i], mainBounds, x, top) : addOtherDisplays(x, top));
    }
    showWindowsChoices();
    return bottom;
}

void check(HWND box, bool on) { SendMessageW(box, BM_SETCHECK, on ? BST_CHECKED : BST_UNCHECKED, 0); }
bool isChecked(HWND box) { return SendMessageW(box, BM_GETCHECK, 0, 0) == BST_CHECKED; }

SIZE windowSize() {
    RECT frame{0, 0, scaled(settings.width + 2 * kMargin), scaled(settings.height)};
    AdjustWindowRectExForDpi(&frame, kStyle, FALSE, 0, GetDpiForWindow(settings.window));
    return {frame.right - frame.left, frame.bottom - frame.top};
}

std::wstring textOf(HWND control) {
    std::wstring text(static_cast<size_t>(GetWindowTextLengthW(control)) + 1, L'\0');
    text.resize(static_cast<size_t>(GetWindowTextW(control, text.data(), static_cast<int>(text.size()))));
    return text;
}

void updateStatus() {
    const std::wstring& text = settings.problem.empty() ? settings.statusText : settings.problem;
    if (textOf(settings.status) == text) return;
    SetWindowTextW(settings.status, text.c_str());
    NotifyWinEvent(EVENT_OBJECT_LIVEREGIONCHANGED, settings.status, OBJID_CLIENT, CHILDID_SELF);
}

void updateFields() {
    const bool enabled = isChecked(settings.enabled);
    const LRESULT mainPosition = SendMessageW(settings.mainPosition, CB_GETCURSEL, 0, 0);
    for (const auto& controls : settings.monitors) {
        const LRESULT selected = controls.edge ? SendMessageW(controls.edge, CB_GETCURSEL, 0, 0) : 0;
        const Edge edge = static_cast<Edge>(selected > 0 ? selected - 1 : mainPosition);
        if (controls.edge) EnableWindow(controls.edge, enabled);
        EnableWindow(controls.width, enabled && (edge == Edge::left || edge == Edge::right));
    }
    EnableWindow(settings.perSetup, enabled);
}

void layOut(const std::vector<MonitorInfo>& monitors, size_t columns) {
    while (const HWND child = GetWindow(settings.window, GW_CHILD)) DestroyWindow(child);
    settings.monitors.clear();
    settings.windowsChoices.clear();
    settings.mainPosition = nullptr;
    settings.width = static_cast<int>(columns) * (kContentWidth + kColumnGap) - kColumnGap;

    settings.enabled = add(WC_BUTTONW, L"&Use custom widths and separate positions", WS_TABSTOP | BS_AUTOCHECKBOX, kMargin, kMargin,
                           settings.width, 22, kCheckbox);
    check(settings.enabled, settings.config.enabled);
    settings.status = add(WC_STATICW, settings.statusText.c_str(), SS_NOPREFIX, kMargin, kMargin + 26, settings.width, 52);
    if (settings.accessibility) {
        VARIANT polite{};
        polite.vt = VT_I4;
        polite.lVal = Polite;
        settings.accessibility->SetHwndProp(settings.status, static_cast<DWORD>(OBJID_CLIENT), CHILDID_SELF, LiveSetting_Property_GUID, polite);
    }

    int y = addSections(monitors, columns, kMargin + 88);
    settings.perSetup = add(WC_BUTTONW, L"Remember a separate layout for each set of &displays", WS_TABSTOP | BS_AUTOCHECKBOX,
                            kMargin, y, settings.width, 22, kCheckbox);
    check(settings.perSetup, settings.config.layoutPerSetup);
    y += 28;
    settings.startup = add(WC_BUTTONW, L"&Start when I sign in, so custom widths and positions return", WS_TABSTOP | BS_AUTOCHECKBOX,
                           kMargin, y, settings.width, 22, kCheckbox);
    check(settings.startup, startsWithWindows());
    y += 38;
    settings.restore = add(WC_BUTTONW, L"&Restore original taskbar", WS_TABSTOP, kMargin, y, 180, 28, kRestore);
    add(WC_BUTTONW, L"&Close", WS_TABSTOP, kMargin + settings.width - 88, y, 88, 28, IDCANCEL);
    settings.height = y + 28 + kMargin;
}

RECT workArea() {
    MONITORINFO monitor{sizeof(monitor)};
    GetMonitorInfoW(MonitorFromWindow(settings.window, MONITOR_DEFAULTTOPRIMARY), &monitor);
    return monitor.rcWork;
}

void build() {
    settings.busy = true;
    settings.beforeRestore.reset();
    settings.problem.clear();
    createFonts();
    const auto monitors = listMonitors();
    settings.displays = displayIds(monitors);
    const RECT work = workArea();
    layOut(monitors, monitors.size() >= kMaxSectionsInOneColumn ? 2 : 1);
    if (monitors.size() > 1 && windowSize().cy > work.bottom - work.top) layOut(monitors, 2);
    updateFields();
    settings.focus = GetNextDlgTabItem(settings.window, nullptr, FALSE);
    if (GetFocus() == settings.window) SetFocus(settings.focus);
    settings.busy = false;
}

void resize() {
    const SIZE size = windowSize();
    SetWindowPos(settings.window, nullptr, 0, 0, size.cx, size.cy, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}

bool readControls(Config& config, std::vector<MonitorConfig>& layout) {
    settings.problem.clear();
    config.enabled = isChecked(settings.enabled);
    config.layoutPerSetup = isChecked(settings.perSetup);
    const bool turnedOff = settings.config.layoutPerSetup && !config.layoutPerSetup;
    bool changed = false;
    for (const auto& controls : settings.monitors) {
        const auto* const previous = settings.config.find(controls.id, settings.displays);
        MonitorConfig monitor = previous ? *previous : MonitorConfig{controls.id};
        if (controls.edge) {
            const LRESULT selected = SendMessageW(controls.edge, CB_GETCURSEL, 0, 0);
            monitor.edge = selected > 0 ? std::optional(static_cast<Edge>(selected - 1)) : std::nullopt;
        }
        const std::wstring text = textOf(controls.width);
        const int width = _wtoi(text.c_str());
        if (text.empty()) {
            monitor.sideBarWidth.reset();
        } else if (width >= kMinSideBarWidth && width <= kMaxSideBarWidth) {
            monitor.sideBarWidth = width;
        } else {
            settings.problem = L"Width " + text + L" was not applied (" + controls.name + L"). Enter a number from " +
                               std::to_wstring(kMinSideBarWidth) + L" to " + std::to_wstring(kMaxSideBarWidth) +
                               L", or leave it empty for the Windows default.";
        }
        layout.push_back(monitor);
        const bool differs = monitor != (previous ? *previous : MonitorConfig{controls.id});
        changed |= differs;
        if (!differs && !turnedOff) continue;
        const auto saved = std::find_if(config.monitors.begin(), config.monitors.end(),
                                        [&](const auto& other) { return other.id == controls.id; });
        if (saved != config.monitors.end()) *saved = std::move(monitor);
        else if (monitor.edge || monitor.sideBarWidth) config.monitors.push_back(std::move(monitor));
    }
    return changed;
}

bool changeWindowsSettings() {
    bool changed = false;
    for (const auto& choice : settings.windowsChoices) {
        const LRESULT selected = SendMessageW(choice.list, CB_GETCURSEL, 0, 0);
        if (selected != choice.shown) changed |= changeSetting(choice.setting, static_cast<DWORD>(selected));
    }
    if (changed) announceSettings();
    showWindowsChoices();
    return changed;
}

void rememberForUndo(std::optional<Choices> choices) {
    settings.beforeRestore = std::move(choices);
    SetWindowTextW(settings.restore, settings.beforeRestore ? L"&Undo restore" : L"&Restore original taskbar");
}

void rememberSetup(Config& config, const std::vector<MonitorConfig>& layout, bool layoutChanged) {
    const bool turnedOn = config.layoutPerSetup && !settings.config.layoutPerSetup;
    const auto main = std::find_if(settings.windowsChoices.begin(), settings.windowsChoices.end(),
                                   [](const auto& choice) { return choice.setting.name == kMainPosition.name; });
    if (main == settings.windowsChoices.end()) return;
    const LRESULT selected = SendMessageW(main->list, CB_GETCURSEL, 0, 0);
    if (!turnedOn && !layoutChanged && selected == main->shown) return;
    config.remember(settings.displays, selected >= 0 ? std::optional(static_cast<Edge>(selected)) : std::nullopt, layout);
}

void applyChanges() {
    KillTimer(settings.window, kApplyTimer);
    Config config = settings.config;
    std::vector<MonitorConfig> layout;
    const bool layoutChanged = readControls(config, layout);
    rememberSetup(config, layout, layoutChanged);
    updateStatus();
    updateFields();
    const bool startup = isChecked(settings.startup);
    const bool startupChanged = startup != startsWithWindows();
    const bool configChanged = config != settings.config;
    if (configChanged || startupChanged) {
        std::filesystem::create_directories(settings.configFile.parent_path());
        saveConfig(settings.configFile, config);
        settings.config = config;
    }
    if (configChanged) {
        showStatus(L"Applying.");
        settings.saved(config);
    }
    const bool windowsChanged = changeWindowsSettings();
    if (startupChanged) {
        if (startup) startWithWindows(settings.configFile);
        else stopStartingWithWindows();
    }
    if (configChanged || windowsChanged) rememberForUndo({});
}

Choices currentChoices() {
    Choices choices{isChecked(settings.enabled)};
    for (const auto& choice : settings.windowsChoices) choices.windows.push_back(choice.shown);
    return choices;
}

void restoreOrUndo() {
    if (const auto before = settings.beforeRestore) {
        check(settings.enabled, before->enabled);
        for (size_t i = 0; i < before->windows.size(); ++i) {
            SendMessageW(settings.windowsChoices[i].list, CB_SETCURSEL, static_cast<WPARAM>(before->windows[i]), 0);
        }
        applyChanges();
        return;
    }
    applyChanges();
    const Choices before = currentChoices();
    check(settings.enabled, false);
    applyChanges();
    if (restoreSettings()) announceSettings();
    showWindowsChoices();
    updateFields();
    if (before != currentChoices()) rememberForUndo(before);
}

void run(void (*action)()) {
    if (settings.busy) return;
    settings.busy = true;
    std::wstring detail;
    try {
        action();
    } catch (const winrt::hresult_error& error) {
        detail = error.message();
    } catch (const std::exception& error) {
        detail = winrt::to_hstring(error.what());
    }
    if (!detail.empty()) {
        MessageBoxW(settings.window, (L"Sashbar could not apply this change. The window now shows the settings in use.\n\nDetails: " + detail).c_str(),
                    L"Sashbar", MB_ICONERROR);
        build();
        updateStatus();
    }
    settings.busy = false;
}

void applySoon() { SetTimer(settings.window, kApplyTimer, kApplyDelayMs, nullptr); }

void rebuild() {
    run(applyChanges);
    build();
    resize();
}

void close() {
    const bool alreadyShown = !settings.problem.empty();
    run(applyChanges);
    if (settings.problem.empty() || alreadyShown) DestroyWindow(settings.window);
}

void handleCommand(int id, int event) {
    if (id == IDOK) run(applyChanges);
    if (id == IDCANCEL) close();
    if (id == kRestore) run(restoreOrUndo);
    if (id == kCheckbox && event == BN_CLICKED) run(applyChanges);
    if (id == kList && event == CBN_SELCHANGE && !settings.busy) applySoon();
    if (id == kWidth && event == EN_KILLFOCUS) run(applyChanges);
}

LRESULT CALLBACK settingsProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
        case WM_COMMAND:
            handleCommand(LOWORD(wParam), HIWORD(wParam));
            return 0;
        case WM_CLOSE:
            close();
            return 0;
        case WM_TIMER:
            if (SendMessageW(GetFocus(), CB_GETDROPPEDSTATE, 0, 0)) applySoon();
            else run(applyChanges);
            return 0;
        case WM_ACTIVATE:
            if (LOWORD(wParam) == WA_INACTIVE) {
                if (const HWND focus = GetFocus(); IsChild(window, focus)) settings.focus = focus;
            } else if (!settings.busy) {
                run(applyChanges);
                showWindowsChoices();
                updateFields();
            }
            break;
        case WM_SETFOCUS:
            SetFocus(IsChild(window, settings.focus) ? settings.focus : GetNextDlgTabItem(window, nullptr, FALSE));
            return 0;
        case WM_CTLCOLORSTATIC:
            SetBkMode(reinterpret_cast<HDC>(wParam), TRANSPARENT);
            return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_WINDOW));
        case WM_DPICHANGED: {
            const RECT& area = *reinterpret_cast<const RECT*>(lParam);
            SetWindowPos(window, nullptr, area.left, area.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            rebuild();
            return 0;
        }
        case WM_DISPLAYCHANGE:
            rebuild();
            return 0;
        case WM_DESTROY:
            settings.window = nullptr;
            return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

}

void showSettings(const Config& config, const std::filesystem::path& configFile, const wchar_t* status,
                  std::function<void(const Config&)> saved) {
    if (settings.window) {
        ShowWindow(settings.window, SW_RESTORE);
        SetForegroundWindow(settings.window);
        return;
    }
    const HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSW windowClass{};
    windowClass.hInstance = instance;
    windowClass.lpszClassName = kClass;
    windowClass.lpfnWndProc = settingsProc;
    windowClass.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(kAppIcon));
    RegisterClassW(&windowClass);

    settings.config = config;
    settings.configFile = configFile;
    settings.saved = std::move(saved);
    settings.statusText = status;
    settings.accessibility = winrt::try_create_instance<IAccPropServices>(CLSID_AccPropServices);
    settings.busy = true;
    settings.window = CreateWindowExW(0, kClass, L"Sashbar settings", kStyle, CW_USEDEFAULT, CW_USEDEFAULT, 0, 0, nullptr,
                                      nullptr, instance, nullptr);
    if (!settings.window) winrt::throw_last_error();
    build();
    const SIZE size = windowSize();
    const RECT work = workArea();
    SetWindowPos(settings.window, nullptr, std::max(work.left, work.left + (work.right - work.left - size.cx) / 2),
                 std::max(work.top, work.top + (work.bottom - work.top - size.cy) / 2), size.cx, size.cy, SWP_NOZORDER);
    ShowWindow(settings.window, SW_SHOW);
    SetForegroundWindow(settings.window);
    SetFocus(GetNextDlgTabItem(settings.window, nullptr, FALSE));
}

void showStatus(const wchar_t* status) {
    settings.statusText = status;
    if (settings.window) updateStatus();
}

void refreshSettings() {
    if (settings.window) rebuild();
}

bool settingsOpen() { return settings.window; }

bool isSettingsMessage(MSG& message) { return settings.window && IsDialogMessageW(settings.window, &message); }
