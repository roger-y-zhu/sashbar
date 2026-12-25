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

#include "app/extras_dialog.h"
#include "app/resource.h"
#include "app/scroll_view.h"
#include "app/see_through_dialog.h"
#include "app/startup.h"
#include "core/monitors.h"
#include "core/shared_state.h"
#include "core/taskbar_rules.h"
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
constexpr int kExtras = 40;
constexpr int kSeeThrough = 41;
constexpr int kCheckbox = 11;
constexpr int kList = 12;
constexpr int kWidth = 13;
constexpr int kHide = 16;
constexpr int kRestart = 17;
constexpr int kStartup = 18;
constexpr int kFloating = 19;
constexpr int kRestartWidth = 130;
constexpr int kStatusHeight = 48;
constexpr UINT_PTR kApplyTimer = 1;
constexpr UINT kApplyDelayMs = 500;
constexpr UINT_PTR kMoveTimer = 2;
constexpr UINT kMoveDelayMs = 2500;
constexpr wchar_t kCannotMove[] = L"This PC cannot move its taskbar yet. Try Windows Update.";

struct MonitorControls {
    std::wstring id;
    std::wstring name;
    bool primary = false;
    HWND autoHide{};
    HWND floating{};
    HWND edge{};
    HWND width{};
    HWND combine{};
};

struct WindowsChoice {
    WindowsSetting setting;
    HWND list{};
    LRESULT shown{};
};

struct Choices {
    bool enabled = false;
    DWORD alignment = 0;
    std::vector<LRESULT> windows;
    DWORD seconds = 0;
    MouseShortcuts mouse;
    Extras extras;
    bool autoHide = false;
    std::vector<std::pair<std::wstring, AutoHide>> hidingByDisplay;
    bool hiding = false;
    bool startup = false;
    bool operator==(const Choices&) const = default;
};

