#include "app/settings_window.h"

#include <initguid.h>
#include <commctrl.h>
#include <commdlg.h>
#include <oleacc.h>
#include <uiautomation.h>
#include <winrt/base.h>

#include <algorithm>
#include <initializer_list>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "app/resource.h"
#include "app/scroll_view.h"
#include "app/startup.h"
#include "app/theme.h"
#include "core/monitors.h"
#include "core/shared_state.h"
#include "core/taskbar_rules.h"
#include "core/windows_settings.h"

namespace {

constexpr wchar_t kClass[] = L"Sashbar.Settings";
constexpr wchar_t kPanelClass[] = L"Sashbar.SettingsPanel";
constexpr DWORD kStyle = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
constexpr int kMargin = 16;
constexpr int kListWidth = 180;
constexpr int kGap = 24;
constexpr int kColumnWidth = 340;
constexpr int kLabelWidth = 150;
constexpr int kFieldWidth = kColumnWidth - kLabelWidth;
constexpr int kRow = 32;
constexpr int kCheckRow = 28;
constexpr int kStatusHeight = 40;
constexpr int kFooterHeight = 14 + kStatusHeight + 28 + 16;
constexpr int kButtonRow = kMargin + 140 + 8 + 142 + 8 + 88 + kMargin;
constexpr int kMinPageHeight = 260;
constexpr int kReset = 10;
constexpr int kCheckbox = 11;
constexpr int kList = 12;
constexpr int kWidth = 13;
constexpr int kPages = 14;
constexpr int kDateFormat = 15;
constexpr int kHide = 16;
constexpr int kRestart = 17;
constexpr int kStartup = 18;
constexpr int kSwitch = 19;
constexpr int kSeconds = 20;
constexpr int kSlider = 21;
constexpr int kLine = 22;
constexpr int kRadius = 23;
constexpr int kHeight = 24;
constexpr int kBlur = 25;
constexpr int kColour = 26;
constexpr int kConfirmReset = 100;
constexpr UINT_PTR kApplyTimer = 1;
constexpr UINT kApplyDelayMs = 500;
constexpr UINT_PTR kMoveTimer = 2;
constexpr UINT kMoveDelayMs = 2500;
constexpr UINT_PTR kRebuildTimer = 3;
constexpr UINT kRebuildDelayMs = 100;
constexpr UINT_PTR kColourTimer = 4;
constexpr UINT_PTR kRefreshTimer = 5;
constexpr UINT kRefreshDelayMs = 200;
constexpr wchar_t kCannotMove[] = L"This PC cannot move its taskbar yet. Try Windows Update.";

struct ButtonChoice {
    WindowsSetting setting;
    bool WindowsButtons::* hidden;
    std::optional<bool> MonitorConfig::* own;
    HWND box{};
    bool shown = false;
};

struct DisplayControls {
    std::wstring id;
    std::wstring name;
    bool primary = false;
    HWND edge{};
    HWND width{};
    HWND height{};
    HWND alignment{};
    HWND combine{};
    HWND autoHide{};
    HWND hideTaskbar{};
    HWND floating{};
    HWND square{};
    HWND radius{};
    HWND radiusValue{};
    HWND fit{};
    HWND strength{};
    HWND strengthValue{};
    HWND blur{};
    HWND blurValue{};
    HWND colour{};
    HWND match{};
    HWND solid{};
    HWND hideStart{};
    std::vector<ButtonChoice> buttons;
};

struct SharedControls {
    std::vector<std::pair<HWND, bool Extras::*>> extras;
    std::vector<std::pair<HWND, bool MouseShortcuts::*>> mouse;
    HWND seconds{};
    HWND dateFormat{};
    HWND doubleClick{};
    HWND startup{};
};

struct Footer {
    HWND line{};
    HWND status{};
    HWND restart{};
    HWND reset{};
    HWND close{};
};

struct WindowsChoice {
    WindowsSetting setting;
    HWND list{};
    LRESULT shown{};
};

struct Settings {
    HWND window{};
    HWND panel{};
    HFONT font{};
    HFONT heading{};
    HWND enabled{};
    HWND pages{};
    Footer footer;
    HWND mainPosition{};
    HWND focus{};
    winrt::com_ptr<IAccPropServices> accessibility;
    std::optional<std::wstring> shownDisplay;
    std::optional<DisplayControls> display;
    SharedControls shared;
    std::vector<HWND> pageControls;
    std::vector<WindowsChoice> windowsChoices;
    Config config;
    std::filesystem::path configFile;
    std::function<void(const Config&)> saved;
    std::wstring statusText;
    std::wstring problem;
    std::vector<MonitorInfo> displays;
    MoveCheck moving;
    bool busy = false;
    bool applyPending = false;
    bool offerRestart = false;
    int columns = 2;
    int width = 0;
    int pageHeight = 0;
    bool refitOnRestore = false;
    int textScale = 100;
    ScrollView view;
};

Settings settings;

void watchMove();
void updateStatus();
void updateFields();
RECT workArea();
std::wstring textOf(HWND control);

int scaled(int value) {
    return MulDiv(value, static_cast<int>(GetDpiForWindow(settings.window)) * settings.textScale, 96 * 100);
}

HWND add(const wchar_t* type, const wchar_t* text, DWORD style, int x, int y, int width, int height, int id = 0,
         DWORD extendedStyle = 0) {
    const HWND control = CreateWindowExW(extendedStyle, type, text, WS_CHILD | WS_VISIBLE | style, scaled(x), scaled(y),
                                         scaled(width), scaled(height), settings.panel,
                                         reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), GetModuleHandleW(nullptr), nullptr);
    SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(settings.font), FALSE);
    settings.pageControls.push_back(control);
    return control;
}

void createFonts() {
    NONCLIENTMETRICSW metrics{sizeof(metrics)};
    const UINT dpi = GetDpiForWindow(settings.window);
    SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0, dpi);
    metrics.lfMessageFont.lfHeight = -MulDiv(9, static_cast<int>(dpi) * settings.textScale, 72 * 100);
    if (settings.font) DeleteObject(settings.font);
    if (settings.heading) DeleteObject(settings.heading);
    settings.font = CreateFontIndirectW(&metrics.lfMessageFont);
    metrics.lfMessageFont.lfWeight = FW_SEMIBOLD;
    settings.heading = CreateFontIndirectW(&metrics.lfMessageFont);
}

void describe(HWND control, std::wstring label, const std::wstring& section) {
    std::erase(label, L'&');
    if (settings.accessibility) {
        settings.accessibility->SetHwndPropStr(control, static_cast<DWORD>(OBJID_CLIENT), CHILDID_SELF, PROPID_ACC_NAME,
                                               (section.empty() ? label : label + L", " + section).c_str());
    }
}

void check(HWND box, bool on) { SendMessageW(box, BM_SETCHECK, on ? BST_CHECKED : BST_UNCHECKED, 0); }
bool isChecked(HWND box) { return SendMessageW(box, BM_GETCHECK, 0, 0) == BST_CHECKED; }
LRESULT selectionOf(HWND list) { return SendMessageW(list, CB_GETCURSEL, 0, 0); }

struct Column {
    int x = 0;
    int y = 0;
    std::wstring section;
};

