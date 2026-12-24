#include "core/windows_settings.h"

#include <stdexcept>
#include <string>

namespace {

constexpr wchar_t kExplorerKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced";
constexpr wchar_t kOriginalsKey[] = L"Software\\Sashbar\\Original";
constexpr DWORD kNotSet = MAXDWORD;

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

}

DWORD readSetting(const WindowsSetting& setting, HKEY user) {
    return read(user, kExplorerKey, setting.name, setting.fallback);
}

bool changeSetting(const WindowsSetting& setting, DWORD value, HKEY user) {
    if (readSetting(setting, user) == value) return false;
    if (!hasOriginal(user, setting)) {
        write(user, kOriginalsKey, setting.name, read(user, kExplorerKey, setting.name, kNotSet));
    }
    write(user, kExplorerKey, setting.name, value);
    return true;
}

bool restoreSettings(HKEY user) {
    bool restored = false;
    for (const auto& setting : {kMainPosition, kMainCombining, kOtherCombining, kWindowsShownOn, kClockSeconds, kAlignment}) {
        if (!hasOriginal(user, setting)) continue;
        const DWORD original = read(user, kOriginalsKey, setting.name, kNotSet);
        if (original != kNotSet) {
            write(user, kExplorerKey, setting.name, original);
        } else if (const LSTATUS status = RegDeleteKeyValueW(user, kExplorerKey, setting.name); status != ERROR_FILE_NOT_FOUND) {
            check(status);
        }
        check(RegDeleteKeyValueW(user, kOriginalsKey, setting.name));
        restored = true;
    }
    return restored;
}

void announceSettings() {
    SendNotifyMessageW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, reinterpret_cast<LPARAM>(L"TraySettings"));
}