struct Settings {
    HWND window{};
    HFONT font{};
    HFONT heading{};
    HWND enabled{};
    HWND startup{};
    HWND status{};
    HWND restore{};
    HWND restart{};
    HWND mainPosition{};
    HWND focus{};
    winrt::com_ptr<IAccPropServices> accessibility;
    std::vector<MonitorControls> monitors;
    std::vector<WindowsChoice> windowsChoices;
    Config config;
    std::filesystem::path configFile;
    std::function<void(const Config&)> saved;
    std::wstring statusText;
    std::wstring problem;
    std::optional<Choices> beforeRestore;
    ExtrasChoices requested;
    std::vector<MonitorInfo> displays;
    MoveCheck moving;
    bool busy = false;
    bool offerRestart = false;
    int width = 0;
    int height = 0;
    ScrollView view;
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

void check(HWND box, bool on) { SendMessageW(box, BM_SETCHECK, on ? BST_CHECKED : BST_UNCHECKED, 0); }
bool isChecked(HWND box) { return SendMessageW(box, BM_GETCHECK, 0, 0) == BST_CHECKED; }

DWORD mainEdgeSetting() {
    return settings.moving.ignored() ? static_cast<DWORD>(Edge::bottom) : readSetting(kMainPosition);
}

void showChoice(WindowsChoice& choice) {
    const DWORD value = choice.list == settings.mainPosition ? mainEdgeSetting() : readSetting(choice.setting);
    SendMessageW(choice.list, CB_SETCURSEL, value, 0);
    choice.shown = SendMessageW(choice.list, CB_GETCURSEL, 0, 0);
}

void showWindowsChoices() {
    for (auto& choice : settings.windowsChoices) showChoice(choice);
}

HWND mainHidingBox() {
    for (const auto& controls : settings.monitors) {
        if (controls.primary) return controls.autoHide;
    }
    return nullptr;
}

void showAutoHide() {
    const bool enabled = isChecked(settings.enabled);
    auto mainBars = listTaskbars();
    std::erase_if(mainBars, [](const auto& bar) {
        return std::ranges::none_of(settings.displays, [&](const auto& monitor) {
            return monitor.primary && monitor.handle == bar.monitor;
        });
    });
    const bool main = showsHiding(mainHiding(settings.config, settings.displays).value_or(false), isAutoHideOn(),
                                  mainBars);
    for (const auto& controls : settings.monitors) {
        const auto* const saved = settings.config.find(controls.id);
        const bool own = !controls.primary && enabled && saved && saved->autoHide;
        check(controls.autoHide, own ? *saved->autoHide == AutoHide::always : main);
    }
}

void addCombining(const WindowsSetting& setting, const std::wstring& section, int x, int y) {
    settings.windowsChoices.push_back(
        {setting, addList(L"Combine buttons, hide labels", {L"Always", L"When the taskbar is full", L"Never"}, section, x, y)});
}

std::wstring displayName(const MonitorInfo& monitor, const RECT& mainBounds) {
    return (monitor.name.empty() ? L"Display" : monitor.name) + L", " +
           (monitor.primary ? L"main display" : placeBeside(monitor.bounds, mainBounds));
}

RECT mainBoundsOf(const std::vector<MonitorInfo>& monitors) {
    const auto found = std::find_if(monitors.begin(), monitors.end(), [](const auto& monitor) { return monitor.primary; });
    return found == monitors.end() ? RECT{} : found->bounds;
}

int addMonitor(const MonitorInfo& monitor, bool severalOthers, const RECT& mainBounds, int x, int y) {
    const auto* const current = settings.config.find(monitor.id);
    const RECT& bounds = monitor.bounds;
    MonitorControls controls{monitor.id, displayName(monitor, mainBounds), monitor.primary};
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

    const std::wstring label = L"Side width (" + std::to_wstring(kMinSideBarWidth) + L" to " +
                               std::to_wstring(kMaxSideBarWidth) + L")";
    addLabel(label.c_str(), x, y);
    const std::wstring width = current && current->sideBarWidth ? std::to_wstring(*current->sideBarWidth) : L"";
    controls.width = add(WC_EDITW, width.c_str(), WS_TABSTOP | ES_NUMBER | ES_AUTOHSCROLL, x + kLabelWidth, y, kFieldWidth,
                         24, kWidth, WS_EX_CLIENTEDGE);
    describe(controls.width, label, section);
    SendMessageW(controls.width, EM_SETLIMITTEXT, 3, 0);
    SendMessageW(controls.width, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"Windows default"));
    y += kRow;

    if (!monitor.primary && (severalOthers || (current && current->combine))) {
        controls.combine = addList(L"Combine buttons, hide labels",
                                   {L"Same as other displays", L"Always", L"When the taskbar is full", L"Never"}, section, x, y);
        const WPARAM selected = current && current->combine ? static_cast<WPARAM>(*current->combine) + 1 : 0;
        SendMessageW(controls.combine, CB_SETCURSEL, selected, 0);
        y += kRow;
    }
    settings.monitors.push_back(std::move(controls));

    if (monitor.primary) {
        addCombining(kMainCombining, section, x, y);
        y += kRow;
    }
    const HWND hide = add(WC_BUTTONW, L"Auto-hide", WS_TABSTOP | BS_AUTOCHECKBOX, x, y, kFieldWidth, 22, kHide);
    describe(hide, L"Auto-hide", section);
    settings.monitors.back().autoHide = hide;
    y += 28;
    const HWND floating = add(WC_BUTTONW, L"Floating", WS_TABSTOP | BS_AUTOCHECKBOX, x, y, kFieldWidth, 22, kFloating);
    describe(floating, L"Floating", section);
    check(floating, current && current->floating);
    settings.monitors.back().floating = floating;
    y += 28;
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
    const RECT mainBounds = mainBoundsOf(monitors);
    int top = y;
    int bottom = top;
    for (size_t i = 0; i < sections; ++i) {
        const size_t column = i % columns;
        if (column == 0) top = bottom;
        const int x = kMargin + static_cast<int>(column) * (kContentWidth + kColumnGap);
        bottom = std::max(bottom, i < monitors.size() ? addMonitor(monitors[i], monitors.size() > 2, mainBounds, x, top)
                                                      : addOtherDisplays(x, top));
    }
    showWindowsChoices();
    return bottom;
}