void addHeading(Column& column, const wchar_t* text) {
    const HWND heading = add(WC_STATICW, text, SS_NOPREFIX, column.x, column.y, kColumnWidth, 20);
    SendMessageW(heading, WM_SETFONT, reinterpret_cast<WPARAM>(settings.heading), FALSE);
    column.y += 28;
}

HWND addCheck(Column& column, const wchar_t* text, int id, bool on) {
    const HWND box = add(WC_BUTTONW, text, WS_TABSTOP | BS_AUTOCHECKBOX, column.x, column.y, kColumnWidth, 22, id);
    describe(box, text, column.section);
    themeControl(box);
    check(box, on);
    column.y += kCheckRow;
    return box;
}

void addLabel(const Column& column, const wchar_t* text) {
    add(WC_STATICW, text, 0, column.x, column.y + 4, kLabelWidth, 20);
}

HWND addList(Column& column, const wchar_t* label, std::initializer_list<const wchar_t*> names, int id = kList) {
    addLabel(column, label);
    const HWND list = add(WC_COMBOBOXW, L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, column.x + kLabelWidth, column.y,
                          kFieldWidth, 200, id);
    describe(list, label, column.section);
    themeControl(list, L"DarkMode_CFD");
    for (const wchar_t* name : names) SendMessageW(list, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(name));
    column.y += kRow;
    return list;
}

void showColour(HWND list, std::optional<unsigned> colour) {
    SendMessageW(list, CB_RESETCONTENT, 0, 0);
    const auto item = [&](const wchar_t* name) {
        SendMessageW(list, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(name));
    };
    item(L"Windows default");
    item(L"Windows accent colour");
    const bool custom = colour && colour != kAccentColour;
    if (custom) item(colourText(*colour).c_str());
    item(L"Choose a colour\x2026");
    SendMessageW(list, CB_SETCURSEL, custom ? 2 : colour ? 1 : 0, 0);
}

HWND addEdit(Column& column, const wchar_t* label, const std::wstring& text, DWORD style, int id, int limit,
             const wchar_t* cue) {
    addLabel(column, label);
    const HWND edit = add(WC_EDITW, text.c_str(), WS_TABSTOP | ES_AUTOHSCROLL | style, column.x + kLabelWidth, column.y,
                          kFieldWidth, 24, id, WS_EX_CLIENTEDGE);
    describe(edit, label, column.section);
    themeControl(edit, L"DarkMode_CFD");
    SendMessageW(edit, EM_SETLIMITTEXT, static_cast<WPARAM>(limit), 0);
    SendMessageW(edit, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(cue));
    column.y += kRow;
    return edit;
}

DWORD mainEdgeSetting() {
    return settings.moving.ignored() ? static_cast<DWORD>(Edge::bottom) : readSetting(kMainPosition);
}

void showChoice(WindowsChoice& choice) {
    const DWORD value = choice.list == settings.mainPosition ? mainEdgeSetting() : readSetting(choice.setting);
    SendMessageW(choice.list, CB_SETCURSEL, value, 0);
    choice.shown = selectionOf(choice.list);
}

void showButtons() {
    if (!settings.display) return;
    const WindowsButtons windows = readButtons();
    const auto* const saved = settings.config.find(settings.display->id);
    const bool ignored = settings.display->primary && !isChecked(settings.enabled);
    for (auto& button : settings.display->buttons) {
        const std::optional<bool> own = saved && !ignored ? saved->*button.own : std::nullopt;
        button.shown = own.value_or(windows.*button.hidden);
        check(button.box, button.shown);
    }
}

void showWindowsChoices() {
    for (auto& choice : settings.windowsChoices) showChoice(choice);
    showButtons();
}

bool onAllDisplays() { return readSetting(kTaskbarOnAllDisplays) != 0; }

std::vector<std::pair<const MonitorInfo*, AutoHide>> shownHiding() {
    const bool enabled = isChecked(settings.enabled);
    auto mainBars = listTaskbars();
    std::erase_if(mainBars, [](const auto& bar) {
        return std::ranges::none_of(settings.displays, [&](const auto& monitor) {
            return monitor.primary && monitor.handle == bar.monitor;
        });
    });
    AutoHide main = AutoHide::never;
    for (const auto& monitor : settings.displays) {
        if (!monitor.primary) continue;
        const auto* const saved = settings.config.find(monitor.id);
        const bool hidden = taskbarHidden(settings.config, settings.displays, monitor, onAllDisplays());
        if (saved && saved->autoHide) main = *saved->autoHide;
        else if (showsHiding(settings.config.autoHide, hidden ? autoHideBefore() : isAutoHideOn(), mainBars)) {
            main = AutoHide::always;
        }
    }
    std::vector<std::pair<const MonitorInfo*, AutoHide>> shown;
    for (const auto& monitor : settings.displays) {
        const auto* const saved = settings.config.find(monitor.id);
        const bool own = !monitor.primary && enabled && saved && saved->autoHide;
        shown.emplace_back(&monitor, own ? *saved->autoHide : main);
    }
    return shown;
}

void showAutoHide() {
    if (!settings.display || SendMessageW(settings.display->autoHide, CB_GETDROPPEDSTATE, 0, 0)) return;
    const auto shown = shownHiding();
    if (!settings.display) return;
    for (const auto& [monitor, choice] : shown) {
        if (monitor->id == settings.display->id) {
            SendMessageW(settings.display->autoHide, CB_SETCURSEL, static_cast<WPARAM>(choice), 0);
        }
    }
}

RECT mainBoundsOf(const std::vector<MonitorInfo>& monitors) {
    const auto found = std::find_if(monitors.begin(), monitors.end(), [](const auto& monitor) { return monitor.primary; });
    return found == monitors.end() ? RECT{} : found->bounds;
}

bool hasOwnCombining(const MonitorInfo& monitor) {
    if (monitor.primary) return false;
    const auto* const current = settings.config.find(monitor.id);
    return settings.displays.size() > 2 || (current && current->combine);
}

void addSharedCombining(Column& column, const wchar_t* label) {
    settings.windowsChoices.push_back(
        {kOtherCombining, addList(column, label, {L"Always", L"When the taskbar is full", L"Never"})});
}

std::wstring strengthText(int strength) { return strength ? std::to_wstring(strength) + L"%" : L"Off"; }

std::wstring blurText(int blur) { return blur ? std::to_wstring(blur) : L"Off"; }

int positionOf(HWND slider) { return static_cast<int>(SendMessageW(slider, TBM_GETPOS, 0, 0)); }

std::wstring pageName(size_t index) {
    return L"Display " + std::to_wstring(index + 1) + (settings.displays[index].primary ? L" (main)" : L"");
}

std::pair<HWND, HWND> addSlider(Column& column, const wchar_t* label, const wchar_t* name, int id, int maximum, int value,
                                const std::wstring& text) {
    addLabel(column, label);
    const HWND slider = add(TRACKBAR_CLASSW, L"", WS_TABSTOP | TBS_HORZ | TBS_NOTICKS, column.x + kLabelWidth, column.y,
                            kFieldWidth - 44, 28, id);
    describe(slider, name, column.section);
    themeControl(slider);
    SendMessageW(slider, TBM_SETRANGE, FALSE, MAKELPARAM(0, maximum));
    SendMessageW(slider, TBM_SETPAGESIZE, 0, std::max(1, maximum / 10));
    SendMessageW(slider, TBM_SETPOS, TRUE, value);
    const HWND shown = add(WC_STATICW, text.c_str(), SS_RIGHT, column.x + kColumnWidth - 40, column.y + 4, 40, 20);
    column.y += kRow;
    return {slider, shown};
}

