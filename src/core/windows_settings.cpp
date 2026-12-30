#include "core/windows_settings.h"

#include <shellapi.h>

#include <stdexcept>
#include <string>

namespace {

constexpr wchar_t kOriginalsKey[] = L"Software\\Sashbar\\Original";
constexpr DWORD kNotSet = MAXDWORD;
constexpr wchar_t kHeldAutoHide[] = L"AutoHideHeld";
constexpr wchar_t kShownSearchMode[] = L"SearchModeShown";

void check(LSTATUS status) {
    if (status != ERROR_SUCCESS) {
        throw std::runtime_error("cannot change the Windows taskbar settings (Windows error " + std::to_string(status) + ")");
    }
}

DWORD read(HKEY user, const wchar_t* key, const wchar_t* name, DWORD fallback) {
    DWORD value = 0;
    DWORD size = sizeof(value);
    const LSTATUS status = RegGetValueW(user, key, name, RRF_RT_REG_DWORD, nullptr, &value, &size);
    if (status == ERROR_FILE_NOT_FOUND) return fallback;
    check(status);
    return value;
}

void write(HKEY user, const wchar_t* key, const wchar_t* name, DWORD value) {
    check(RegSetKeyValueW(user, key, name, REG_DWORD, &value, sizeof(value)));
}

bool hasOriginal(HKEY user, const WindowsSetting& setting) {
    return RegGetValueW(user, kOriginalsKey, setting.name, RRF_RT_REG_DWORD, nullptr, nullptr, nullptr) == ERROR_SUCCESS;
}

UINT_PTR taskbarState() {
    APPBARDATA data{sizeof(data)};
    return SHAppBarMessage(ABM_GETSTATE, &data);
}

LSTATUS tryChange(const WindowsSetting& setting, DWORD value, HKEY user) {
    const bool first = !hasOriginal(user, setting);
    if (first) write(user, kOriginalsKey, setting.name, read(user, setting.key, setting.name, kNotSet));
    const LSTATUS status = RegSetKeyValueW(user, setting.key, setting.name, REG_DWORD, &value, sizeof(value));
    if (status != ERROR_SUCCESS && first) RegDeleteKeyValueW(user, kOriginalsKey, setting.name);
    return status;
}

}

DWORD readSetting(const WindowsSetting& setting, HKEY user) {
    return read(user, setting.key, setting.name, setting.fallback);
}

bool changeSetting(const WindowsSetting& setting, DWORD value, HKEY user) {
    if (readSetting(setting, user) == value) return false;
    check(tryChange(setting, value, user));
    return true;
}

WindowsButtons readButtons(HKEY user) {
    const DWORD search = readSetting(kSearchBox, user);
    DWORD mode = search ? search : read(user, kOriginalsKey, kShownSearchMode, kSearchIconMode);
    if (mode < 1 || mode > kMaxSearchMode) mode = kSearchIconMode;
    return {search == 0, readSetting(kTaskViewButton, user) == 0, readSetting(kWidgetsButton, user) == 0,
            static_cast<int>(mode)};
}

void rememberSearchMode(HKEY user) {
    const DWORD mode = readSetting(kSearchBox, user);
    if (mode && read(user, kOriginalsKey, kShownSearchMode, kNotSet) != mode) write(user, kOriginalsKey, kShownSearchMode, mode);
}

bool changeButton(const WindowsSetting& setting, bool hide, HKEY user) {
    const DWORD current = readSetting(setting, user);
    if ((current == 0) == hide) return true;
    DWORD value = hide ? 0 : 1;
    if (setting.key == kSearchBox.key) {
        if (hide) write(user, kOriginalsKey, kShownSearchMode, current);
        else value = static_cast<DWORD>(readButtons(user).searchMode);
    }
    const LSTATUS status = tryChange(setting, value, user);
    if (status == ERROR_ACCESS_DENIED) return false;
    check(status);
    return true;
}

bool isAutoHideOn() { return (taskbarState() & ABS_AUTOHIDE) != 0; }

void setAutoHide(bool on) {
    APPBARDATA data{sizeof(data)};
    const UINT_PTR state = taskbarState();
    data.lParam = static_cast<LPARAM>(on ? state | ABS_AUTOHIDE : state & ~static_cast<UINT_PTR>(ABS_AUTOHIDE));
    SHAppBarMessage(ABM_SETSTATE, &data);
}

bool changeAutoHide(bool on, HKEY user) {
    if (isAutoHideOn() == on) return false;
    if (!hasOriginal(user, kAutoHide)) write(user, kOriginalsKey, kAutoHide.name, on ? 0 : 1);
    setAutoHide(on);
    return true;
}

bool autoHideBefore(HKEY user) {
    const DWORD held = read(user, kOriginalsKey, kHeldAutoHide, kNotSet);
    return held == kNotSet ? isAutoHideOn() : held != 0;
}

void holdAutoHide(HKEY user) {
    if (read(user, kOriginalsKey, kHeldAutoHide, kNotSet) != kNotSet) return;
    write(user, kOriginalsKey, kHeldAutoHide, isAutoHideOn() ? 1 : 0);
}

void releaseAutoHide(bool restore, HKEY user) {
    const DWORD held = read(user, kOriginalsKey, kHeldAutoHide, kNotSet);
    if (held == kNotSet) return;
    if (restore) {
        if (!FindWindowW(L"Shell_TrayWnd", nullptr)) return;
        setAutoHide(held != 0);
    }
    check(RegDeleteKeyValueW(user, kOriginalsKey, kHeldAutoHide));
}

bool restoreSettings(HKEY user) {
    bool restored = false;
    if (hasOriginal(user, kAutoHide) && FindWindowW(L"Shell_TrayWnd", nullptr)) {
        setAutoHide(read(user, kOriginalsKey, kAutoHide.name, 0) != 0);
        check(RegDeleteKeyValueW(user, kOriginalsKey, kAutoHide.name));
        releaseAutoHide(false, user);
        restored = true;
    }
    RegDeleteKeyValueW(user, kOriginalsKey, kShownSearchMode);
    for (const auto& setting : {kMainPosition, kMainCombining, kOtherCombining, kWindowsShownOn, kClockSeconds, kAlignment,
                                kSearchBox, kTaskViewButton, kWidgetsButton}) {
        if (!hasOriginal(user, setting)) continue;
        const DWORD original = read(user, kOriginalsKey, setting.name, kNotSet);
        const LSTATUS status = original != kNotSet
            ? RegSetKeyValueW(user, setting.key, setting.name, REG_DWORD, &original, sizeof(original))
            : RegDeleteKeyValueW(user, setting.key, setting.name);
        if (status == ERROR_ACCESS_DENIED) continue;
        if (status != ERROR_FILE_NOT_FOUND) check(status);
        check(RegDeleteKeyValueW(user, kOriginalsKey, setting.name));
        restored = true;
    }
    return restored;
}

void announceSettings() {
    SendNotifyMessageW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, reinterpret_cast<LPARAM>(L"TraySettings"));
}
