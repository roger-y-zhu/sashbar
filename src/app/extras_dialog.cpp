#include "app/extras_dialog.h"

#include <windowsx.h>

#include <utility>

#include "app/resource.h"
#include "app/scroll_view.h"

namespace {

struct Dialog {
    ExtrasChoices choices;
    ExtrasChanged changed;
    bool showing = false;
    ScrollView view{.followsDpi = true};
};

constexpr std::pair<int, bool Extras::*> kExtraSwitches[] = {
    {kExtrasCompactClock, &Extras::compactClock},
    {kExtrasWeekday, &Extras::weekday},
    {kExtrasTighterTray, &Extras::tighterTray},
    {kExtrasHideStart, &Extras::hideStart}};

constexpr std::pair<int, bool MouseShortcuts::*> kMouseSwitches[] = {
    {kMouseScrollVolume, &MouseShortcuts::scrollVolume},
    {kMouseMiddleClickClose, &MouseShortcuts::middleClickClose},
    {kMouseCycleGroup, &MouseShortcuts::cycleGroup},
    {kMouseScrollSwitch, &MouseShortcuts::scrollSwitch}};

void show(HWND window, Dialog& dialog) {
    dialog.showing = true;
    const auto& [extras, seconds, mouse] = dialog.choices;
    const auto check = [&](int id, bool on) { CheckDlgButton(window, id, on ? BST_CHECKED : BST_UNCHECKED); };
    for (const auto& [id, member] : kExtraSwitches) check(id, extras.*member);
    for (const auto& [id, member] : kMouseSwitches) check(id, mouse.*member);
    check(kExtrasSeconds, seconds);
    SetDlgItemTextW(window, kExtrasDateFormat, extras.dateFormat.c_str());
    ComboBox_SetCurSel(GetDlgItem(window, kMouseDoubleClick), static_cast<int>(mouse.doubleClick));
    dialog.showing = false;
}

ExtrasChoices read(HWND window) {
    const auto checked = [&](int id) { return IsDlgButtonChecked(window, id) == BST_CHECKED; };
    ExtrasChoices choices;
    for (const auto& [id, member] : kExtraSwitches) choices.extras.*member = checked(id);
    for (const auto& [id, member] : kMouseSwitches) choices.mouse.*member = checked(id);
    choices.seconds = checked(kExtrasSeconds);
    wchar_t format[kMaxDateFormatLength + 1]{};
    GetDlgItemTextW(window, kExtrasDateFormat, format, ARRAYSIZE(format));
    choices.extras.dateFormat = format;
    const int selected = ComboBox_GetCurSel(GetDlgItem(window, kMouseDoubleClick));
    if (selected > 0) choices.mouse.doubleClick = static_cast<DoubleClickAction>(selected);
    return choices;
}

void apply(HWND window, Dialog& dialog) {
    ExtrasChoices choices = read(window);
    if (choices == dialog.choices) return;
    dialog.changed(choices);
    dialog.choices = choices;
    show(window, dialog);
}

INT_PTR CALLBACK dialogProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_INITDIALOG) {
        SetWindowLongPtrW(window, DWLP_USER, lParam);
        SendDlgItemMessageW(window, kExtrasDateFormat, EM_SETLIMITTEXT, kMaxDateFormatLength, 0);
        const HWND list = GetDlgItem(window, kMouseDoubleClick);
        for (const wchar_t* name : {L"Do nothing", L"Show the desktop", L"Open Task Manager"}) ComboBox_AddString(list, name);
        show(window, *reinterpret_cast<Dialog*>(lParam));
        RECT client{};
        GetClientRect(window, &client);
        fitScrolling(window, reinterpret_cast<Dialog*>(lParam)->view, {client.right, client.bottom});
        return TRUE;
    }
    auto* const dialog = reinterpret_cast<Dialog*>(GetWindowLongPtrW(window, DWLP_USER));
    if (message != WM_COMMAND || !dialog || dialog->showing) return FALSE;
    const int id = LOWORD(wParam);
    const int event = HIWORD(wParam);
    bool changed = false;
    if (id == kExtrasDateFormat) changed = event == EN_KILLFOCUS;
    else if (id == kMouseDoubleClick) changed = event == CBN_SELCHANGE;
    else changed = event == BN_CLICKED;
    if (changed) apply(window, *dialog);
    if (id == IDCANCEL) EndDialog(window, IDCANCEL);
    return TRUE;
}

}

void editExtras(HWND owner, const ExtrasChoices& current, ExtrasChanged changed) {
    Dialog dialog{current, std::move(changed)};
    DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(kExtrasDialog), owner, dialogProc,
                    reinterpret_cast<LPARAM>(&dialog));
}