int addDisplayPage(const MonitorInfo& monitor, int left, int top) {
    const auto* const current = settings.config.find(monitor.id);
    const RECT& bounds = monitor.bounds;
    const size_t index = static_cast<size_t>(&monitor - settings.displays.data());
    DisplayControls controls{monitor.id, pageName(index), monitor.primary};
    std::wstring title = controls.name;
    if (!monitor.primary) title += std::wstring(L", ") + placeBeside(bounds, mainBoundsOf(settings.displays));
    title += L", " + std::to_wstring(bounds.right - bounds.left) + L" x " + std::to_wstring(bounds.bottom - bounds.top);
    const HWND heading = add(WC_STATICW, title.c_str(), SS_NOPREFIX | SS_ENDELLIPSIS, left, top,
                             settings.width - left + kMargin, 20);
    SendMessageW(heading, WM_SETFONT, reinterpret_cast<WPARAM>(settings.heading), FALSE);
    top += 36;

    Column bar{left, top, controls.name};
    addHeading(bar, L"Taskbar");
    if (monitor.primary) {
        settings.mainPosition = addList(bar, L"&Position", {L"Left", L"Top", L"Right", L"Bottom"});
        settings.windowsChoices.push_back({kMainPosition, settings.mainPosition});
    } else {
        controls.edge = addList(bar, L"&Position", {L"Same as main display", L"Left", L"Top", L"Right", L"Bottom"});
        const WPARAM selected = current && current->edge ? static_cast<WPARAM>(*current->edge) + 1 : 0;
        SendMessageW(controls.edge, CB_SETCURSEL, selected, 0);
    }
    const std::wstring label = L"&Width (" + std::to_wstring(kMinSideBarWidth) + L" to " +
                               std::to_wstring(kMaxSideBarWidth) + L")";
    const std::wstring width = current && current->sideBarWidth ? std::to_wstring(*current->sideBarWidth) : L"";
    controls.width = addEdit(bar, label.c_str(), width, ES_NUMBER, kWidth, 3, L"Windows default");
    const std::wstring heightLabel = L"&Height (" + std::to_wstring(kMinBarHeight) + L" to " +
                                     std::to_wstring(kMaxBarHeight) + L")";
    const std::wstring height = current && current->barHeight ? std::to_wstring(*current->barHeight) : L"";
    controls.height = addEdit(bar, heightLabel.c_str(), height, ES_NUMBER, kHeight, 3, L"Windows default");
    if (monitor.primary) {
        controls.alignment = addList(bar, L"Alig&nment", {L"Left", L"Centre"});
        settings.windowsChoices.push_back({kAlignment, controls.alignment});
    } else {
        controls.alignment = addList(bar, L"Alig&nment", {L"Same as main display", L"Left", L"Centre"});
        const WPARAM selected = current && current->alignment ? static_cast<WPARAM>(*current->alignment) + 1 : 0;
        SendMessageW(controls.alignment, CB_SETCURSEL, selected, 0);
    }
    if (monitor.primary) {
        settings.windowsChoices.push_back(
            {kMainCombining, addList(bar, L"C&ombine buttons", {L"Always", L"When the taskbar is full", L"Never"})});
    } else if (hasOwnCombining(monitor)) {
        controls.combine = addList(bar, L"C&ombine buttons",
                                   {L"Same as other displays", L"Always", L"When the taskbar is full", L"Never"});
        const WPARAM selected = current && current->combine ? static_cast<WPARAM>(*current->combine) + 1 : 0;
        SendMessageW(controls.combine, CB_SETCURSEL, selected, 0);
    } else {
        addSharedCombining(bar, L"C&ombine buttons");
    }
    controls.autoHide = addList(bar, L"&Auto-hide", {L"Off", L"Always", L"When maximised"}, kHide);
    controls.hideTaskbar = addCheck(bar, L"Hide this tas&kbar", kSwitch, current && current->hideTaskbar);

    Column look = settings.columns > 1 ? Column{left + kColumnWidth + kGap, top, controls.name}
                                       : Column{left, bar.y + 12, controls.name};
    addHeading(look, L"Look");
    controls.floating = addCheck(look, L"&Floating", kSwitch, current && current->floating);
    controls.square = addCheck(look, L"S&quare when a window is maximised", kSwitch,
                               !current || current->squareWhenMaximised);
    const int radius = current ? current->cornerRadius : kDefaultCornerRadius;
    std::tie(controls.radius, controls.radiusValue) =
        addSlider(look, L"Corner &radius", L"Corner radius", kRadius, kMaxCornerRadius, radius, std::to_wstring(radius));
    controls.fit = addCheck(look, L"Fi&t to items", kSwitch, current && current->fit);
    const int strength = current ? current->seeThrough.value_or(0) : 0;
    std::tie(controls.strength, controls.strengthValue) =
        addSlider(look, L"See-throu&gh", L"See-through", kSlider, 100, strength, strengthText(strength));
    const int blur = current ? current->blur : 0;
    std::tie(controls.blur, controls.blurValue) = addSlider(look, L"B&lur", L"Blur", kBlur, kMaxBlur, blur, blurText(blur));
    controls.colour = addList(look, L"T&int colour", {}, kColour);
    showColour(controls.colour, current ? current->colour : std::nullopt);
    controls.match = addCheck(look, L"Ad&just tint to a maximised window", kSwitch, current && current->matchWindow);
    controls.solid = addCheck(look, L"Solid when a window is &maximised", kSwitch, current && current->solidWhenMaximised);

    look.y += 12;
    addHeading(look, L"Buttons");
    const auto button = [&](const wchar_t* text, const WindowsSetting& setting, bool WindowsButtons::* hidden,
                            std::optional<bool> MonitorConfig::* own) {
        controls.buttons.push_back({setting, hidden, own, addCheck(look, text, kSwitch, false)});
    };
    button(L"Hide &Search", kSearchBox, &WindowsButtons::searchHidden, &MonitorConfig::hideSearch);
    button(L"Hide Task &View", kTaskViewButton, &WindowsButtons::taskViewHidden, &MonitorConfig::hideTaskView);
    button(L"Hide Widg&ets", kWidgetsButton, &WindowsButtons::widgetsHidden, &MonitorConfig::hideWidgets);
    controls.hideStart = addCheck(look, L"Hide Start &button", kSwitch,
                                  current && current->hideStart ? *current->hideStart : settings.config.extras.hideStart);

    settings.display = std::move(controls);
    return std::max(bar.y, look.y);
}

