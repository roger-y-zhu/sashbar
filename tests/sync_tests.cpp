#include <windows.h>

#include <cstdio>
#include <vector>

#include "core/config.h"
#include "core/monitors.h"
#include "core/shared_state.h"
#include "core/windows_settings.h"

#define CHECK(condition)                                           \
    do {                                                           \
        if (!(condition)) {                                        \
            std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); \
            return 1;                                              \
        }                                                          \
    } while (false)

namespace {

constexpr wchar_t kHive[] = L"Software\\Sashbar.SyncTests";

int run(HKEY user) {
    const WindowsButtons untouched{false, false, false, 2};
    CHECK(readButtons(user) == untouched);

    CHECK(changeButton(kSearchBox, false, user));
    CHECK(changeButton(kTaskViewButton, false, user));
    CHECK(readSetting(kSearchBox, user) == 2);

    CHECK(changeButton(kSearchBox, true, user));
    CHECK(changeButton(kTaskViewButton, true, user));
    CHECK(readButtons(user).searchHidden && readButtons(user).taskViewHidden);
    CHECK(readButtons(user).searchMode == 2);
    CHECK(changeButton(kSearchBox, false, user));
    CHECK(readSetting(kSearchBox, user) == 2);

    CHECK(changeSetting(kSearchBox, 3, user));
    CHECK(changeButton(kSearchBox, true, user));
    CHECK(changeButton(kSearchBox, false, user));
    CHECK(readSetting(kSearchBox, user) == 3);

    rememberSearchMode(user);
    CHECK(changeSetting(kSearchBox, 0, user));
    CHECK(changeButton(kSearchBox, false, user));
    CHECK(readSetting(kSearchBox, user) == 3);

    CHECK(restoreSettings(user));
    CHECK(readButtons(user) == untouched);

    const Config chosen = parseConfig(
        R"({"version":1,"enabled":true,"monitors":[{"id":"A","hideSearch":false,"hideWidgets":true,"hideStart":false},{"id":"B"}]})");
    CHECK(chosen.monitors[0].hideSearch == false);
    CHECK(chosen.monitors[0].hideWidgets == true);
    CHECK(chosen.monitors[0].hideStart == false && !chosen.monitors[1].hideStart);
    CHECK(!chosen.monitors[0].hideTaskView && !chosen.monitors[1].hideSearch);
    CHECK(parseConfig(serialiseConfig(chosen)) == chosen);

    MonitorInfo first;
    first.id = L"A";
    first.device = L"\\\\.\\DISPLAY1";
    first.handle = reinterpret_cast<HMONITOR>(1);
    first.bounds = {0, 0, 1920, 1080};
    first.primary = true;
    const std::vector<MonitorInfo> monitors{first};
    const std::vector<TaskbarInfo> bars{{reinterpret_cast<HWND>(1), first.handle, {0, 1032, 1920, 1080}, Edge::bottom}};
    const auto plan = [&](const WindowsButtons& windows) {
        return planState(chosen, monitors, bars, {}, false, L"dd/MM/yyyy", true, {}, std::nullopt, {}, windows);
    };

    const SharedState matching = plan({});
    CHECK(matching.barCount == 1 && matching.bars[0].hidden == kHideWidgets && matching.bars[0].shown == 0);
    WindowsButtons hidden;
    hidden.searchHidden = true;
    hidden.searchMode = 3;
    const SharedState against = plan(hidden);
    CHECK(against.bars[0].shown == kHideSearch && against.bars[0].searchMode == 3);
    return 0;
}

}

int main() {
    RegDeleteTreeW(HKEY_CURRENT_USER, kHive);
    HKEY user{};
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kHive, 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &user, nullptr) != ERROR_SUCCESS) {
        return 1;
    }
    int result = 1;
    try {
        result = run(user);
    } catch (const std::exception& error) {
        std::printf("%s\n", error.what());
    } catch (...) {
        std::printf("unexpected exception\n");
    }
    RegCloseKey(user);
    RegDeleteTreeW(HKEY_CURRENT_USER, kHive);
    return result;
}