std::wstring textOf(HWND control) {
    std::wstring text(static_cast<size_t>(GetWindowTextLengthW(control)) + 1, L'\0');
    text.resize(static_cast<size_t>(GetWindowTextW(control, text.data(), static_cast<int>(text.size()))));
    return text;
}

std::wstring currentStatus() {
    const std::wstring& status = settings.statusText;
    if (!settings.moving.ignored()) return status;
    if (status.starts_with(L"Unavailable")) return std::wstring(kCannotMove) + L" Custom changes are off too.";
    const bool fine = status.starts_with(L"On.") || status.starts_with(L"Ready") || status.starts_with(L"Off.");
    return fine ? std::wstring(kCannotMove) : status;
}

void showRestartButton() {
    const bool shown = (GetWindowLongPtrW(settings.restart, GWL_STYLE) & WS_VISIBLE) != 0;
    if (shown == settings.offerRestart) return;
    const int width = settings.offerRestart ? settings.width - kRestartWidth - 8 : settings.width;
    SetWindowPos(settings.status, nullptr, 0, 0, scaled(width), scaled(kStatusHeight), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    if (!settings.offerRestart && GetFocus() == settings.restart) SetFocus(settings.enabled);
    ShowWindow(settings.restart, settings.offerRestart ? SW_SHOWNA : SW_HIDE);
}

void updateStatus() {
    showRestartButton();
    const std::wstring text = !settings.problem.empty() ? settings.problem : currentStatus();
    if (textOf(settings.status) == text) return;
    SetWindowTextW(settings.status, text.c_str());
    NotifyWinEvent(EVENT_OBJECT_LIVEREGIONCHANGED, settings.status, OBJID_CLIENT, CHILDID_SELF);
}

void updateFields() {
    const bool enabled = isChecked(settings.enabled);
    const bool movable = !settings.moving.ignored();
    EnableWindow(settings.mainPosition, movable);
    const LRESULT mainPosition = SendMessageW(settings.mainPosition, CB_GETCURSEL, 0, 0);
    for (const auto& controls : settings.monitors) {
        EnableWindow(controls.autoHide, enabled || (controls.primary && mainPosition == static_cast<LRESULT>(Edge::bottom)));
        const LRESULT selected = controls.edge ? SendMessageW(controls.edge, CB_GETCURSEL, 0, 0) : 0;
        const Edge edge = static_cast<Edge>(selected > 0 ? selected - 1 : mainPosition);
        if (controls.edge) EnableWindow(controls.edge, enabled && movable);
        if (controls.combine) EnableWindow(controls.combine, enabled);
        EnableWindow(controls.floating, enabled);
        EnableWindow(controls.width, enabled && movable && (edge == Edge::left || edge == Edge::right));
    }
}

void layOut(size_t columns) {
    const auto& monitors = settings.displays;
    while (const HWND child = GetWindow(settings.window, GW_CHILD)) DestroyWindow(child);
    settings.monitors.clear();
    settings.windowsChoices.clear();
    settings.mainPosition = nullptr;
    settings.width = static_cast<int>(columns) * (kContentWidth + kColumnGap) - kColumnGap;

    settings.enabled = add(WC_BUTTONW, L"&Use custom widths, positions and extras", WS_TABSTOP | BS_AUTOCHECKBOX, kMargin, kMargin,
                           settings.width, 22, kCheckbox);
    check(settings.enabled, settings.config.enabled);
    settings.status = add(WC_STATICW, settings.statusText.c_str(), SS_NOPREFIX, kMargin, kMargin + 26, settings.width, kStatusHeight);
    settings.restart = add(WC_BUTTONW, L"Restart &Explorer", WS_TABSTOP, kMargin + settings.width - kRestartWidth, kMargin + 30,
                           kRestartWidth, 28, kRestart);
    ShowWindow(settings.restart, SW_HIDE);
    if (settings.accessibility) {
        VARIANT polite{};
        polite.vt = VT_I4;
        polite.lVal = Polite;
        settings.accessibility->SetHwndProp(settings.status, static_cast<DWORD>(OBJID_CLIENT), CHILDID_SELF, LiveSetting_Property_GUID, polite);
    }

    int y = addSections(monitors, columns, kMargin + 80);
    showAutoHide();
    settings.startup = add(WC_BUTTONW, L"&Start when I sign in", WS_TABSTOP | BS_AUTOCHECKBOX,
                           kMargin, y, settings.width, 22, kStartup);
    check(settings.startup, startsWithWindows());
    y += 38;
    settings.restore = add(WC_BUTTONW, L"&Restore original taskbar", WS_TABSTOP, kMargin, y, 160, 28, kRestore);
    add(WC_BUTTONW, L"E&xtras...", WS_TABSTOP, kMargin + 166, y, 72, 28, kExtras);
    add(WC_BUTTONW, L"See-throug&h...", WS_TABSTOP, kMargin + 244, y, 94, 28, kSeeThrough);
    add(WC_BUTTONW, L"&Close", WS_TABSTOP, kMargin + settings.width - 88, y, 88, 28, IDCANCEL);
    settings.height = y + 28 + kMargin;
}

RECT workArea() {
    MONITORINFO monitor{sizeof(monitor)};
    GetMonitorInfoW(MonitorFromWindow(settings.window, MONITOR_DEFAULTTOPRIMARY), &monitor);
    return monitor.rcWork;
}

void watchMove() {
    settings.moving.restart();
    SetTimer(settings.window, kMoveTimer, kMoveDelayMs, nullptr);
}

std::optional<Edge> mainBarEdge() {
    const HWND main = FindWindowW(L"Shell_TrayWnd", nullptr);
    for (const auto& bar : listTaskbars()) {
        if (bar.window == main) return bar.edge;
    }
    return std::nullopt;
}

void checkMove() {
    KillTimer(settings.window, kMoveTimer);
    showAutoHide();
    const bool ignored = settings.moving.ignored();
    if (settings.moving.observe(readSetting(kMainPosition), mainBarEdge())) {
        announceSettings();
        SetTimer(settings.window, kMoveTimer, kMoveDelayMs, nullptr);
    }
    if (ignored == settings.moving.ignored()) return;
    for (auto& choice : settings.windowsChoices) {
        if (choice.list == settings.mainPosition) showChoice(choice);
    }
    updateStatus();
    updateFields();
    if (const HWND focus = GetFocus(); IsChild(settings.window, focus) && !IsWindowEnabled(focus)) {
        SetFocus(GetNextDlgTabItem(settings.window, nullptr, FALSE));
    }
}

void build() {
    settings.busy = true;
    settings.beforeRestore.reset();
    settings.problem.clear();
    createFonts();
    const POINT scrolled = settings.view.offset;
    settings.view.offset = {};
    settings.displays = listMonitors();
    const size_t count = settings.displays.size();
    const RECT work = workArea();
    const bool roomForTwo = scaled(2 * kContentWidth + kColumnGap + 2 * kMargin) < work.right - work.left;
    layOut(roomForTwo && count >= kMaxSectionsInOneColumn ? 2 : 1);
    if (roomForTwo && count > 1 && scaled(settings.height) > work.bottom - work.top) layOut(2);
    updateFields();
    updateStatus();
    fitScrolling(settings.window, settings.view, {scaled(settings.width + 2 * kMargin), scaled(settings.height)});
    scrollTo(settings.window, settings.view, scrolled);
    watchMove();
    settings.focus = GetNextDlgTabItem(settings.window, nullptr, FALSE);
    if (GetFocus() == settings.window) SetFocus(settings.focus);
    settings.busy = false;
}

void readControls(Config& config) {
    settings.problem.clear();
    config.enabled = isChecked(settings.enabled);
    for (const auto& controls : settings.monitors) {
        const auto* const previous = settings.config.find(controls.id);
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
            settings.problem = L"Width " + text + L" not applied (" + controls.name + L"). Use " +
                               std::to_wstring(kMinSideBarWidth) + L" to " + std::to_wstring(kMaxSideBarWidth) +
                               L", or leave it empty.";
        }
        if (controls.combine) {
            const LRESULT selected = SendMessageW(controls.combine, CB_GETCURSEL, 0, 0);
            monitor.combine = selected > 0 ? std::optional(static_cast<Combine>(selected - 1)) : std::nullopt;
        }
        monitor.floating = isChecked(controls.floating);
        const bool differs = monitor != (previous ? *previous : MonitorConfig{controls.id});
        if (!differs) continue;
        const auto saved = std::find_if(config.monitors.begin(), config.monitors.end(),
                                        [&](const auto& other) { return other.id == controls.id; });
        if (saved != config.monitors.end()) *saved = std::move(monitor);
        else if (monitor != MonitorConfig{controls.id}) config.monitors.push_back(std::move(monitor));
    }
}