int addSharedPage(int left, int top) {
    const Config& config = settings.config;
    auto& shared = settings.shared;
    const std::wstring section = L"All displays";
    const HWND title = add(WC_STATICW, section.c_str(), SS_NOPREFIX, left, top, kColumnWidth, 20);
    SendMessageW(title, WM_SETFONT, reinterpret_cast<WPARAM>(settings.heading), FALSE);
    top += 36;

    const auto extra = [&](Column& column, const wchar_t* text, bool Extras::* member) {
        shared.extras.emplace_back(addCheck(column, text, kSwitch, config.extras.*member), member);
    };
    const auto mouse = [&](Column& column, const wchar_t* text, bool MouseShortcuts::* member) {
        shared.mouse.emplace_back(addCheck(column, text, kSwitch, config.mouse.*member), member);
    };

    Column first{left, top, section};
    addHeading(first, L"Clock");
    extra(first, L"C&ompact", &Extras::compactClock);
    shared.seconds = addCheck(first, L"&Seconds", kSeconds, readSetting(kClockSeconds) != 0);
    extra(first, L"&Weekday", &Extras::weekday);
    shared.dateFormat = addEdit(first, L"Date &format", config.extras.dateFormat, 0, kDateFormat, kMaxDateFormatLength,
                                L"Such as ddd d MMM");
    first.y += 12;
    addHeading(first, L"Tray");
    extra(first, L"&Tighter tray icons", &Extras::tighterTray);

    Column second = settings.columns > 1 ? Column{left + kColumnWidth + kGap, top, section}
                                         : Column{left, first.y + 12, section};
    addHeading(second, L"Mouse");
    mouse(second, L"Scroll to change the &volume", &MouseShortcuts::scrollVolume);
    mouse(second, L"&Middle-click to close", &MouseShortcuts::middleClickClose);
    mouse(second, L"Click a group to c&ycle windows", &MouseShortcuts::cycleGroup);
    mouse(second, L"Sc&roll to switch windows", &MouseShortcuts::scrollSwitch);
    shared.doubleClick = addList(second, L"Dou&ble-click", {L"Do nothing", L"Show the desktop", L"Open Task Manager"});
    SendMessageW(shared.doubleClick, CB_SETCURSEL, static_cast<WPARAM>(config.mouse.doubleClick), 0);
    add(WC_STATICW, L"Middle-click and cycling need Windows in English.", SS_NOPREFIX, second.x, second.y, kColumnWidth, 20);
    second.y += 32;

    addHeading(second, L"Windows and sign-in");
    if (settings.displays.size() > 1) {
        if (std::ranges::any_of(settings.displays, hasOwnCombining)) addSharedCombining(second, L"Other displays combi&ne");
        settings.windowsChoices.push_back(
            {kWindowsShownOn, addList(second, L"Show &apps on",
                                      {L"All taskbars", L"Main taskbar and where open", L"Taskbar where open"})});
    }
    shared.startup = addCheck(second, L"Start when I s&ign in", kStartup, startsWithWindows());
    return std::max(first.y, second.y);
}

void clearPage() {
    for (const HWND control : settings.pageControls) DestroyWindow(control);
    settings.pageControls.clear();
    settings.windowsChoices.clear();
    settings.display.reset();
    settings.shared = {};
    settings.mainPosition = nullptr;
}

const MonitorInfo* shownMonitor() {
    if (!settings.shownDisplay) return nullptr;
    for (const auto& monitor : settings.displays) {
        if (monitor.id == *settings.shownDisplay) return &monitor;
    }
    return nullptr;
}

int addPage(const MonitorInfo* monitor) {
    const int left = kMargin + kListWidth + kGap;
    const int bottom = monitor ? addDisplayPage(*monitor, left, kMargin) : addSharedPage(left, kMargin);
    showWindowsChoices();
    showAutoHide();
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
    const HWND restart = settings.footer.restart;
    const bool shown = (GetWindowLongPtrW(restart, GWL_STYLE) & WS_VISIBLE) != 0;
    if (shown == settings.offerRestart) return;
    if (!settings.offerRestart && GetFocus() == restart) SetFocus(settings.enabled);
    ShowWindow(restart, settings.offerRestart ? SW_SHOWNA : SW_HIDE);
}

void updateStatus() {
    showRestartButton();
    const std::wstring text = !settings.problem.empty() ? settings.problem : currentStatus();
    const HWND status = settings.footer.status;
    if (textOf(status) == text) return;
    SetWindowTextW(status, text.c_str());
    NotifyWinEvent(EVENT_OBJECT_LIVEREGIONCHANGED, status, OBJID_CLIENT, CHILDID_SELF);
}

void renameChoice(HWND list, int index, const wchar_t* text) {
    wchar_t current[32]{};
    if (SendMessageW(list, CB_GETLBTEXTLEN, index, 0) < static_cast<LRESULT>(std::size(current))) {
        SendMessageW(list, CB_GETLBTEXT, index, reinterpret_cast<LPARAM>(current));
    }
    if (wcscmp(current, text) == 0) return;
    const LRESULT selected = selectionOf(list);
    SendMessageW(list, CB_DELETESTRING, index, 0);
    SendMessageW(list, CB_INSERTSTRING, index, reinterpret_cast<LPARAM>(text));
    SendMessageW(list, CB_SETCURSEL, selected, 0);
}

void updateFields() {
    const bool enabled = isChecked(settings.enabled);
    const bool movable = !settings.moving.ignored();
    if (settings.display) {
        const auto& controls = *settings.display;
        const LRESULT mainPosition =
            settings.mainPosition ? selectionOf(settings.mainPosition) : static_cast<LRESULT>(mainEdgeSetting());
        if (settings.mainPosition) EnableWindow(settings.mainPosition, movable);
        bool hidden = false;
        bool canHide = false;
        for (const auto& monitor : settings.displays) {
            if (monitor.id != controls.id) continue;
            hidden = enabled && isChecked(controls.hideTaskbar) &&
                     taskbarHidden(settings.config, settings.displays, monitor, onAllDisplays());
            canHide = canHideTaskbar(settings.config, settings.displays, monitor, onAllDisplays());
        }
        EnableWindow(controls.autoHide,
                     !hidden && (enabled || (controls.primary && mainPosition == static_cast<LRESULT>(Edge::bottom))));
        EnableWindow(controls.hideTaskbar, enabled && (canHide || isChecked(controls.hideTaskbar)));
        const LRESULT selected = controls.edge ? selectionOf(controls.edge) : 0;
        const Edge edge = static_cast<Edge>(selected > 0 ? selected - 1 : mainPosition);
        if (controls.edge) EnableWindow(controls.edge, enabled && movable);
        if (controls.combine) EnableWindow(controls.combine, enabled);
        const bool side = edge == Edge::left || edge == Edge::right;
        renameChoice(controls.alignment, controls.primary ? 0 : 1, side ? L"Top" : L"Left");
        EnableWindow(controls.alignment, controls.primary || enabled);
        for (const auto& button : controls.buttons) EnableWindow(button.box, controls.primary || enabled);
        EnableWindow(controls.width, enabled && movable && (edge == Edge::left || edge == Edge::right));
        EnableWindow(controls.height, enabled && !side);
        EnableWindow(controls.floating, enabled);
        const bool floating = enabled && isChecked(controls.floating);
        EnableWindow(controls.square, floating);
        EnableWindow(controls.radius, floating);
        EnableWindow(controls.fit, enabled);
        EnableWindow(controls.strength, enabled);
        EnableWindow(controls.blur, enabled && positionOf(controls.strength) > 0);
        EnableWindow(controls.colour, enabled);
        EnableWindow(controls.match, enabled);
        EnableWindow(controls.solid, enabled && positionOf(controls.strength) > 0);
        EnableWindow(controls.hideStart, enabled);
    }
    for (const auto& [box, member] : settings.shared.extras) EnableWindow(box, enabled);
    for (const auto& [box, member] : settings.shared.mouse) EnableWindow(box, enabled);
    if (settings.shared.dateFormat) EnableWindow(settings.shared.dateFormat, enabled);
    if (settings.shared.doubleClick) EnableWindow(settings.shared.doubleClick, enabled);
}

