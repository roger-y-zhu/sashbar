#include "app/see_through_dialog.h"

#include <commctrl.h>
#include <windowsx.h>

#include <utility>

#include "app/resource.h"
#include "app/scroll_view.h"

namespace {

struct Dialog {
    std::vector<DisplayLook> displays;
    LookChanged changed;
    size_t selected = 0;
    ScrollView view{.followsDpi = true};
};

int strengthOf(HWND window) {
    return static_cast<int>(SendDlgItemMessageW(window, kSeeThroughSlider, TBM_GETPOS, 0, 0));
}

void showStrength(HWND window) {
    const int strength = strengthOf(window);
    const std::wstring text = strength ? std::to_wstring(strength) + L"%" : L"Off";
    SetDlgItemTextW(window, kSeeThroughValue, text.c_str());
    EnableWindow(GetDlgItem(window, kSeeThroughSolid), strength > 0);
}

void show(HWND window, const Dialog& dialog) {
    const DisplayLook& display = dialog.displays[dialog.selected];
    SendDlgItemMessageW(window, kSeeThroughSlider, TBM_SETPOS, TRUE, display.strength);
    CheckDlgButton(window, kSeeThroughSolid, display.solidWhenMaximised ? BST_CHECKED : BST_UNCHECKED);
    showStrength(window);
}

void apply(HWND window, Dialog& dialog) {
    DisplayLook next = dialog.displays[dialog.selected];
    next.strength = strengthOf(window);
    next.solidWhenMaximised = next.strength > 0 && IsDlgButtonChecked(window, kSeeThroughSolid) == BST_CHECKED;
    if (next == dialog.displays[dialog.selected]) return;
    dialog.changed(next);
    dialog.displays[dialog.selected] = next;
    show(window, dialog);
}

INT_PTR CALLBACK dialogProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_INITDIALOG) {
        SetWindowLongPtrW(window, DWLP_USER, lParam);
        auto& dialog = *reinterpret_cast<Dialog*>(lParam);
        const HWND list = GetDlgItem(window, kSeeThroughDisplay);
        for (const auto& display : dialog.displays) ComboBox_AddString(list, display.name.c_str());
        ComboBox_SetCurSel(list, 0);
        SendDlgItemMessageW(window, kSeeThroughSlider, TBM_SETRANGE, FALSE, MAKELPARAM(0, 100));
        SendDlgItemMessageW(window, kSeeThroughSlider, TBM_SETPAGESIZE, 0, 10);
        show(window, dialog);
        RECT client{};
        GetClientRect(window, &client);
        fitScrolling(window, dialog.view, {client.right, client.bottom});
        return TRUE;
    }
    auto* const dialog = reinterpret_cast<Dialog*>(GetWindowLongPtrW(window, DWLP_USER));
    if (!dialog) return FALSE;
    if (message == WM_DISPLAYCHANGE) {
        EndDialog(window, IDCANCEL);
        return TRUE;
    }
    if (message == WM_HSCROLL) {
        showStrength(window);
        if (LOWORD(wParam) == TB_ENDTRACK) apply(window, *dialog);
        return TRUE;
    }
    if (message != WM_COMMAND) return FALSE;
    const int id = LOWORD(wParam);
    if (id == kSeeThroughDisplay && HIWORD(wParam) == CBN_SELCHANGE) {
        apply(window, *dialog);
        const int selected = ComboBox_GetCurSel(GetDlgItem(window, kSeeThroughDisplay));
        if (selected >= 0) dialog->selected = static_cast<size_t>(selected);
        show(window, *dialog);
    }
    if (id == kSeeThroughSolid && HIWORD(wParam) == BN_CLICKED) apply(window, *dialog);
    if (id == IDCANCEL) {
        apply(window, *dialog);
        EndDialog(window, IDCANCEL);
    }
    return TRUE;
}

}

void editSeeThrough(HWND owner, std::vector<DisplayLook> displays, LookChanged changed) {
    if (displays.empty()) return;
    const INITCOMMONCONTROLSEX classes{sizeof(classes), ICC_BAR_CLASSES};
    InitCommonControlsEx(&classes);
    Dialog dialog{std::move(displays), std::move(changed)};
    DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(kSeeThroughDialog), owner, dialogProc,
                    reinterpret_cast<LPARAM>(&dialog));
}
