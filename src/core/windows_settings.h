#pragma once
#include <windows.h>

struct WindowsSetting {
    const wchar_t* name;
    DWORD fallback;
};

inline constexpr WindowsSetting kMainPosition{L"TaskbarLocation", 3};
inline constexpr WindowsSetting kMainCombining{L"TaskbarGlomLevel", 0};
inline constexpr WindowsSetting kOtherCombining{L"MMTaskbarGlomLevel", 0};
inline constexpr WindowsSetting kWindowsShownOn{L"MMTaskbarMode", 0};
inline constexpr WindowsSetting kAutoHide{L"AutoHide", 0};
inline constexpr WindowsSetting kAlignment{L"TaskbarAl", 1};
inline constexpr WindowsSetting kTaskbarOnAllDisplays{L"MMTaskbarEnabled", 1};

inline constexpr WindowsSetting kClockSeconds{L"ShowSecondsInSystemClock", 0};

DWORD readSetting(const WindowsSetting& setting, HKEY user = HKEY_CURRENT_USER);
bool changeSetting(const WindowsSetting& setting, DWORD value, HKEY user = HKEY_CURRENT_USER);
bool isAutoHideOn();
void setAutoHide(bool on);
bool changeAutoHide(bool on, HKEY user = HKEY_CURRENT_USER);
bool autoHideBefore(HKEY user = HKEY_CURRENT_USER);
void holdAutoHide(HKEY user = HKEY_CURRENT_USER);
void releaseAutoHide(bool restore, HKEY user = HKEY_CURRENT_USER);
bool restoreSettings(HKEY user = HKEY_CURRENT_USER);
void announceSettings();
