#pragma once
#include <windows.h>

inline constexpr wchar_t kExplorerKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced";
inline constexpr wchar_t kSearchKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Search";

struct WindowsSetting {
    const wchar_t* name;
    DWORD fallback;
    const wchar_t* key = kExplorerKey;
};

inline constexpr WindowsSetting kMainPosition{L"TaskbarLocation", 3};
inline constexpr WindowsSetting kMainCombining{L"TaskbarGlomLevel", 0};
inline constexpr WindowsSetting kOtherCombining{L"MMTaskbarGlomLevel", 0};
inline constexpr WindowsSetting kWindowsShownOn{L"MMTaskbarMode", 0};
inline constexpr WindowsSetting kAutoHide{L"AutoHide", 0};
inline constexpr WindowsSetting kAlignment{L"TaskbarAl", 1};
inline constexpr WindowsSetting kTaskbarOnAllDisplays{L"MMTaskbarEnabled", 1};

inline constexpr WindowsSetting kClockSeconds{L"ShowSecondsInSystemClock", 0};
inline constexpr WindowsSetting kSearchBox{L"SearchboxTaskbarMode", 2, kSearchKey};
inline constexpr WindowsSetting kTaskViewButton{L"ShowTaskViewButton", 1};
inline constexpr WindowsSetting kWidgetsButton{L"TaskbarDa", 1};
inline constexpr DWORD kSearchIconMode = 1;
inline constexpr DWORD kMaxSearchMode = 3;

struct WindowsButtons {
    bool searchHidden = false;
    bool taskViewHidden = false;
    bool widgetsHidden = false;
    int searchMode = kSearchIconMode;
    bool operator==(const WindowsButtons&) const = default;
};

DWORD readSetting(const WindowsSetting& setting, HKEY user = HKEY_CURRENT_USER);
bool changeSetting(const WindowsSetting& setting, DWORD value, HKEY user = HKEY_CURRENT_USER);
WindowsButtons readButtons(HKEY user = HKEY_CURRENT_USER);
void rememberSearchMode(HKEY user = HKEY_CURRENT_USER);
bool changeButton(const WindowsSetting& setting, bool hide, HKEY user = HKEY_CURRENT_USER);
bool isAutoHideOn();
void setAutoHide(bool on);
bool changeAutoHide(bool on, HKEY user = HKEY_CURRENT_USER);
bool autoHideBefore(HKEY user = HKEY_CURRENT_USER);
void holdAutoHide(HKEY user = HKEY_CURRENT_USER);
void releaseAutoHide(bool restore, HKEY user = HKEY_CURRENT_USER);
bool restoreSettings(HKEY user = HKEY_CURRENT_USER);
void announceSettings();
