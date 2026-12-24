#include <windows.h>
#include <winrt/base.h>

#include <cstdio>
#include <set>
#include <stdexcept>
#include <string>

#include "core/config.h"
#include "core/module_identity.h"
#include "core/monitors.h"
#include "core/taskbar_layout.h"
#include "core/taskbar_rules.h"
#include "core/windows_settings.h"

namespace {

int failures = 0;

#define CHECK(condition)                                                \
    do {                                                                \
        if (!(condition)) {                                             \
            ++failures;                                                 \
            std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); \
        }                                                               \
    } while (false)

template <class F>
bool throws(F&& function) {
    try {
        function();
    } catch (const std::runtime_error&) {
        return true;
    }
    return false;
}

std::string monitorJson(const std::string& fields) {
    return R"({"version":1,"enabled":true,"monitors":[{"id":"A")" + fields + "}]}";
}

void testConfig() {
    const Config config{true, {{L"ABC1234#5&1&0&UID1", Edge::left, 96}, {L"D\u00e9#2", Edge::bottom, {}, Combine::never},
                                {L"X", {}, {}}, {L"Y", {}, {}, Combine::always}, {L"Z", {}, {}, Combine::whenFull}}};
    CHECK(parseConfig(serialiseConfig(config)) == config);
    CHECK(config.find(L"X") && !config.find(L"missing"));

    CHECK(!throws([] { parseConfig(monitorJson("")); }));
    CHECK(!throws([] { parseConfig(monitorJson(R"(,"sideBarWidth":48)")); }));
    CHECK(!throws([] { parseConfig(monitorJson(R"(,"sideBarWidth":400)")); }));
    for (const char* bad : {R"(,"sideBarWidth":47)", R"(,"sideBarWidth":401)", R"(,"sideBarWidth":96.5)",
                            R"(,"sideBarWidth":"96")", R"(,"edge":"middle")", R"(,"combine":"sometimes")", R"(,"combine":1)", R"(,"edge":1)", R"(},{"id":"A")"}) {
        CHECK(throws([&] { parseConfig(monitorJson(bad)); }));
    }
    for (const char* bad : {"", "{", "[]", "{}", R"({"version":2,"enabled":true,"monitors":[]})",
                            R"({"version":1,"monitors":[]})", R"({"version":1,"enabled":true,"monitors":[{"id":""}]})"}) {
        CHECK(throws([&] { parseConfig(bad); }));
    }
}

void testConfigFile() {
    const auto folder = std::filesystem::temp_directory_path() / ("core_tests_" + std::to_string(GetCurrentProcessId()));
    std::filesystem::create_directory(folder);
    const auto path = folder / "config.json";
    const Config first{true, {{L"A", Edge::left, 96}}};
    const Config second{false, {}};
    CHECK(throws([&] { loadConfig(path); }));
    saveConfig(path, first);
    CHECK(loadConfig(path) == first);
    saveConfig(path, second);
    CHECK(loadConfig(path) == second);
    CHECK(loadConfig(folder / "config.json.bak") == first);

    CHECK(throws([&] { saveConfig(path, Config{true, {{L"A", {}, 9999}}}); }));
    CHECK(loadConfig(path) == second);
    CHECK(!std::filesystem::exists(folder / "config.json.tmp"));
    std::filesystem::remove_all(folder);
}

void testMonitors() {
    CHECK(monitorIdFromPath(LR"(\\?\DISPLAY#ABC1234#5&1&0&UID1#{e6f07b5f-ee97-4a90-b076-33f57bf4eaa7})") ==
          L"ABC1234#5&1&0&UID1");
    CHECK(monitorIdFromPath(L"unexpected") == L"unexpected");

    const RECT monitor{-1920, 0, 0, 1080};
    CHECK(edgeOf({-1920, 0, -1760, 1080}, monitor) == Edge::left);
    CHECK(edgeOf({-160, 0, 0, 1080}, monitor) == Edge::right);
    CHECK(edgeOf({-1920, 0, 0, 48}, monitor) == Edge::top);
    CHECK(edgeOf({-1920, 1032, 0, 1080}, monitor) == Edge::bottom);
    CHECK(edgeOf({-1920, 1078, 0, 1126}, monitor) == Edge::bottom);

    const RECT main{0, 0, 1920, 1080};
    CHECK(placeBeside({-1080, -400, 0, 1520}, main) == std::wstring_view(L"left of the main display"));
    CHECK(placeBeside({1920, 300, 3840, 1380}, main) == std::wstring_view(L"right of the main display"));
    CHECK(placeBeside({300, -1080, 2220, 0}, main) == std::wstring_view(L"above the main display"));
    CHECK(placeBeside({0, 1080, 1920, 2160}, main) == std::wstring_view(L"below the main display"));

    for (const auto& real : listMonitors()) CHECK(real.bounds.right > real.bounds.left && real.dpi >= 96);
}

