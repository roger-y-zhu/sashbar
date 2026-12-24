#include "app/mouse_dialog.h"

#include <windowsx.h>

#include <exception>
#include <utility>

#include "app/resource.h"

namespace {

struct Dialog {
    MouseShortcuts shortcuts;
    const std::function<void(const MouseShortcuts&)>& changed;
    std::exception_ptr failure;
};

constexpr std::pair<int, bool MouseShortcuts::*> kSwitches[] = {
    {kMouseScrollVolume, &MouseShortcuts::scrollVolume},
    {kMouseMiddleClickClose, &MouseShortcuts::middleClickClose},
    {kMouseCycleGroup, &MouseShortcuts::cycleGroup},
    {kMouseScrollSwitch, &MouseShortcuts::scrollSwitch}};

void showMouseChoices(HWND dialog, const MouseShortcuts& shortcuts) {
    for (const auto& [id, member] : kSwitches) CheckDlgButton(dialog, id, shortcuts.*member ? BST_CHECKED : BST_UNCHECKED);
    const HWND list = GetDlgItem(dialog, kMouseDoubleClick);
    for (const wchar_t* name : {L"Do nothing", L"Show the desktop", L"Open Task Manager"}) ComboBox_AddString(list, name);
    ComboBox_SetCurSel(list, static_cast<int>(shortcuts.doubleClick));
}

MouseShortcuts readMouseChoices(HWND dialog) {
    MouseShortcuts shortcuts;
    for (const auto& [id, member] : kSwitches) shortcuts.*member = IsDlgButtonChecked(dialog, id) == BST_CHECKED;
    const int selected = ComboBox_GetCurSel(GetDlgItem(dialog, kMouseDoubleClick));
    if (selected > 0) shortcuts.doubleClick = static_cast<DoubleClickAction>(selected);
    return shortcuts;
}

INT_PTR CALLBACK dialogProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_INITDIALOG) {
        SetWindowLongPtrW(window, DWLP_USER, lParam);
        showMouseChoices(window, reinterpret_cast<const Dialog*>(lParam)->shortcuts);
        return TRUE;
    }
    if (message != WM_COMMAND) return FALSE;
    if (LOWORD(wParam) == IDOK || LOWORD(wParam) == IDCANCEL) {
        EndDialog(window, 0);
        return TRUE;
    }
    auto& dialog = *reinterpret_cast<Dialog*>(GetWindowLongPtrW(window, DWLP_USER));
    const MouseShortcuts shortcuts = readMouseChoices(window);
    if (shortcuts == dialog.shortcuts) return FALSE;
    dialog.shortcuts = shortcuts;
    try {
        dialog.changed(shortcuts);
    } catch (...) {
        dialog.failure = std::current_exception();
        EndDialog(window, 0);
    }
    return TRUE;
}

}

void showMouseDialog(HWND owner, const MouseShortcuts& current, const std::function<void(const MouseShortcuts&)>& changed) {
    Dialog dialog{current, changed, {}};
    DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(kMouseDialog), owner, dialogProc,
                    reinterpret_cast<LPARAM>(&dialog));
    if (dialog.failure) std::rethrow_exception(dialog.failure);
}
