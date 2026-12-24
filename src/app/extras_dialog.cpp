#include "app/extras_dialog.h"

#include "app/resource.h"

namespace {

struct Choices {
    Extras extras;
    bool seconds;
    ExtrasChanged changed;
    bool showing = false;
};

void show(HWND dialog, Choices& choices) {
    choices.showing = true;
    const auto check = [&](int id, bool on) { CheckDlgButton(dialog, id, on ? BST_CHECKED : BST_UNCHECKED); };
    check(kExtrasCompactClock, choices.extras.compactClock);
    check(kExtrasSeconds, choices.seconds);
    check(kExtrasWeekday, choices.extras.weekday);
    check(kExtrasTighterTray, choices.extras.tighterTray);
    check(kExtrasHideStart, choices.extras.hideStart);
    SetDlgItemTextW(dialog, kExtrasDateFormat, choices.extras.dateFormat.c_str());
    choices.showing = false;
}

void apply(HWND dialog, Choices& choices) {
    const auto checked = [&](int id) { return IsDlgButtonChecked(dialog, id) == BST_CHECKED; };
    Extras extras = choices.extras;
    extras.compactClock = checked(kExtrasCompactClock);
    extras.weekday = checked(kExtrasWeekday);
    extras.tighterTray = checked(kExtrasTighterTray);
    extras.hideStart = checked(kExtrasHideStart);
    wchar_t format[kMaxDateFormatLength + 1]{};
    GetDlgItemTextW(dialog, kExtrasDateFormat, format, ARRAYSIZE(format));
    extras.dateFormat = format;
    bool seconds = checked(kExtrasSeconds);
    if (extras == choices.extras && seconds == choices.seconds) return;
    choices.changed(extras, seconds);
    choices.extras = extras;
    choices.seconds = seconds;
    show(dialog, choices);
}

INT_PTR CALLBACK dialogProc(HWND dialog, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_INITDIALOG) {
        SetWindowLongPtrW(dialog, DWLP_USER, lParam);
        SendDlgItemMessageW(dialog, kExtrasDateFormat, EM_SETLIMITTEXT, kMaxDateFormatLength, 0);
        show(dialog, *reinterpret_cast<Choices*>(lParam));
        return TRUE;
    }
    auto* const choices = reinterpret_cast<Choices*>(GetWindowLongPtrW(dialog, DWLP_USER));
    if (message != WM_COMMAND || !choices || choices->showing) return FALSE;
    const int id = LOWORD(wParam);
    const int event = HIWORD(wParam);
    const bool typed = id == kExtrasDateFormat;
    if (typed ? event == EN_KILLFOCUS : event == BN_CLICKED) apply(dialog, *choices);
    if (id == IDOK) apply(dialog, *choices);
    if (id == IDCANCEL) {
        apply(dialog, *choices);
        EndDialog(dialog, IDCANCEL);
    }
    return TRUE;
}

}

void editExtras(HWND owner, const Extras& extras, bool seconds, ExtrasChanged changed) {
    Choices choices{extras, seconds, std::move(changed)};
    DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(kExtrasDialog), owner, dialogProc,
                    reinterpret_cast<LPARAM>(&choices));
}