void testMouseShortcuts() {
    Config config{true, {}};
    CHECK(!config.mouse.any());
    CHECK(serialiseConfig(config).find("mouse") == std::string::npos);
    config.mouse = {true, false, true, false, DoubleClickAction::taskManager};
    CHECK(parseConfig(serialiseConfig(config)) == config);
    CHECK(throws([] { parseConfig(R"({"version":1,"enabled":true,"monitors":[],"mouse":{"doubleClick":"x"}})"); }));
    CHECK(throws([] { parseConfig(R"({"version":1,"enabled":true,"monitors":[],"mouse":{"scrollVolume":1}})"); }));

    MouseShortcuts both;
    both.scrollVolume = both.scrollSwitch = true;
    CHECK(wheelAction(both, TaskbarTarget::appButton) == WheelAction::switchWindow);
    CHECK(wheelAction(both, TaskbarTarget::empty) == WheelAction::volume);
    CHECK(wheelAction(both, TaskbarTarget::unknown) == WheelAction::volume);
    both.scrollVolume = false;
    CHECK(wheelAction(both, TaskbarTarget::other) == WheelAction::passThrough);
    CHECK(wheelAction({}, TaskbarTarget::appButton) == WheelAction::passThrough);

    CHECK(runningWindows(L"Notepad - 2 running windows") == 2);
    CHECK(runningWindows(L"File Explorer - 1 running window pinned") == 1);
    CHECK(runningWindows(L"Plan - 2027 - Word - 1 running window") == 1);
    CHECK(runningWindows(L"File Explorer pinned") == 0);
    CHECK(runningWindows(L"Sales - final pinned") == 0);
    CHECK(runningWindows(L"Report - 2024 pinned") == 0);
    CHECK(runningWindows(L"Notepad - 12 running windows") == 12);
    CHECK(appNameOf(L"Plan - 2027 - Word - 1 running window pinned") == L"Plan - 2027 - Word");
    CHECK(appNameOf(L"File Explorer pinned").empty());

    WheelSteps wheel;
    CHECK(wheel.add(60) == 0);
    CHECK(wheel.add(60) == 1);
    CHECK(wheel.add(90) == 0);
    CHECK(wheel.add(-120) == -1);
    CHECK(wheel.add(360) == 3);

    DoubleClick clicks;
    CHECK(!clicks.click({10, 10}, 1000, 500, {4, 4}));
    CHECK(clicks.click({11, 10}, 1200, 500, {4, 4}));
    CHECK(!clicks.click({11, 10}, 1300, 500, {4, 4}));
    CHECK(!clicks.click({11, 10}, 2000, 500, {4, 4}));
    CHECK(!clicks.click({40, 10}, 2100, 500, {4, 4}));

    const auto window = [](INT_PTR value) { return reinterpret_cast<HWND>(value); };
    WindowOrder order;
    order.update({{window(1), L"a"}, {window(2), L"b"}});
    const auto& windows = order.update({{window(3), L"a"}, {window(2), L"b"}, {window(1), L"a"}});
    CHECK(windows.size() == 3 && windows[0].window == window(1) && windows[1].window == window(3));
    CHECK(nextWindow(windows, window(2), 1) == window(1));
    CHECK(nextWindow(windows, window(1), -1) == window(2));
    CHECK(nextWindow(windows, window(9), 1) == window(1));
    CHECK(nextWindow({}, window(1), 1) == nullptr);
    CHECK(order.update({{window(2), L"b"}}).size() == 1);
}

void testModuleIdentity() {
    const std::string identity = moduleIdentity(GetModuleHandleW(L"ntdll.dll"));
    CHECK(identity.size() > 32);
    const HMODULE mapped = LoadLibraryExW(L"ntdll.dll", nullptr, LOAD_LIBRARY_AS_IMAGE_RESOURCE | LOAD_LIBRARY_SEARCH_SYSTEM32);
    CHECK(moduleIdentity(mapped) == identity);
    FreeLibrary(mapped);
    CHECK(moduleIdentity(nullptr).empty());
    CHECK(!findLayout(identity));
}

void testTaskbarLayouts() {
    const TaskbarLayout layouts[] = {{.identity = "TESTED", .tested = true}, {.identity = "CANDIDATE", .tested = false}};
    CHECK(findLayout(layouts, "TESTED", false) == &layouts[0]);
    CHECK(!findLayout(layouts, "CANDIDATE", false));
    CHECK(findLayout(layouts, "CANDIDATE", true) == &layouts[1]);
    CHECK(!findLayout(layouts, "TESTE", true));
    CHECK(!findLayout(layouts, "", true));

    std::set<std::string_view> identities;
    for (const auto& layout : knownLayouts()) {
        CHECK(identities.insert(layout.identity).second);
        CHECK(layout.tested == (layout.identity == "786A3A161D8FA48D74B7D7EE48508A9D1"));
#ifndef SASHBAR_CANDIDATE_BUILDS
        CHECK((findLayout(layout.identity) != nullptr) == layout.tested);
#endif
        CHECK(layout.getMinSizeSlot % sizeof(void*) == 0 && layout.updateSecondarySizeSlot % sizeof(void*) == 0);
        CHECK(layout.getTaskbarHostSlot % sizeof(void*) == 0);
        CHECK(layout.trayUiVtable && layout.getMinSize && layout.updateSecondarySize);
        CHECK(layout.siteVtables[0] && layout.siteVtables[1]);
        CHECK(layout.taskBandFlags);
    }
}

