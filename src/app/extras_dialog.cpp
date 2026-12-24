#include "app/extras_dialog.h"

#include "app/resource.h"

namespace {

struct Choices {
    Extras extras;
    bool seconds;
};

INT_PTR CALLBACK dialogProc(HWND dialog, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_INITDIALOG) {
        SetWindowLongPtrW(dialog, DWLP_USER, lParam);
        const auto& choices = *reinterpret_cast<const Choices*>(lParam);
        const auto check = [&](int id, bool on) { CheckDlgButton(dialog, id, on ? BST_CHECKED : BST_UNCHECKED); };
        check(kExtrasCompactClock, choices.extras.compactClock);
        check(kExtrasSeconds, choices.seconds);
        check(kExtrasWeekday, choices.extras.weekday);
        check(kExtrasTighterTray, choices.extras.tighterTray);
        check(kExtrasHideStart, choices.extras.hideStart);
        SendDlgItemMessageW(dialog, kExtrasDateFormat, EM_SETLIMITTEXT, kMaxDateFormatLength, 0);
        SetDlgItemTextW(dialog, kExtrasDateFormat, choices.extras.dateFormat.c_str());
        return TRUE;
    }
    if (message != WM_COMMAND) return FALSE;
    if (LOWORD(wParam) == IDOK) {
        auto& choices = *reinterpret_cast<Choices*>(GetWindowLongPtrW(dialog, DWLP_USER));
        const auto checked = [&](int id) { return IsDlgButtonChecked(dialog, id) == BST_CHECKED; };
        choices.extras.compactClock = checked(kExtrasCompactClock);
        choices.seconds = checked(kExtrasSeconds);
        choices.extras.weekday = checked(kExtrasWeekday);
        choices.extras.tighterTray = checked(kExtrasTighterTray);
        choices.extras.hideStart = checked(kExtrasHideStart);
        wchar_t format[kMaxDateFormatLength + 1]{};
        GetDlgItemTextW(dialog, kExtrasDateFormat, format, ARRAYSIZE(format));
        choices.extras.dateFormat = format;
    }
    if (LOWORD(wParam) == IDOK || LOWORD(wParam) == IDCANCEL) {
        EndDialog(dialog, LOWORD(wParam));
        return TRUE;
    }
    return FALSE;
}

}

bool editExtras(HWND owner, Extras& extras, bool& seconds) {
    Choices choices{extras, seconds};
    if (DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(kExtrasDialog), owner, dialogProc,
                        reinterpret_cast<LPARAM>(&choices)) != IDOK) {
        return false;
    }
    extras = choices.extras;
    seconds = choices.seconds;
    return true;
}