HWND addToFooter(const wchar_t* type, const wchar_t* text, DWORD style, int id = 0) {
    const HWND control = CreateWindowExW(0, type, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 0, 0, settings.window,
                                         reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), GetModuleHandleW(nullptr), nullptr);
    SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(settings.font), FALSE);
    return control;
}

void addFooter() {
    auto& footer = settings.footer;
    footer.line = addToFooter(WC_STATICW, L"", 0, kLine);
    themeControl(footer.line);
    footer.status = addToFooter(WC_STATICW, settings.statusText.c_str(), SS_NOPREFIX);
    if (settings.accessibility) {
        VARIANT polite{};
        polite.vt = VT_I4;
        polite.lVal = Polite;
        settings.accessibility->SetHwndProp(footer.status, static_cast<DWORD>(OBJID_CLIENT), CHILDID_SELF, LiveSetting_Property_GUID, polite);
    }
    footer.restart = addToFooter(WC_BUTTONW, L"Restart E&xplorer", WS_TABSTOP, kRestart);
    ShowWindow(footer.restart, SW_HIDE);
    footer.reset = addToFooter(WC_BUTTONW, L"Reset to &default", WS_TABSTOP, kReset);
    footer.close = addToFooter(WC_BUTTONW, L"&Close", WS_TABSTOP, IDCANCEL);
    for (const HWND button : {footer.restart, footer.reset, footer.close}) themeControl(button);
}

void placeFooter(int top, int width) {
    const auto place = [](HWND control, int x, int y, int across, int down) {
        SetWindowPos(control, nullptr, x, y, across, down, SWP_NOZORDER | SWP_NOACTIVATE);
    };
    const auto& footer = settings.footer;
    const int margin = scaled(kMargin);
    const int inner = width - 2 * margin;
    const int buttons = top + scaled(14 + kStatusHeight);
    const int row = scaled(kButtonRow);
    const auto shrunk = [&](int value) { return width < row ? MulDiv(scaled(value), width, row) : scaled(value); };
    place(footer.line, margin, top, inner, scaled(1));
    place(footer.status, margin, top + scaled(10), inner, scaled(kStatusHeight));
    place(footer.restart, shrunk(kMargin), buttons, shrunk(140), scaled(28));
    place(footer.reset, width - shrunk(kMargin + 88 + 8 + 142), buttons, shrunk(142), scaled(28));
    place(footer.close, width - shrunk(kMargin + 88), buttons, shrunk(88), scaled(28));
}

void fitContent() {
    settings.refitOnRestore = IsIconic(settings.window) != FALSE;
    if (settings.refitOnRestore) return;
    const POINT scrolled = settings.view.offset;
    scrollTo(settings.panel, settings.view, {});
    const UINT dpi = GetDpiForWindow(settings.window);
    const RECT work = workArea();
    RECT frame{};
    AdjustWindowRectExForDpi(&frame, kStyle, FALSE, 0, dpi);
    const int across = frame.right - frame.left;
    const int down = frame.bottom - frame.top;
    const int footer = scaled(kFooterHeight);
    const SIZE panel = fitScrolling(settings.panel, settings.view,
                                    {scaled(settings.width + 2 * kMargin), scaled(settings.pageHeight)},
                                    {work.right - work.left - across, work.bottom - work.top - down - footer});
    const SIZE window{panel.cx + across, panel.cy + footer + down};
    RECT now{};
    GetWindowRect(settings.window, &now);
    SetWindowPos(settings.window, nullptr, std::max(work.left, std::min(now.left, work.right - window.cx)),
                 std::max(work.top, std::min(now.top, work.bottom - window.cy)), window.cx, window.cy,
                 SWP_NOZORDER | SWP_NOACTIVATE);
    placeFooter(panel.cy, panel.cx);
    scrollTo(settings.panel, settings.view, scrolled);
}