void testCrashGuard() {
    CrashGuard guard;
    guard.attached(0);
    CHECK(guard.explorerExited(10'000));
    guard.attached(11'000);
    CHECK(!guard.explorerExited(20'000));

    CrashGuard recovered;
    recovered.attached(0);
    CHECK(recovered.explorerExited(10'000));
    recovered.attached(11'000);
    CHECK(recovered.explorerExited(200'000));
    recovered.attached(201'000);
    CHECK(recovered.explorerExited(202'000));
}

void testExtras() {
    CHECK(!Extras{}.changesExplorer());
    CHECK(clockDateFormat({}, L"d/MM/yyyy").empty());
    CHECK(clockDateFormat({.weekday = true}, L"d/MM/yyyy") == L"ddd d/MM/yyyy");
    CHECK(clockDateFormat({.compactClock = true}, L"d/MM/yyyy") == L"d MMM");
    CHECK(clockDateFormat({.compactClock = true, .weekday = true}, L"d/MM/yyyy") == L"ddd d");
    CHECK(clockDateFormat({.compactClock = true, .dateFormat = L"yyyy-MM-dd"}, L"d/MM/yyyy") == L"yyyy-MM-dd");

    Config config;
    CHECK(serialiseConfig(config).find("extras") == std::string::npos);
    config.extras = {.compactClock = true, .tighterTray = true, .dateFormat = L"ddd d MMM"};
    CHECK(parseConfig(serialiseConfig(config)) == config);
}

void testWindowsSettings() {
    const std::wstring path = L"Software\\SashbarTests" + std::to_wstring(GetCurrentProcessId());
    HKEY user = nullptr;
    CHECK(RegCreateKeyExW(HKEY_CURRENT_USER, path.c_str(), 0, nullptr, REG_OPTION_VOLATILE, KEY_ALL_ACCESS, nullptr, &user,
                          nullptr) == ERROR_SUCCESS);
    if (!user) return;
    HKEY explorer = nullptr;
    RegCreateKeyExW(user, L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced", 0, nullptr,
                    REG_OPTION_VOLATILE, KEY_ALL_ACCESS, nullptr, &explorer, nullptr);
    RegCloseKey(explorer);
    HKEY originals = nullptr;
    RegCreateKeyExW(user, L"Software\\Sashbar\\Original", 0, nullptr, REG_OPTION_VOLATILE, KEY_ALL_ACCESS, nullptr,
                    &originals, nullptr);
    RegCloseKey(originals);

    CHECK(!restoreSettings(user));
    CHECK(readSetting(kMainPosition, user) == kMainPosition.fallback);
    CHECK(!changeSetting(kMainPosition, kMainPosition.fallback, user));
    CHECK(changeSetting(kMainPosition, 0, user));
    CHECK(changeSetting(kMainPosition, 1, user));
    CHECK(readSetting(kMainPosition, user) == 1);
    CHECK(restoreSettings(user));
    CHECK(readSetting(kMainPosition, user) == kMainPosition.fallback);

    CHECK(changeSetting(kMainCombining, 1, user));
    CHECK(restoreSettings(user));
    CHECK(readSetting(kMainCombining, user) == 0);
    CHECK(!restoreSettings(user));

    const DWORD original = 1;
    RegSetKeyValueW(user, L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced", kOtherCombining.name,
                    REG_DWORD, &original, sizeof(original));
    CHECK(changeSetting(kOtherCombining, 2, user));
    CHECK(restoreSettings(user));
    CHECK(readSetting(kOtherCombining, user) == original);

    RegCloseKey(user);
    RegDeleteTreeW(HKEY_CURRENT_USER, path.c_str());
}

}

int main() try {
    winrt::init_apartment();
    testConfig();
    testConfigFile();
    testMonitors();
    testMouseShortcuts();
    testModuleIdentity();
    testTaskbarLayouts();
    testCrashGuard();
    testExtras();
    testWindowsSettings();
    std::printf(failures ? "%d check(s) failed\n" : "All checks passed\n", failures);
    return failures != 0;
} catch (const std::exception& error) {
    std::printf("Unexpected error: %s\n", error.what());
    return 1;
}