bool changeWindowsSettings() {
    bool changed = false;
    for (const auto& choice : settings.windowsChoices) {
        const LRESULT selected = SendMessageW(choice.list, CB_GETCURSEL, 0, 0);
        if (selected != choice.shown) changed |= changeSetting(choice.setting, static_cast<DWORD>(selected));
    }
    if (changed) {
        announceSettings();
        watchMove();
    }
    showWindowsChoices();
    return changed;
}

void rememberForUndo(std::optional<Choices> choices) {
    settings.beforeRestore = std::move(choices);
    SetWindowTextW(settings.restore, settings.beforeRestore ? L"&Undo restore" : L"&Restore original taskbar");
}

void store(const Config& config) {
    std::filesystem::create_directories(settings.configFile.parent_path());
    saveConfig(settings.configFile, config);
    settings.config = config;
}

void apply(const Config& config) {
    showStatus(L"Applying.");
    settings.saved(config);
}

void commit(const Config& config) {
    store(config);
    apply(config);
}

void forgetUndo() { rememberForUndo({}); }

std::vector<std::pair<std::wstring, AutoHide>> savedHidingByDisplay() {
    std::vector<std::pair<std::wstring, AutoHide>> saved;
    for (const auto& monitor : settings.config.monitors) {
        if (monitor.autoHide) saved.emplace_back(monitor.id, *monitor.autoHide);
    }
    return saved;
}

