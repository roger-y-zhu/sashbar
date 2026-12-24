#include "app/settings_window.h"

#include <commctrl.h>
#include <winrt/base.h>

#include <algorithm>
#include <initializer_list>
#include <iterator>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "app/layout_cards.h"
#include "app/resource.h"
#include "app/startup.h"
#include "core/layouts.h"
#include "core/monitors.h"
#include "core/windows_settings.h"

namespace {

constexpr wchar_t kClass[] = L"Sashbar.Settings";
constexpr DWORD kStyle = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
constexpr int kContentWidth = 400;
constexpr int kMargin = 16;
constexpr int kLabelWidth = 160;
constexpr int kRow = 34;
constexpr int kFieldWidth = kContentWidth - kLabelWidth;
constexpr int kColumnGap = 32;
constexpr int kMaxSectionsInOneColumn = 3;
constexpr int kRestore = 10;
constexpr int kUndoLayout = 11;
constexpr int kLayoutTarget = 12;
constexpr int kFirstLayout = 20;
constexpr int kLayoutCount = static_cast<int>(std::size(kLayouts));
constexpr int kCardWidth = 94;
constexpr int kCardHeight = 96;
constexpr int kCardGap = 8;

struct MonitorControls {
    std::wstring id;
    std::wstring name;
    HWND edge{};
    HWND width{};
    HWND combine{};
};

struct WindowsChoice {
    WindowsSetting setting;
    HWND list{};
    LRESULT shown{};
};

struct Settings {
    HWND window{};
    HFONT font{};
    HFONT heading{};
    HWND enabled{};
    HWND startup{};
    HWND status{};
    std::vector<MonitorControls> monitors;
    std::vector<WindowsChoice> windowsChoices;
    std::vector<MonitorInfo> displays;
    std::vector<LayoutChange> undo;
    HWND target{};
    HWND undoButton{};
    size_t targetIndex = 0;
    Config config;
    std::filesystem::path configFile;
    std::function<void(const Config&)> saved;
    std::wstring statusText;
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

HWND addList(const wchar_t* label, std::initializer_list<const wchar_t*> names, int x, int y) {
    add(WC_STATICW, label, 0, x, y + 4, kLabelWidth, 20);
    const HWND list = add(WC_COMBOBOXW, L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, x + kLabelWidth, y, kFieldWidth, 200);
    for (const wchar_t* name : names) SendMessageW(list, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(name));
    return list;
}

void showWindowsChoices() {
    for (auto& choice : settings.windowsChoices) {
        SendMessageW(choice.list, CB_SETCURSEL, readSetting(choice.setting), 0);
        choice.shown = SendMessageW(choice.list, CB_GETCURSEL, 0, 0);
    }
}

void addCombining(const WindowsSetting& setting, int x, int y) {
    settings.windowsChoices.push_back(
        {setting, addList(L"Combine buttons, hide labels", {L"Always", L"When the taskbar is full", L"Never"}, x, y)});
}

std::wstring displayName(const MonitorInfo& monitor) {
    return monitor.name.empty() ? L"Display" : monitor.name;
}

int addMonitor(const MonitorInfo& monitor, bool severalOthers, int x, int y) {
    const auto* const current = settings.config.find(monitor.id);
    const RECT& bounds = monitor.bounds;
    MonitorControls controls{monitor.id, displayName(monitor)};
    addHeading(controls.name + (monitor.primary ? L" (main display), " : L", ") +
                   std::to_wstring(bounds.right - bounds.left) + L" x " + std::to_wstring(bounds.bottom - bounds.top),
               x, y);
    y += 26;

    if (monitor.primary) {
        settings.windowsChoices.push_back(
            {kMainPosition, addList(L"Taskbar position", {L"Left", L"Top", L"Right", L"Bottom"}, x, y)});
    } else {
        controls.edge = addList(L"Taskbar position", {L"Same as main display", L"Left", L"Top", L"Right", L"Bottom"}, x, y);
        const WPARAM selected = current && current->edge ? static_cast<WPARAM>(*current->edge) + 1 : 0;
        SendMessageW(controls.edge, CB_SETCURSEL, selected, 0);
    }
    y += kRow;

    add(WC_STATICW, L"Width when on a side", 0, x, y + 4, kLabelWidth, 20);
    const std::wstring width = current && current->sideBarWidth ? std::to_wstring(*current->sideBarWidth) : L"";
    controls.width = add(WC_EDITW, width.c_str(), WS_TABSTOP | ES_NUMBER | ES_AUTOHSCROLL, x + kLabelWidth, y, kFieldWidth,
                         24, 0, WS_EX_CLIENTEDGE);
    SendMessageW(controls.width, EM_SETLIMITTEXT, 3, 0);
    const std::wstring hint = L"Windows default (or " + std::to_wstring(kMinSideBarWidth) + L" to " +
                              std::to_wstring(kMaxSideBarWidth) + L")";
    SendMessageW(controls.width, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(hint.c_str()));
    y += kRow;

    if (!monitor.primary && (severalOthers || (current && current->combine))) {
        controls.combine = addList(L"Combine buttons, hide labels",
                                   {L"Same as other displays", L"Always", L"When the taskbar is full", L"Never"}, x, y);
        const WPARAM selected = current && current->combine ? static_cast<WPARAM>(*current->combine) + 1 : 0;
        SendMessageW(controls.combine, CB_SETCURSEL, selected, 0);
        y += kRow;
    }
    settings.monitors.push_back(std::move(controls));

    if (monitor.primary) {
        addCombining(kMainCombining, x, y);
        y += kRow;
    }
    return y + 12;
}

int addOtherDisplays(int x, int y) {
    addHeading(L"All other displays", x, y);
    y += 26;
    addCombining(kOtherCombining, x, y);
    y += kRow;
    settings.windowsChoices.push_back(
        {kWindowsShownOn, addList(L"Show windows on",
                                  {L"All taskbars", L"Main taskbar and where open", L"Taskbar where open"}, x, y)});
    return y + kRow + 12;
}

int addLayouts(int y) {
    addHeading(L"Layouts", kMargin, y);
    y += 26;
    const auto& displays = settings.displays;
    if (settings.targetIndex >= displays.size()) settings.targetIndex = 0;
    settings.target = nullptr;
    if (displays.size() > 1) {
        add(WC_STATICW, L"Apply a layout to", 0, kMargin, y + 4, kLabelWidth, 20);
        settings.target = add(WC_COMBOBOXW, L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, kMargin + kLabelWidth, y,
                              kFieldWidth, 200, kLayoutTarget);
        for (size_t i = 0; i < displays.size(); ++i) {
            const std::wstring name = std::to_wstring(i + 1) + L". " + displayName(displays[i]) +
                                      (displays[i].primary ? L" (main)" : L"");
            SendMessageW(settings.target, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(name.c_str()));
        }
        SendMessageW(settings.target, CB_SETCURSEL, settings.targetIndex, 0);
        y += kRow;
    }
    for (int i = 0; i < kLayoutCount; ++i) {
        add(WC_BUTTONW, kLayouts[i].name, WS_TABSTOP | BS_OWNERDRAW, kMargin + i * (kCardWidth + kCardGap), y,
            kCardWidth, kCardHeight, kFirstLayout + i);
    }
    y += kCardHeight + 8;
    add(WC_STATICW, L"One click sets position, width and combining.", 0, kMargin, y + 6, kContentWidth - 120, 20);
    settings.undoButton = add(WC_BUTTONW, L"&Undo layout", WS_TABSTOP, kMargin + kContentWidth - 112, y, 112, 28, kUndoLayout);
    EnableWindow(settings.undoButton, !settings.undo.empty());
    return y + 44;
}

int addSections(int top, size_t minimumColumns) {
    const auto& monitors = settings.displays;
    const bool others = monitors.size() > 1;
    const size_t sections = monitors.size() + (others ? 1 : 0);
    const size_t columns = std::max<size_t>(minimumColumns, sections > kMaxSectionsInOneColumn ? 2 : 1);
    settings.width = static_cast<int>(columns) * (kContentWidth + kColumnGap) - kColumnGap;
    int bottom = top;
    for (size_t i = 0; i < sections; ++i) {
        const size_t column = i % columns;
        if (column == 0) top = bottom;
        const int x = kMargin + static_cast<int>(column) * (kContentWidth + kColumnGap);
        bottom = std::max(bottom, i < monitors.size() ? addMonitor(monitors[i], monitors.size() > 2, x, top) : addOtherDisplays(x, top));
    }
    showWindowsChoices();
    return bottom;
}

void check(HWND box, bool on) { SendMessageW(box, BM_SETCHECK, on ? BST_CHECKED : BST_UNCHECKED, 0); }
bool isChecked(HWND box) { return SendMessageW(box, BM_GETCHECK, 0, 0) == BST_CHECKED; }

void layOut(size_t minimumColumns) {
    while (const HWND child = GetWindow(settings.window, GW_CHILD)) DestroyWindow(child);
    settings.monitors.clear();
    settings.windowsChoices.clear();
    createFonts();
    settings.displays = listMonitors();
    const int sectionsTop = addLayouts(kMargin);
    int y = addSections(sectionsTop, minimumColumns);
    const int right = kMargin + settings.width;

    settings.enabled = add(WC_BUTTONW, L"&Use these positions, widths and combining", WS_TABSTOP | BS_AUTOCHECKBOX, kMargin, y, kContentWidth, 22);
    check(settings.enabled, settings.config.enabled);
    y += 28;
    settings.startup = add(WC_BUTTONW, L"Start when I sign &in", WS_TABSTOP | BS_AUTOCHECKBOX, kMargin, y, kContentWidth, 22);
    check(settings.startup, startsWithWindows());
    y += 36;
    settings.status = add(WC_STATICW, settings.statusText.c_str(), SS_NOPREFIX, kMargin, y, settings.width, 36);
    y += 44;
    add(WC_BUTTONW, L"&Restore original taskbar", WS_TABSTOP, kMargin, y, 180, 28, kRestore);
    add(WC_BUTTONW, L"&Save", WS_TABSTOP | BS_DEFPUSHBUTTON, right - 184, y, 88, 28, IDOK);
    add(WC_BUTTONW, L"Close", WS_TABSTOP, right - 88, y, 88, 28, IDCANCEL);
    settings.height = y + 28 + kMargin;
}

SIZE windowSize() {
    RECT frame{0, 0, scaled(settings.width + 2 * kMargin), scaled(settings.height)};
    AdjustWindowRectExForDpi(&frame, kStyle, FALSE, 0, GetDpiForWindow(settings.window));
    return {frame.right - frame.left, frame.bottom - frame.top};
}

RECT workArea() {
    MONITORINFO monitor{sizeof(monitor)};
    GetMonitorInfoW(MonitorFromWindow(settings.window, MONITOR_DEFAULTTOPRIMARY), &monitor);
    return monitor.rcWork;
}

void build() {
    layOut(1);
    const RECT work = workArea();
    if (windowSize().cy > work.bottom - work.top) layOut(2);
}

void resize() {
    const SIZE size = windowSize();
    SetWindowPos(settings.window, nullptr, 0, 0, size.cx, size.cy, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}

std::wstring textOf(HWND control) {
    std::wstring text(static_cast<size_t>(GetWindowTextLengthW(control)) + 1, L'\0');
    text.resize(static_cast<size_t>(GetWindowTextW(control, text.data(), static_cast<int>(text.size()))));
    return text;
}

bool readControls(Config& config) {
    config.enabled = isChecked(settings.enabled);
    for (const auto& controls : settings.monitors) {
        MonitorConfig monitor{controls.id};
        const auto* const previous = settings.config.find(controls.id);
        if (controls.edge) {
            const LRESULT selected = SendMessageW(controls.edge, CB_GETCURSEL, 0, 0);
            if (selected > 0) monitor.edge = static_cast<Edge>(selected - 1);
        } else if (previous) {
            monitor.edge = previous->edge;
        }
        if (const std::wstring text = textOf(controls.width); !text.empty()) {
            const int width = _wtoi(text.c_str());
            if (width < kMinSideBarWidth || width > kMaxSideBarWidth) {
                const std::wstring message = L"The width for " + controls.name + L" must be from " +
                                             std::to_wstring(kMinSideBarWidth) + L" to " + std::to_wstring(kMaxSideBarWidth) +
                                             L", or empty for the Windows default.";
                MessageBoxW(settings.window, message.c_str(), L"Sashbar", MB_ICONWARNING);
                SetFocus(controls.width);
                SendMessageW(controls.width, EM_SETSEL, 0, -1);
                return false;
            }
            monitor.sideBarWidth = width;
        }
        if (controls.combine) {
            const LRESULT selected = SendMessageW(controls.combine, CB_GETCURSEL, 0, 0);
            if (selected > 0) monitor.combine = static_cast<Combine>(selected - 1);
        } else if (previous) {
            monitor.combine = previous->combine;
        }
        std::erase_if(config.monitors, [&](const auto& other) { return other.id == controls.id; });
        if (monitor.edge || monitor.sideBarWidth || monitor.combine) config.monitors.push_back(std::move(monitor));
    }
    return true;
}

void apply(const Config& config) {
    std::filesystem::create_directories(settings.configFile.parent_path());
    saveConfig(settings.configFile, config);
    settings.config = config;
    showStatus(L"Applying.");
    settings.saved(config);
}

void changeWindowsSettings() {
    bool changed = false;
    for (const auto& choice : settings.windowsChoices) {
        const LRESULT selected = SendMessageW(choice.list, CB_GETCURSEL, 0, 0);
        if (selected != choice.shown) changed |= changeSetting(choice.setting, static_cast<DWORD>(selected));
    }
    if (changed) announceSettings();
    showWindowsChoices();
}

std::optional<LayoutChange> planFor(int layout) {
    if (settings.targetIndex >= settings.displays.size()) return std::nullopt;
    const MonitorInfo& monitor = settings.displays[settings.targetIndex];
    return planLayout(kLayouts[layout], settings.config, {monitor.id, monitor.primary, settings.displays.size() == 2});
}

void showMonitorControls(const MonitorControls& controls) {
    const auto* const current = settings.config.find(controls.id);
    if (controls.edge) {
        const WPARAM selected = current && current->edge ? static_cast<WPARAM>(*current->edge) + 1 : 0;
        SendMessageW(controls.edge, CB_SETCURSEL, selected, 0);
    }
    const std::wstring width = current && current->sideBarWidth ? std::to_wstring(*current->sideBarWidth) : L"";
    SetWindowTextW(controls.width, width.c_str());
    if (controls.combine) {
        const WPARAM selected = current && current->combine ? static_cast<WPARAM>(*current->combine) + 1 : 0;
        SendMessageW(controls.combine, CB_SETCURSEL, selected, 0);
    }
}

void refreshCards() {
    for (int i = 0; i < kLayoutCount; ++i) InvalidateRect(GetDlgItem(settings.window, kFirstLayout + i), nullptr, TRUE);
    EnableWindow(settings.undoButton, !settings.undo.empty());
}

void applyChange(const LayoutChange& change, const std::wstring& monitorId) {
    apply(change.config);
    bool changed = false;
    for (const auto& [setting, value] : change.settings) changed |= changeSetting(setting, value);
    if (changed) announceSettings();
    check(settings.enabled, settings.config.enabled);
    for (const auto& controls : settings.monitors) {
        if (controls.id == monitorId) showMonitorControls(controls);
    }
    for (auto& choice : settings.windowsChoices) {
        for (const auto& [setting, value] : change.settings) {
            if (std::wstring_view(setting.name) != choice.setting.name) continue;
            SendMessageW(choice.list, CB_SETCURSEL, value, 0);
            choice.shown = static_cast<LRESULT>(value);
        }
    }
}

void pickLayout(int layout) {
    const auto change = planFor(layout);
    if (!change || isInEffect(*change, settings.config)) return;
    LayoutChange reverse = reverseOf(*change, settings.config);
    applyChange(*change, settings.displays[settings.targetIndex].id);
    settings.undo.push_back(std::move(reverse));
    refreshCards();
}

void undoLayout() {
    if (settings.undo.empty()) return;
    const LayoutChange change = std::move(settings.undo.back());
    settings.undo.pop_back();
    applyChange(change, {});
    for (const auto& controls : settings.monitors) showMonitorControls(controls);
    refreshCards();
    if (settings.undo.empty()) SetFocus(GetDlgItem(settings.window, kFirstLayout));
}

void drawCard(const DRAWITEMSTRUCT& item) {
    const int layout = static_cast<int>(item.CtlID) - kFirstLayout;
    const auto change = planFor(layout);
    drawLayoutCard(item, kLayouts[layout], change && isInEffect(*change, settings.config), settings.font,
                   GetDpiForWindow(settings.window));
}

void save() {
    Config config = settings.config;
    if (!readControls(config)) return;
    settings.undo.clear();
    apply(config);
    changeWindowsSettings();
    refreshCards();
    if (isChecked(settings.startup)) startWithWindows(settings.configFile);
    else stopStartingWithWindows();
}

void restore() {
    settings.undo.clear();
    Config config = settings.config;
    config.enabled = false;
    apply(config);
    check(settings.enabled, false);
    if (restoreSettings()) announceSettings();
    showWindowsChoices();
    refreshCards();
}

template <class Action>
void reportErrors(Action action) try {
    action();
} catch (const winrt::hresult_error& error) {
    MessageBoxW(settings.window, error.message().c_str(), L"Sashbar", MB_ICONERROR);
} catch (const std::exception& error) {
    MessageBoxW(settings.window, winrt::to_hstring(error.what()).c_str(), L"Sashbar", MB_ICONERROR);
}

LRESULT CALLBACK settingsProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
        case WM_COMMAND:
            if (LOWORD(wParam) == IDOK) reportErrors(save);
            if (LOWORD(wParam) == IDCANCEL) DestroyWindow(window);
            if (LOWORD(wParam) == kRestore) reportErrors(restore);
            if (LOWORD(wParam) == kUndoLayout) reportErrors(undoLayout);
            if (LOWORD(wParam) == kLayoutTarget && HIWORD(wParam) == CBN_SELCHANGE) {
                const LRESULT selected = SendMessageW(settings.target, CB_GETCURSEL, 0, 0);
                if (selected >= 0) settings.targetIndex = static_cast<size_t>(selected);
                refreshCards();
            }
            if (const int layout = LOWORD(wParam) - kFirstLayout;
                layout >= 0 && layout < kLayoutCount && HIWORD(wParam) == BN_CLICKED) {
                reportErrors([layout] { pickLayout(layout); });
            }
            return 0;
        case WM_DRAWITEM:
            drawCard(*reinterpret_cast<const DRAWITEMSTRUCT*>(lParam));
            return TRUE;
        case WM_CTLCOLORSTATIC:
            SetBkMode(reinterpret_cast<HDC>(wParam), TRANSPARENT);
            return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_WINDOW));
        case WM_DPICHANGED: {
            const RECT& area = *reinterpret_cast<const RECT*>(lParam);
            SetWindowPos(window, nullptr, area.left, area.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            build();
            resize();
            return 0;
        }
        case WM_DISPLAYCHANGE:
            build();
            resize();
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
    settings.undo.clear();
    settings.targetIndex = 0;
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
    if (settings.window) SetWindowTextW(settings.status, status);
}

bool isSettingsMessage(MSG& message) { return settings.window && IsDialogMessageW(settings.window, &message); }