void showPage() {
    const POINT scrolled = settings.view.offset;
    scrollTo(settings.panel, settings.view, {});
    clearPage();
    addPage(shownMonitor());
    updateFields();
    updateStatus();
    fitContent();
    scrollTo(settings.panel, settings.view, scrolled);
    InvalidateRect(settings.window, nullptr, TRUE);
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

void layOut() {
    clearPage();
    while (const HWND child = GetWindow(settings.window, GW_CHILD)) DestroyWindow(child);
    settings.panel = CreateWindowExW(WS_EX_CONTROLPARENT, kPanelClass, L"", WS_CHILD | WS_VISIBLE, 0, 0,
                                     0, 0, settings.window, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!settings.panel) winrt::throw_last_error();
    themeControl(settings.panel);

    settings.enabled = add(WC_BUTTONW, L"&Use custom taskbar", WS_TABSTOP | BS_AUTOCHECKBOX, kMargin, kMargin, kListWidth,
                           22, kCheckbox);
    themeControl(settings.enabled);
    check(settings.enabled, settings.config.enabled);
    const int rows = static_cast<int>(settings.displays.size()) + 1;
    settings.pages = add(WC_LISTBOXW, L"",
                         WS_TABSTOP | LBS_NOTIFY | LBS_OWNERDRAWFIXED | LBS_HASSTRINGS | LBS_NOINTEGRALHEIGHT, kMargin,
                         kMargin + 36, kListWidth, rows * 32, kPages);
    themeControl(settings.pages);
    describe(settings.pages, L"Displays", L"");
    SendMessageW(settings.pages, LB_SETITEMHEIGHT, 0, scaled(32));
    SetWindowPos(settings.pages, nullptr, 0, 0, scaled(kListWidth), rows * scaled(32),
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    for (size_t i = 0; i < settings.displays.size(); ++i) {
        SendMessageW(settings.pages, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(pageName(i).c_str()));
    }
    SendMessageW(settings.pages, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"All displays"));
    const MonitorInfo* const shown = shownMonitor();
    const WPARAM selected = shown ? static_cast<WPARAM>(shown - settings.displays.data()) : settings.displays.size();
    SendMessageW(settings.pages, LB_SETCURSEL, selected, 0);
    settings.pageControls.clear();

    int height = std::max(kMinPageHeight, kMargin + 36 + rows * 32);
    for (const auto& monitor : settings.displays) {
        height = std::max(height, addPage(&monitor));
        clearPage();
    }
    height = std::max(height, addPage(nullptr));
    clearPage();
    settings.pageHeight = height + 8;

    addPage(shown);
    addFooter();
}

void build() {
    const bool busy = settings.busy;
    settings.busy = true;
    settings.problem.clear();
    refreshPalette();
    themeWindow(settings.window);
    settings.textScale = textScale();
    createFonts();
    const POINT scrolled = settings.view.offset;
    settings.view.offset = {};
    settings.displays = listMonitors();
    if (settings.shownDisplay && !shownMonitor()) {
        for (const auto& monitor : settings.displays) {
            if (monitor.primary) settings.shownDisplay = monitor.id;
        }
    }
    const RECT work = workArea();
    const int two = kListWidth + kGap + 2 * kColumnWidth + kGap;
    settings.columns = scaled(two + 2 * kMargin) < work.right - work.left ? 2 : 1;
    settings.width = settings.columns > 1 ? two : kListWidth + kGap + kColumnWidth;
    layOut();
    updateFields();
    updateStatus();
    fitContent();
    scrollTo(settings.panel, settings.view, scrolled);
    InvalidateRect(settings.window, nullptr, TRUE);
    watchMove();
    settings.focus = GetNextDlgTabItem(settings.window, nullptr, FALSE);
    if (GetFocus() == settings.window) SetFocus(settings.focus);
    settings.busy = busy;
}

void readDisplay(Config& config, const DisplayControls& controls) {
    const auto* const previous = settings.config.find(controls.id);
    MonitorConfig monitor = previous ? *previous : MonitorConfig{controls.id};
    if (controls.edge) {
        const LRESULT selected = selectionOf(controls.edge);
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
    const std::wstring tall = textOf(controls.height);
    const int height = _wtoi(tall.c_str());
    if (tall.empty()) {
        monitor.barHeight.reset();
    } else if (height >= kMinBarHeight && height <= kMaxBarHeight) {
        monitor.barHeight = height;
    } else {
        settings.problem = L"Height " + tall + L" not applied (" + controls.name + L"). Use " +
                           std::to_wstring(kMinBarHeight) + L" to " + std::to_wstring(kMaxBarHeight) +
                           L", or leave it empty.";
    }
    if (controls.combine) {
        const LRESULT selected = selectionOf(controls.combine);
        monitor.combine = selected > 0 ? std::optional(static_cast<Combine>(selected - 1)) : std::nullopt;
    }
    if (!controls.primary) {
        const LRESULT selected = selectionOf(controls.alignment);
        monitor.alignment = selected > 0 ? std::optional(static_cast<Alignment>(selected - 1)) : std::nullopt;
    }
    monitor.hideTaskbar = isChecked(controls.hideTaskbar);
    const bool hideStart = isChecked(controls.hideStart);
    if (hideStart != monitor.hideStart.value_or(config.extras.hideStart)) monitor.hideStart = hideStart;
    monitor.floating = isChecked(controls.floating);
    monitor.squareWhenMaximised = isChecked(controls.square);
    monitor.cornerRadius = positionOf(controls.radius);
    monitor.fit = isChecked(controls.fit);
    const int strength = positionOf(controls.strength);
    monitor.seeThrough = strength > 0 ? std::optional(strength) : std::nullopt;
    monitor.solidWhenMaximised = strength > 0 && isChecked(controls.solid);
    monitor.blur = positionOf(controls.blur);
    monitor.matchWindow = isChecked(controls.match);
    const auto picked = selectionOf(controls.colour);
    if (picked == 0 || picked == 1) {
        monitor.colour = picked == 1 ? std::optional(kAccentColour) : std::nullopt;
        if (SendMessageW(controls.colour, CB_GETCOUNT, 0, 0) > 3) showColour(controls.colour, monitor.colour);
    }
    if (monitor == (previous ? *previous : MonitorConfig{controls.id})) return;
    const auto saved = std::find_if(config.monitors.begin(), config.monitors.end(),
                                    [&](const auto& other) { return other.id == controls.id; });
    if (saved != config.monitors.end()) *saved = std::move(monitor);
    else if (monitor != MonitorConfig{controls.id}) config.monitors.push_back(std::move(monitor));
}

void readControls(Config& config) {
    settings.problem.clear();
    config.enabled = isChecked(settings.enabled);
    if (settings.display) readDisplay(config, *settings.display);
    const auto& shared = settings.shared;
    for (const auto& [box, member] : shared.extras) config.extras.*member = isChecked(box);
    for (const auto& [box, member] : shared.mouse) config.mouse.*member = isChecked(box);
    if (shared.dateFormat) config.extras.dateFormat = textOf(shared.dateFormat);
    if (shared.doubleClick) {
        const LRESULT selected = selectionOf(shared.doubleClick);
        if (selected >= 0) config.mouse.doubleClick = static_cast<DoubleClickAction>(selected);
    }
}

bool changeButtons(Config& config) {
    if (!settings.display || settings.display->id.empty()) return false;
    const std::wstring id = settings.display->id;
    const WindowsButtons before = readButtons();
    bool changed = false;
    for (auto& button : settings.display->buttons) {
        const bool hide = isChecked(button.box);
        if (hide == button.shown) continue;
        button.shown = hide;
        if (!settings.display->primary) {
            entryFor(config, id).*button.own = hide;
            continue;
        }
        const bool applied = changeButton(button.setting, hide);
        entryFor(config, id).*button.own = applied ? std::nullopt : std::optional(hide);
        const bool was = before.*button.hidden;
        if (!applied || was == hide) continue;
        changed = true;
        for (const auto& monitor : settings.displays) {
            if (monitor.primary || monitor.id.empty()) continue;
            auto& own = entryFor(config, monitor.id).*button.own;
            if (!own) own = was;
        }
    }
    return changed;
}

void changeWindowsSettings() {
    bool changed = false;
    for (const auto& choice : settings.windowsChoices) {
        const LRESULT selected = selectionOf(choice.list);
        if (selected != choice.shown) changed |= changeSetting(choice.setting, static_cast<DWORD>(selected));
    }
    if (changed) {
        announceSettings();
        watchMove();
    }
    showWindowsChoices();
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

void applyChanges() {
    KillTimer(settings.window, kApplyTimer);
    settings.applyPending = false;
    Config config = settings.config;
    readControls(config);
    const bool buttonsChanged = changeButtons(config);
    if (buttonsChanged) announceSettings();
    updateStatus();
    updateFields();
    showAutoHide();
    if (!settings.window) return;
    if (config != settings.config) commit(config);
    else if (buttonsChanged) apply(config);
    changeWindowsSettings();
}

void changeStartup() {
    const bool start = isChecked(settings.shared.startup);
    applyChanges();
    if (start) {
        store(settings.config);
        startWithWindows(settings.configFile);
    } else {
        stopStartingWithWindows();
    }
}

void changeSeconds() {
    const bool seconds = isChecked(settings.shared.seconds);
    applyChanges();
    if (changeSetting(kClockSeconds, seconds ? 1 : 0)) announceSettings();
}

void setWindowsHiding(bool hide) {
    if (!hide || mainEdgeSetting() == static_cast<DWORD>(Edge::bottom)) changeAutoHide(hide);
}

void changeHiding() {
    if (!settings.display) return;
    const bool enabled = isChecked(settings.enabled);
    const std::wstring changed = settings.display->id;
    const LRESULT selected = selectionOf(settings.display->autoHide);
    if (selected < 0) return;
    const auto picked = static_cast<AutoHide>(selected);
    AutoHide main = AutoHide::never;
    bool mainHidden = false;
    std::vector<std::pair<std::wstring, AutoHide>> clicked;
    for (const auto& [monitor, shown] : shownHiding()) {
        const AutoHide choice = monitor->id == changed ? picked : shown;
        if (monitor->primary) {
            main = choice;
            mainHidden = taskbarHidden(settings.config, settings.displays, *monitor, onAllDisplays());
        }
        if (enabled || monitor->primary) clicked.emplace_back(monitor->id, choice);
    }
    applyChanges();
    if (!settings.window) return;
    Config config = settings.config;
    for (const auto& [id, choice] : clicked) {
        if (!id.empty()) entryFor(config, id).autoHide = choice;
    }
    const auto always = [](const auto& display) { return display.second == AutoHide::always; };
    if (std::ranges::all_of(clicked, always)) config.autoHide = true;
    if (std::ranges::none_of(clicked, always)) config.autoHide = false;
    if (config != settings.config) commit(config);
    if (!mainHidden && main != AutoHide::maximised) setWindowsHiding(main == AutoHide::always);
    showAutoHide();
}

bool confirmReset() {
    const TASKDIALOG_BUTTON reset{kConfirmReset, L"Reset"};
    TASKDIALOGCONFIG dialog{sizeof(dialog)};
    dialog.hwndParent = settings.window;
    dialog.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_POSITION_RELATIVE_TO_WINDOW;
    dialog.dwCommonButtons = TDCBF_CANCEL_BUTTON;
    dialog.pszWindowTitle = L"Sashbar";
    dialog.pszMainInstruction = L"Reset to default?";
    dialog.pszContent =
        L"This clears Sashbar's settings on every display, puts your taskbar back to how it was before Sashbar "
        L"and stops Sashbar starting when you sign in.";
    dialog.cButtons = 1;
    dialog.pButtons = &reset;
    dialog.nDefaultButton = IDCANCEL;
    int chosen = IDCANCEL;
    winrt::check_hresult(TaskDialogIndirect(&dialog, &chosen, nullptr, nullptr));
    return chosen == kConfirmReset;
}

void resetToDefault() {
    applyChanges();
    if (!confirmReset()) return;
    settings.problem.clear();
    commit(Config{});
    check(settings.enabled, settings.config.enabled);
    if (restoreSettings()) announceSettings();
    stopStartingWithWindows();
    showPage();
    watchMove();
}

void forgetChoosing(HWND list, std::optional<unsigned> saved) {
    if (selectionOf(list) != SendMessageW(list, CB_GETCOUNT, 0, 0) - 1) return;
    SendMessageW(list, CB_SETCURSEL, !saved ? 0 : *saved == kAccentColour ? 1 : 2, 0);
}

std::optional<unsigned> pickColour(std::optional<unsigned> current) {
    static COLORREF custom[16]{};
    const auto swapped = [](unsigned value) { return RGB(value >> 16 & 0xFF, value >> 8 & 0xFF, value & 0xFF); };
    CHOOSECOLORW dialog{sizeof(dialog)};
    dialog.hwndOwner = settings.window;
    dialog.lpCustColors = custom;
    dialog.rgbResult = swapped(current.value_or(0x1C1C1C));
    dialog.Flags = CC_RGBINIT | CC_FULLOPEN;
    if (!ChooseColorW(&dialog)) return std::nullopt;
    return static_cast<unsigned>(GetRValue(dialog.rgbResult) << 16 | GetGValue(dialog.rgbResult) << 8 |
                                 GetBValue(dialog.rgbResult));
}

void chooseColour() {
    applyChanges();
    if (!settings.window || !settings.display) return;
    const HWND list = settings.display->colour;
    if (selectionOf(list) != SendMessageW(list, CB_GETCOUNT, 0, 0) - 1) return;
    const std::wstring id = settings.display->id;
    const auto* const saved = settings.config.find(id);
    const std::optional<unsigned> current = saved ? saved->colour : std::nullopt;
    const std::optional<unsigned> picked = pickColour(current == kAccentColour ? std::nullopt : current);
    if (!settings.window || !settings.display || settings.display->id != id) return;
    if (picked) {
        Config config = settings.config;
        entryFor(config, id).colour = picked;
        if (config != settings.config) commit(config);
    }
    showColour(settings.display->colour, picked ? picked : current);
}

void switchPage() {
    const LRESULT selected = SendMessageW(settings.pages, LB_GETCURSEL, 0, 0);
    if (selected < 0) return;
    applyChanges();
    const size_t index = static_cast<size_t>(selected);
    if (index < settings.displays.size()) settings.shownDisplay = settings.displays[index].id;
    else settings.shownDisplay.reset();
    showPage();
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
        try {
            build();
            updateStatus();
        } catch (...) {
        }
    }
    settings.busy = false;
}

void refresh() {
    KillTimer(settings.window, kRefreshTimer);
    if (settings.busy || settings.applyPending || SendMessageW(GetFocus(), CB_GETDROPPEDSTATE, 0, 0)) {
        SetTimer(settings.window, kRefreshTimer, kRefreshDelayMs, nullptr);
        return;
    }
    run([] {
        showWindowsChoices();
        if (settings.shared.seconds) check(settings.shared.seconds, readSetting(kClockSeconds) != 0);
        showAutoHide();
        updateFields();
    });
}

void applySoon() {
    settings.applyPending = true;
    SetTimer(settings.window, kApplyTimer, kApplyDelayMs, nullptr);
}

void rebuildSoon() { SetTimer(settings.window, kRebuildTimer, kRebuildDelayMs, nullptr); }

void rebuild() {
    if (settings.busy || SendMessageW(GetFocus(), CB_GETDROPPEDSTATE, 0, 0)) return;
    KillTimer(settings.window, kRebuildTimer);
    run(applyChanges);
    if (settings.window) run(build);
}

void close() {
    const bool alreadyShown = !settings.problem.empty();
    run(applyChanges);
    if (settings.problem.empty() || alreadyShown) DestroyWindow(settings.window);
}

void handleCommand(int id, int event) {
    if (id == IDOK) run(applyChanges);
    if (id == IDCANCEL) close();
    if (id == kRestart && event == BN_CLICKED) {
        run(applyChanges);
        if (const HWND app = FindWindowW(kAppClass, nullptr)) PostMessageW(app, WM_COMMAND, kCommandRestartExplorer, 0);
    }
    if (id == kReset && event == BN_CLICKED) run(resetToDefault);
    if (id == kPages && event == LBN_SELCHANGE) run(switchPage);
    if (id == kHide && event == CBN_SELCHANGE) run(changeHiding);
    if ((id == kCheckbox || id == kSwitch) && event == BN_CLICKED) run(applyChanges);
    if (id == kSeconds && event == BN_CLICKED) run(changeSeconds);
    if (id == kStartup && event == BN_CLICKED) run(changeStartup);
    if ((id == kList || id == kColour) && event == CBN_SELCHANGE && !settings.busy) applySoon();
    if (id == kColour && (event == CBN_DROPDOWN || event == CBN_KILLFOCUS) && settings.display) {
        const auto* const saved = settings.config.find(settings.display->id);
        forgetChoosing(settings.display->colour, saved ? saved->colour : std::nullopt);
    }
    if (id == kColour && event == CBN_CLOSEUP && !settings.busy) SetTimer(settings.window, kColourTimer, 0, nullptr);
    if ((id == kWidth || id == kHeight || id == kDateFormat) && event == EN_KILLFOCUS) run(applyChanges);
}

void slide(HWND slider, int request) {
    if (!settings.display) return;
    const auto& controls = *settings.display;
    if (slider == controls.strength) {
        SetWindowTextW(controls.strengthValue, strengthText(positionOf(slider)).c_str());
    } else if (slider == controls.radius) {
        SetWindowTextW(controls.radiusValue, std::to_wstring(positionOf(slider)).c_str());
    } else if (slider == controls.blur) {
        SetWindowTextW(controls.blurValue, blurText(positionOf(slider)).c_str());
    } else {
        return;
    }
    updateFields();
    if (request == TB_ENDTRACK) run(applyChanges);
}

LRESULT colourControl(HDC dc, HWND control, HBRUSH brush, COLORREF background) {
    const Palette& colours = palette();
    SetTextColor(dc, colours.text);
    SetBkColor(dc, background);
    if (GetDlgCtrlID(control) == kLine) return reinterpret_cast<LRESULT>(colours.lineBrush);
    return reinterpret_cast<LRESULT>(brush);
}

LRESULT CALLBACK panelProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
        case WM_COMMAND:
        case WM_NOTIFY:
        case WM_DRAWITEM:
        case WM_HSCROLL:
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN:
        case WM_CTLCOLORLISTBOX:
        case WM_CTLCOLOREDIT:
            return SendMessageW(GetParent(window), message, wParam, lParam);
        case WM_SETFOCUS:
            SetFocus(settings.enabled);
            return 0;
        case WM_MOUSEWHEEL:
        case WM_MOUSEHWHEEL:
            return 0;
        case WM_ERASEBKGND: {
            RECT client{};
            GetClientRect(window, &client);
            FillRect(reinterpret_cast<HDC>(wParam), &client, palette().backgroundBrush);
            return 1;
        }
    }
    return DefWindowProcW(window, message, wParam, lParam);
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
            if (wParam == kColourTimer) {
                KillTimer(window, kColourTimer);
                run(chooseColour);
            } else if (wParam == kRebuildTimer) rebuild();
            else if (wParam == kRefreshTimer) refresh();
            else if (wParam == kMoveTimer) run(checkMove);
            else if (SendMessageW(GetFocus(), CB_GETDROPPEDSTATE, 0, 0)) applySoon();
            else run(applyChanges);
            return 0;
        case WM_ACTIVATE:
            if (LOWORD(wParam) == WA_INACTIVE) {
                if (const HWND focus = GetFocus(); IsChild(window, focus)) settings.focus = focus;
            } else if (!settings.busy) {
                run([] {
                    applyChanges();
                    if (settings.shared.startup) check(settings.shared.startup, startsWithWindows());
                    if (settings.shared.seconds) check(settings.shared.seconds, readSetting(kClockSeconds) != 0);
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
        case WM_HSCROLL:
            if (!lParam) break;
            slide(reinterpret_cast<HWND>(lParam), LOWORD(wParam));
            return 0;
        case WM_NOTIFY: {
            const auto& header = *reinterpret_cast<const NMHDR*>(lParam);
            const int id = static_cast<int>(header.idFrom);
            const bool box = id == kCheckbox || id == kSwitch || id == kSeconds || id == kStartup;
            if (header.code != NM_CUSTOMDRAW || !box || !palette().dark) break;
            const auto& draw = *reinterpret_cast<const NMCUSTOMDRAW*>(lParam);
            if (draw.dwDrawStage != CDDS_PREPAINT) break;
            drawCheckBox(draw, settings.font);
            return CDRF_SKIPDEFAULT;
        }
        case WM_DRAWITEM:
            if (wParam != kPages) break;
            drawPageItem(*reinterpret_cast<const DRAWITEMSTRUCT*>(lParam), scaled(3), scaled(12));
            return TRUE;
        case WM_ERASEBKGND: {
            RECT client{};
            GetClientRect(window, &client);
            FillRect(reinterpret_cast<HDC>(wParam), &client, palette().backgroundBrush);
            return 1;
        }
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN:
        case WM_CTLCOLORLISTBOX:
            return colourControl(reinterpret_cast<HDC>(wParam), reinterpret_cast<HWND>(lParam), palette().backgroundBrush,
                                 palette().background);
        case WM_CTLCOLOREDIT:
            return colourControl(reinterpret_cast<HDC>(wParam), reinterpret_cast<HWND>(lParam), palette().fieldBrush,
                                 palette().field);
        case WM_MOUSEWHEEL:
        case WM_MOUSEHWHEEL:
            if (settings.panel) SendMessageW(settings.panel, message, wParam, lParam);
            return 0;
        case WM_SIZE:
            if (wParam == SIZE_RESTORED && settings.refitOnRestore) fitContent();
            break;
        case WM_SETTINGCHANGE:
            if (settings.panel) SetTimer(window, kRefreshTimer, kRefreshDelayMs, nullptr);
            if (wParam == SPI_SETWORKAREA && settings.panel) fitContent();
            if (wParam == SPI_SETHIGHCONTRAST || textScale() != settings.textScale ||
                (lParam && std::wstring_view(reinterpret_cast<const wchar_t*>(lParam)) == L"ImmersiveColorSet")) {
                rebuildSoon();
                return 0;
            }
            break;
        case WM_SYSCOLORCHANGE:
            rebuildSoon();
            return 0;
        case WM_DPICHANGED: {
            const RECT& area = *reinterpret_cast<const RECT*>(lParam);
            SetWindowPos(window, nullptr, area.left, area.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            rebuildSoon();
            return 0;
        }
        case WM_DISPLAYCHANGE:
            rebuildSoon();
            return 0;
        case WM_DESTROY:
            settings.pageControls.clear();
            settings.windowsChoices.clear();
            settings.display.reset();
            settings.shared = {};
            settings.mainPosition = nullptr;
            settings.footer = {};
            settings.panel = nullptr;
            settings.focus = nullptr;
            settings.applyPending = false;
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
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(kAppIcon));
    RegisterClassW(&windowClass);
    WNDCLASSW panelClass{};
    panelClass.hInstance = instance;
    panelClass.lpszClassName = kPanelClass;
    panelClass.lpfnWndProc = panelProc;
    panelClass.hCursor = windowClass.hCursor;
    RegisterClassW(&panelClass);

    settings.config = config;
    settings.configFile = configFile;
    settings.saved = std::move(saved);
    settings.statusText = status;
    settings.view = {};
    settings.shownDisplay.reset();
    for (const auto& monitor : listMonitors()) {
        if (monitor.primary) settings.shownDisplay = monitor.id;
    }
    const INITCOMMONCONTROLSEX classes{sizeof(classes), ICC_STANDARD_CLASSES | ICC_BAR_CLASSES};
    InitCommonControlsEx(&classes);
    settings.accessibility = winrt::try_create_instance<IAccPropServices>(CLSID_AccPropServices);
    settings.busy = true;
    settings.window = CreateWindowExW(0, kClass, L"Sashbar settings", kStyle, CW_USEDEFAULT, CW_USEDEFAULT, 0, 0, nullptr,
                                      nullptr, instance, nullptr);
    if (!settings.window) winrt::throw_last_error();
    build();
    settings.busy = false;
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