void chooseHiding(bool all, const std::vector<std::pair<std::wstring, AutoHide>>& byDisplay) {
    Config config = settings.config;
    holdRestore(config);
    config.autoHide = all;
    for (const auto& [id, hide] : byDisplay) entryFor(config, id).autoHide = hide;
    if (config != settings.config) commit(config);
}

void applyChanges() {
    KillTimer(settings.window, kApplyTimer);
    Config config = settings.config;
    readControls(config);
    updateStatus();
    updateFields();
    showAutoHide();
    const bool configChanged = config != settings.config;
    if (configChanged) {
        store(config);
        apply(config);
    }
    const bool windowsChanged = changeWindowsSettings();
    if (configChanged || windowsChanged) forgetUndo();
}

void changeStartup() {
    applyChanges();
    if (isChecked(settings.startup)) {
        store(settings.config);
        startWithWindows(settings.configFile);
    } else {
        stopStartingWithWindows();
    }
    forgetUndo();
}

void applyMouse(const MouseShortcuts& mouse) {
    if (mouse == settings.config.mouse) return;
    Config config = settings.config;
    config.mouse = mouse;
    commit(config);
    forgetUndo();
}

void applyExtras() {
    applyMouse(settings.requested.mouse);
    Config config = settings.config;
    config.extras = settings.requested.extras;
    if (config != settings.config) {
        commit(config);
        forgetUndo();
    }
    if (changeSetting(kClockSeconds, settings.requested.seconds ? 1 : 0)) {
        announceSettings();
        forgetUndo();
    }
}

ExtrasChoices extrasInUse() {
    return {settings.config.extras, readSetting(kClockSeconds) != 0, settings.config.mouse};
}

Choices currentChoices() {
    Choices choices{isChecked(settings.enabled), readSetting(kAlignment)};
    choices.autoHide = settings.config.autoHide;
    choices.hidingByDisplay = savedHidingByDisplay();
    choices.hiding = isAutoHideOn();
    choices.seconds = readSetting(kClockSeconds);
    choices.mouse = settings.config.mouse;
    choices.extras = settings.config.extras;
    for (const auto& choice : settings.windowsChoices) choices.windows.push_back(choice.shown);
    choices.startup = isChecked(settings.startup);
    return choices;
}

void setWindowsHiding(bool hide) {
    if (!hide || mainEdgeSetting() == static_cast<DWORD>(Edge::bottom)) changeAutoHide(hide);
}

void changeHiding() {
    const bool enabled = isChecked(settings.enabled);
    const HWND main = mainHidingBox();
    const bool mainHides = main && isChecked(main);
    std::vector<std::pair<std::wstring, bool>> clicked;
    for (const auto& controls : settings.monitors) {
        if (enabled || controls.primary) clicked.emplace_back(controls.id, isChecked(controls.autoHide));
    }
    applyChanges();
    Config config = settings.config;
    for (const auto& [id, hide] : clicked) {
        if (!id.empty()) entryFor(config, id).autoHide = hide ? AutoHide::always : AutoHide::never;
    }
    const auto hides = [](const auto& display) { return display.second; };
    if (std::ranges::all_of(clicked, hides)) config.autoHide = true;
    if (std::ranges::none_of(clicked, hides)) config.autoHide = false;
    if (config != settings.config) commit(config);
    setWindowsHiding(mainHides);
    showAutoHide();
    forgetUndo();
}

void restoreOrUndo() {
    if (const auto before = settings.beforeRestore) {
        check(settings.enabled, before->enabled);
        if (changeSetting(kAlignment, before->alignment)) announceSettings();
        for (size_t i = 0; i < before->windows.size(); ++i) {
            SendMessageW(settings.windowsChoices[i].list, CB_SETCURSEL, static_cast<WPARAM>(before->windows[i]), 0);
        }
        applyChanges();
        chooseHiding(before->autoHide, before->hidingByDisplay);
        setWindowsHiding(before->hiding);
        settings.requested = {before->extras, before->seconds != 0, before->mouse};
        applyExtras();
        showAutoHide();
        check(settings.startup, before->startup);
        changeStartup();
        rememberForUndo({});
        updateFields();
        return;
    }
    applyChanges();
    const Choices before = currentChoices();
    check(settings.enabled, false);
    applyChanges();
    chooseHiding(false, {});
    settings.requested = {{}, readSetting(kClockSeconds) != 0, {}};
    applyExtras();
    if (restoreSettings()) announceSettings();
    check(settings.startup, false);
    stopStartingWithWindows();
    showWindowsChoices();
    showAutoHide();
    updateFields();
    if (before != currentChoices()) rememberForUndo(before);
}

template <class Action>
void run(Action action) {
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
        MessageBoxW(settings.window, (L"Sashbar could not apply this change.\n\nDetails: " + detail).c_str(),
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
}

void close() {
    const bool alreadyShown = !settings.problem.empty();
    run(applyChanges);
    if (settings.problem.empty() || alreadyShown) DestroyWindow(settings.window);
}

void showExtras() {
    run(applyChanges);
    editExtras(settings.window, extrasInUse(), [](ExtrasChoices& choices) {
        settings.requested = choices;
        run(applyExtras);
        choices = extrasInUse();
    });
}

void applyLook(const DisplayLook& look) {
    Config config = settings.config;
    MonitorConfig& entry = entryFor(config, look.id);
    entry.seeThrough = look.strength > 0 ? std::optional(look.strength) : std::nullopt;
    entry.solidWhenMaximised = look.solidWhenMaximised;
    commit(config);
    forgetUndo();
}

void showSeeThrough() {
    run(applyChanges);
    std::vector<DisplayLook> looks;
    for (const auto& monitor : settings.displays) {
        const auto* const current = settings.config.find(monitor.id);
        looks.push_back({monitor.id, displayName(monitor, mainBoundsOf(settings.displays)),
                         current ? current->seeThrough.value_or(0) : 0, current && current->solidWhenMaximised});
    }
    editSeeThrough(settings.window, std::move(looks), [](DisplayLook& look) {
        run([&] { applyLook(look); });
        const auto* const current = settings.config.find(look.id);
        look.strength = current ? current->seeThrough.value_or(0) : 0;
        look.solidWhenMaximised = current && current->solidWhenMaximised;
    });
}

void handleCommand(int id, int event) {
    if (id == kExtras) showExtras();
    if (id == kSeeThrough) showSeeThrough();
    if (id == IDOK) run(applyChanges);
    if (id == IDCANCEL) close();
    if (id == kRestart && event == BN_CLICKED) {
        run(applyChanges);
        if (const HWND app = FindWindowW(kAppClass, nullptr)) PostMessageW(app, WM_COMMAND, kCommandRestartExplorer, 0);
    }
    if (id == kRestore) run(restoreOrUndo);
    if (id == kHide && event == BN_CLICKED) run(changeHiding);
    if (id == kCheckbox && event == BN_CLICKED) run(applyChanges);
    if (id == kStartup && event == BN_CLICKED) run(changeStartup);
    if (id == kFloating && event == BN_CLICKED) run(applyChanges);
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
            if (wParam == kMoveTimer) run(checkMove);
            else if (SendMessageW(GetFocus(), CB_GETDROPPEDSTATE, 0, 0)) applySoon();
            else run(applyChanges);
            return 0;
        case WM_ACTIVATE:
            if (LOWORD(wParam) == WA_INACTIVE) {
                if (const HWND focus = GetFocus(); IsChild(window, focus)) settings.focus = focus;
            } else if (!settings.busy) {
                run([] {
                    applyChanges();
                    check(settings.startup, startsWithWindows());
                });
                showWindowsChoices();
                showAutoHide();
                updateFields();
                SetTimer(window, kMoveTimer, kMoveDelayMs, nullptr);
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
    settings.view = {};
    settings.accessibility = winrt::try_create_instance<IAccPropServices>(CLSID_AccPropServices);
    settings.busy = true;
    settings.window = CreateWindowExW(0, kClass, L"Sashbar settings", kStyle, CW_USEDEFAULT, CW_USEDEFAULT, 0, 0, nullptr,
                                      nullptr, instance, nullptr);
    if (!settings.window) winrt::throw_last_error();
    build();
    RECT placed{};
    GetWindowRect(settings.window, &placed);
    const RECT work = workArea();
    SetWindowPos(settings.window, nullptr, std::max(work.left, work.left + (work.right - work.left - (placed.right - placed.left)) / 2),
                 std::max(work.top, work.top + (work.bottom - work.top - (placed.bottom - placed.top)) / 2), 0, 0,
                 SWP_NOSIZE | SWP_NOZORDER);
    ShowWindow(settings.window, SW_SHOW);
    SetForegroundWindow(settings.window);
    SetFocus(GetNextDlgTabItem(settings.window, nullptr, FALSE));
}

void showStatus(const wchar_t* status) {
    settings.statusText = status;
    if (!settings.window) return;
    if (!settings.busy) showAutoHide();
    updateStatus();
}

void offerExplorerRestart(bool offer) {
    settings.offerRestart = offer;
    if (settings.window) updateStatus();
}

void discardSettings() {
    if (settings.window) DestroyWindow(settings.window);
}

bool settingsOpen() { return settings.window; }

bool isSettingsMessage(MSG& message) { return settings.window && IsDialogMessageW(settings.window, &message); }
