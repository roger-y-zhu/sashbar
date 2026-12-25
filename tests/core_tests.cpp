#include <windows.h>
#include <winrt/base.h>

#include <cstdio>
#include <filesystem>
#include <set>
#include <stdexcept>
#include <string>

#include "core/config.h"
#include "core/layouts.h"
#include "core/loaded_module.h"
#include "core/module_identity.h"
#include "core/monitors.h"
#include "core/scroll_math.h"
#include "core/shared_state.h"
#include "core/startup_task.h"
#include "core/taskbar_layout.h"
#include "core/taskbar_rules.h"
#include "core/windows_settings.h"
#include "hook/visible_part.h"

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
    Config hiding;
    hiding.autoHide = true;
    CHECK(parseConfig(serialiseConfig(hiding)) == hiding);
    CHECK(throws([] { parseConfig(R"({"version":1,"enabled":true,"monitors":[],"autoHide":1})"); }));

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

void testSeeThrough() {
    const Config config{true, {{L"A", {}, {}, {}, 1}, {L"B", {}, {}, {}, 100, true}}};
    CHECK(parseConfig(serialiseConfig(config)) == config);
    CHECK(serialiseConfig(Config{true, {{L"A"}}}).find("seeThrough") == std::string::npos);
    for (const char* bad : {R"(,"seeThrough":0)", R"(,"seeThrough":101)", R"(,"seeThrough":50.5)", R"(,"seeThrough":"50")",
                            R"(,"solidWhenMaximised":1)"}) {
        CHECK(throws([&] { parseConfig(monitorJson(bad)); }));
    }

    const MonitorConfig always{L"A", {}, {}, {}, 60};
    const MonitorConfig solid{L"B", {}, {}, {}, 60, true};
    CHECK(seeThroughFor(nullptr, false, false) == 0);
    CHECK(seeThroughFor(&always, true, false) == 60);
    CHECK(seeThroughFor(&solid, false, false) == 60);
    CHECK(seeThroughFor(&solid, true, false) == 0);
    CHECK(seeThroughFor(&always, false, true) == 0);
}

void testSetups() {
    const std::vector<std::wstring> docked{L"LAPTOP", L"SCREEN"};
    const std::vector<std::wstring> undocked{L"LAPTOP"};
    const std::vector<std::wstring> unseen{L"LAPTOP", L"PROJECTOR"};

    Config config{true, {{L"LAPTOP", Edge::top, 96}}};
    const std::string before = serialiseConfig(config);
    config.remember(docked, Edge::left, config.monitors);
    CHECK(config.setups.empty());
    CHECK(serialiseConfig(config) == before);

    config.layoutPerSetup = true;
    config.remember(docked, Edge::left, config.monitors);
    config.monitors = {{L"LAPTOP", {}, 200}};
    config.remember(undocked, Edge::bottom, config.monitors);

    CHECK(config.setupFor(docked) && config.setupFor(docked)->mainEdge == Edge::left);
    CHECK(config.setupFor(undocked) && config.setupFor(undocked)->mainEdge == Edge::bottom);
    CHECK(!config.setupFor(unseen) && !config.setupFor({}));
    CHECK(config.find(L"LAPTOP", docked)->sideBarWidth == 96);
    CHECK(config.find(L"LAPTOP", undocked)->sideBarWidth == 200);
    CHECK(config.find(L"LAPTOP", unseen)->sideBarWidth == 200);
    CHECK(parseConfig(serialiseConfig(config)) == config);

    config.remember(docked, Edge::right, {{L"LAPTOP", Edge::top, 96}});
    CHECK(config.setups.size() == 2 && config.setupFor(docked)->mainEdge == Edge::right);

    config.layoutPerSetup = false;
    CHECK(!config.setupFor(docked));
    CHECK(config.find(L"LAPTOP", docked)->sideBarWidth == 200);
    CHECK(parseConfig(serialiseConfig(config)) == config);

    const auto withSetups = [](const std::string& setups) {
        return R"({"version":1,"enabled":true,"monitors":[],"layoutPerSetup":true,"setups":[)" + setups + "]}";
    };
    CHECK(parseConfig(withSetups(R"({"displays":["B","A"],"monitors":[]})")).setupFor({L"A", L"B"}));
    for (const char* bad : {R"({"displays":[],"monitors":[]})", R"({"displays":[""],"monitors":[]})",
                            R"({"displays":["A","A"],"monitors":[]})", R"({"displays":["A"]})",
                            R"({"displays":["A"],"mainEdge":"middle","monitors":[]})",
                            R"({"displays":["A","B"],"monitors":[]},{"displays":["B","A"],"monitors":[]})"}) {
        CHECK(throws([&] { parseConfig(withSetups(bad)); }));
    }

    Config desk{true, {{L"LAPTOP", {}, 200}}, true, {{docked, Edge::left, {{L"LAPTOP", {}, 96}}}}};
    const Config shown = desk.effective(docked);
    CHECK(shown.find(L"LAPTOP")->sideBarWidth == 96);
    CHECK(desk.effective(unseen) == desk);
    Config untouched = desk;
    untouched.adopt(shown, docked, Edge::left);
    CHECK(untouched == desk);
    Config picked = shown;
    picked.monitors = {{L"SCREEN", Edge::bottom, {}, Combine::never}};
    desk.adopt(picked, docked, Edge::right);
    CHECK(desk.find(L"SCREEN", docked)->combine == Combine::never);
    CHECK(!desk.find(L"LAPTOP", docked) && !desk.find(L"LAPTOP"));
    CHECK(desk.setups.size() == 1 && desk.setupFor(docked)->mainEdge == Edge::right);
    CHECK(parseConfig(serialiseConfig(desk)) == desk);

    std::vector<MonitorInfo> monitors(2);
    monitors[0].id = L"B";
    monitors[1].id = L"A";
    CHECK((displayIds(monitors) == std::vector<std::wstring>{L"A", L"B"}));
    monitors[1].id.clear();
    CHECK(displayIds(monitors).empty());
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
    const Config following{true, {{L"A", {}, 96}}, true, {{{L"A"}, Edge::left, {{L"A", {}, 96}}}}};
    saveConfig(path, following);
    holdRestore(path);
    const Config held = loadConfig(path);
    CHECK(!held.enabled && held.setups == following.setups && held.monitors == following.monitors);

    saveConfig(path, first);
    holdRestore(path);
    CHECK(loadConfig(path) == first);
    CHECK(!throws([&] { holdRestore(folder / "missing.json"); }));
    CHECK(!std::filesystem::exists(folder / "missing.json"));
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

    const std::vector<TaskbarInfo> atBottom{{nullptr, nullptr, {}, Edge::bottom}};
    const std::vector<TaskbarInfo> oneAside{{nullptr, nullptr, {}, Edge::bottom}, {nullptr, nullptr, {}, Edge::left}};
    CHECK(showsHiding(true, false, oneAside));
    CHECK(showsHiding(false, true, atBottom));
    CHECK(!showsHiding(false, true, oneAside));
    CHECK(!showsHiding(false, false, atBottom));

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
    CHECK(windowOfButtonId(L"Window: 0x10300") == reinterpret_cast<HWND>(0x10300));
    CHECK(!windowOfButtonId(L"Appid: MSEdge"));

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
        CHECK(layout.bottomOnlyFeatureStates[0] && layout.bottomOnlyFeatureStates[1]);
    }
}

void testNarrowTray() {
    CHECK(trayColumns(48, 3) == 1);
    CHECK(trayColumns(63, 3) == 1);
    CHECK(trayColumns(64, 3) == 2);
    CHECK(trayColumns(100, 2) == 2);
    CHECK(trayColumns(100, 5) == 3);
    CHECK(trayColumns(159, 9) == 3);
    CHECK(trayColumns(100, 0) == 1);
    CHECK(networkColumns(48, 2) == 2);
    CHECK(networkColumns(48, 3) == 2);
    CHECK(networkColumns(72, 3) == 3);
    CHECK(networkColumns(130, 2) == 2);
    CHECK(networkColumns(48, 0) == 1);
    CHECK(stackedButtonHeight(36, 1) == 44);
    CHECK(stackedButtonHeight(32, 1) == 44);
    CHECK(stackedButtonHeight(52 + 24, 2) == 88);
    CHECK(stackedButtonHeight(49.6 + 24, 2) == 86);
    CHECK(clockFontSize(100, 12, L"12/24/2026") == 12);
    CHECK(clockFontSize(100, 10.5, L"12/24/2026") == 10.5);
    CHECK(clockFontSize(48, 12, L"12/24/2026") == 7.5);
    CHECK(clockFontSize(48, 12, L"Thu 12/24/2026") == 7.5);
    CHECK(clockFontSize(48, 12, L"11:05 AM") == 12);
    CHECK(clockFontSize(48, 12, L"Thursday-24-December") == 7);
    CHECK(clockFontSize(69, 12, L"12/24/2026") == 11.5);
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

    CrashGuard repeated;
    repeated.attached(0);
    CHECK(repeated.explorerExited(10'000));
    CHECK(repeated.explorerExited(10'250));
    repeated.attached(11'000);
    CHECK(!repeated.explorerExited(20'000));
    CHECK(!repeated.explorerExited(20'250));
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

HKEY createSandbox(const std::wstring& path) {
    HKEY user = nullptr;
    CHECK(RegCreateKeyExW(HKEY_CURRENT_USER, path.c_str(), 0, nullptr, REG_OPTION_VOLATILE, KEY_ALL_ACCESS, nullptr, &user,
                          nullptr) == ERROR_SUCCESS);
    if (!user) return nullptr;
    for (const wchar_t* key : {L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced", L"Software\\Sashbar\\Original"}) {
        HKEY created = nullptr;
        RegCreateKeyExW(user, key, 0, nullptr, REG_OPTION_VOLATILE, KEY_ALL_ACCESS, nullptr, &created, nullptr);
        RegCloseKey(created);
    }
    return user;
}

void testTurnOff() {
    Config config;
    CHECK(turnOff(config) && !config.enabled);
    CHECK(!turnOff(config));
    config.autoHide = true;
    CHECK(turnOff(config) && !config.autoHide);
}

void testMoveCheck() {
    const DWORD left = static_cast<DWORD>(Edge::left);
    const DWORD bottom = static_cast<DWORD>(Edge::bottom);

    MoveCheck stuck;
    CHECK(!stuck.observe(bottom, Edge::bottom));
    CHECK(!stuck.observe(left, std::nullopt));
    CHECK(stuck.observe(left, Edge::bottom));
    CHECK(!stuck.ignored());
    CHECK(!stuck.observe(left, Edge::bottom));
    CHECK(stuck.ignored());
    CHECK(!stuck.observe(bottom, Edge::bottom));
    CHECK(stuck.ignored());
    CHECK(!stuck.observe(left, Edge::left));
    CHECK(!stuck.ignored());

    MoveCheck slow;
    CHECK(slow.observe(left, Edge::bottom));
    CHECK(!slow.observe(left, Edge::left));
    CHECK(slow.observe(left, Edge::bottom));
    slow.restart();
    CHECK(slow.observe(left, Edge::bottom));
    CHECK(!slow.ignored());
}

void testPlannedState() {
    const HMONITOR primary = reinterpret_cast<HMONITOR>(1);
    const HMONITOR other = reinterpret_cast<HMONITOR>(2);
    const std::vector<MonitorInfo> monitors{{L"A", L"", L"\\\\.\\DISPLAY1", primary, {0, 0, 1920, 1080}, 96, true},
                                            {L"B", L"", L"\\\\.\\DISPLAY2", other, {1920, 0, 3840, 1080}, 96, false}};
    const std::vector<TaskbarInfo> bars{{nullptr, primary}, {nullptr, other}};
    Config config{true, {{L"A", Edge::left, 96}, {L"B", Edge::top, {}}}};

    const SharedState both = planState(config, monitors, bars, {}, false, L"dd/MM/yyyy");
    CHECK(both.size == sizeof(SharedState) && both.barCount == 2 && !both.autoHide);
    CHECK(both.bars[0].edge == kKeepEdge && both.bars[0].width == 96);
    CHECK(both.bars[1].edge == static_cast<int>(Edge::top) && both.bars[1].width == kKeepWidth);
    CHECK(std::wstring_view(both.bars[1].device) == L"\\\\.\\DISPLAY2");

    Config combining{true, {{L"A"}, {L"B"}}};
    combining.monitors[0].combine = Combine::never;
    combining.monitors[1].combine = Combine::never;
    const SharedState combined = planState(combining, monitors, bars, {}, false, L"dd/MM/yyyy");
    CHECK(combined.barCount == 1 && combined.bars[0].combine == static_cast<int>(Combine::never));

    CHECK(planState(config, monitors, {{nullptr, primary}}, {}, false, L"dd/MM/yyyy").barCount == 2);
    CHECK(planState(config, monitors, {{nullptr, primary}}, {}, false, L"dd/MM/yyyy", false).barCount == 1);
    CHECK(planState(config, monitors, bars, {}, false, L"dd/MM/yyyy", false).barCount == 2);
    CHECK(planState(combining, monitors, {{nullptr, primary}}, {}, false, L"dd/MM/yyyy", false).barCount == 0);

    Config tidy;
    tidy.extras.hideStart = true;
    CHECK(planState(tidy, monitors, bars, {}, false, L"dd/MM/yyyy").barCount == 2);
    CHECK(planState(tidy, monitors, {}, {}, false, L"dd/MM/yyyy").barCount == 0);

    config.enabled = false;
    CHECK(planState(config, monitors, bars, {}, false, L"dd/MM/yyyy").barCount == 0);
    CHECK(planState(Config{}, monitors, bars, {}, false, L"dd/MM/yyyy").barCount == 0);
}

void testStartupTask() {
    const std::wstring xml = startupTaskXml(L"PC\\R&D", L"C:\\a<b>\\sashbar.exe", L"C:\\c&d\\config.json");
    CHECK(xml.find(L"<UserId>PC\\R&amp;D</UserId>") != std::wstring::npos);
    CHECK(xml.find(L"<Command>C:\\a&lt;b&gt;\\sashbar.exe</Command>") != std::wstring::npos);
    CHECK(xml.find(L"<Arguments>attach \"C:\\c&amp;d\\config.json\"</Arguments>") != std::wstring::npos);
}

void testWindowsSettings() {
    const std::wstring path = L"Software\\SashbarTests" + std::to_wstring(GetCurrentProcessId());
    const HKEY user = createSandbox(path);
    if (!user) return;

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

void testLayouts() {
    const Config empty{false, {}};
    const LayoutChange main = planLayout(kLayouts[0], empty, {L"A", true, false});
    CHECK(main.config == (Config{false, {}}));
    CHECK(main.settings.size() == 2);
    CHECK(planLayout(kLayouts[2], empty, {L"A", true, false}).config.monitors.empty());
    CHECK(planLayout(kLayouts[2], empty, {L"A", true, false}).settings.size() == 3);

    CHECK(planLayout(kLayouts[1], empty, {L"A", true, false}).config == (Config{true, {{L"A", {}, 170}}}));
    CHECK(planLayout(kLayouts[0], empty, {L"A", true, false, Edge::bottom, {L"B"}}).config == empty);
    const Config following{true, {{L"B", {}, 120}, {L"C", Edge::top, {}}}};
    CHECK(planLayout(kLayouts[0], following, {L"A", true, false, Edge::bottom, {L"B", L"C", L"D"}}).config ==
          (Config{true, {{L"B", Edge::bottom, 120}, {L"C", Edge::top, {}}, {L"D", Edge::bottom, {}}}}));
    CHECK(planLayout(kLayouts[2], following, {L"A", true, false, Edge::bottom, {L"B"}}).config == following);
    const Config blank{true, {{L"A", {}, {}}}};
    CHECK(planLayout(kLayouts[3], blank, {L"A", true, false}).config == blank);

    const Config before{true, {{L"B", Edge::right, 120, Combine::never}, {L"C", Edge::top, {}}}};
    const LayoutChange only = planLayout(kLayouts[0], before, {L"B", false, true});
    CHECK(only.config == (Config{true, {{L"B", Edge::left, {}}, {L"C", Edge::top, {}}}}));
    CHECK(only.settings.size() == 1 && only.settings[0].value == 0);
    const LayoutChange several = planLayout(kLayouts[3], before, {L"B", false, false});
    CHECK(several.config == (Config{true, {{L"B", Edge::bottom, {}, Combine::always}, {L"C", Edge::top, {}}}}));
    CHECK(several.settings.empty());
    CHECK(planLayout(kLayouts[2], before, {L"B", false, false}).config.monitors[0].sideBarWidth == 120);

    const std::wstring path = L"Software\\SashbarLayoutTests" + std::to_wstring(GetCurrentProcessId());
    const HKEY user = createSandbox(path);
    if (!user) return;
    const LayoutChange standard = planLayout(kLayouts[3], empty, {L"A", true, false});
    const LayoutChange titles = planLayout(kLayouts[1], empty, {L"A", true, false});
    CHECK(!isInEffect(titles, empty, user));
    const LayoutChange reverse = reverseOf(titles, empty, user);
    CHECK(reverse.config == empty);
    for (const auto& [setting, value] : titles.settings) changeSetting(setting, value, user);
    CHECK(isInEffect(titles, titles.config, user));
    CHECK(!isInEffect(standard, titles.config, user));
    for (const auto& [setting, value] : reverse.settings) changeSetting(setting, value, user);
    CHECK(isInEffect(reverse, empty, user));
    CHECK(changeSetting(kAlignment, 0, user));
    CHECK(restoreSettings(user));
    CHECK(readSetting(kAlignment, user) == 1);
    RegCloseKey(user);
    RegDeleteTreeW(HKEY_CURRENT_USER, path.c_str());
}

}

void testLoadedModule() {
    wchar_t path[MAX_PATH]{};
    GetModuleFileNameW(nullptr, path, ARRAYSIZE(path));
    const std::filesystem::path self = path;
    const auto stamp = fileStamp(self);
    CHECK(stamp.has_value());
    if (!stamp) return;
    CHECK(!hasOtherCopy(GetCurrentProcessId(), self, *stamp));
    CHECK(hasOtherCopy(GetCurrentProcessId(), self, {stamp->time + 1, stamp->size}));
    CHECK(hasOtherCopy(GetCurrentProcessId(), self, {stamp->time, stamp->size + 0x1000}));
    CHECK(hasOtherCopy(GetCurrentProcessId(), self.parent_path() / L"elsewhere" / self.filename(), *stamp));
    CHECK(!hasOtherCopy(GetCurrentProcessId(), L"not-loaded.dll", {}));
    CHECK(!fileStamp(self.parent_path() / L"not-there.dll"));
}

void testScrollMath() {
    const SIZE frame{16, 39};
    const SIZE bars{17, 17};
    const Fit roomy = fitWindow({400, 300}, frame, {1280, 752}, bars);
    CHECK(!roomy.horizontal && !roomy.vertical && roomy.window.cx == 416 && roomy.window.cy == 339);
    const Fit tall = fitWindow({400, 900}, frame, {1280, 752}, bars);
    CHECK(!tall.horizontal && tall.vertical && tall.window.cx == 433 && tall.window.cy == 752);
    const Fit wide = fitWindow({1300, 300}, frame, {1280, 752}, bars);
    CHECK(wide.horizontal && !wide.vertical && wide.window.cx == 1280 && wide.window.cy == 356);
    const Fit both = fitWindow({1300, 700}, frame, {1280, 752}, bars);
    CHECK(both.horizontal && both.vertical && both.window.cx == 1280 && both.window.cy == 752);
    CHECK(clampScroll(-5, 100, 300) == 0);
    CHECK(clampScroll(500, 100, 300) == 200);
    CHECK(clampScroll(50, 400, 300) == 0);
    CHECK(revealScroll(0, 100, 150, 170, 300) == 70);
    CHECK(revealScroll(150, 100, 20, 40, 300) == 20);
    CHECK(revealScroll(10, 100, 20, 40, 300) == 10);
    CHECK(revealScroll(0, 100, 150, 300, 300) == 150);
}

bool isRect(const RECT& actual, const RECT& expected) {
    return EqualRect(&actual, &expected) != 0;
}

void testHiddenTaskbarClip() {
    const RECT monitor{1920, 0, 3840, 1080};
    const RECT shown{1920, 0, 2040, 1080};
    const RECT hidden{1802, 0, 1922, 1080};
    CHECK(isRect(partOnMonitor(shown, monitor), {0, 0, 120, 1080}));
    CHECK(isRect(partOnMonitor(hidden, monitor), {118, 0, 120, 1080}));
    CHECK(isRect(partOnMonitor({3838, 0, 3958, 1080}, monitor), {0, 0, 2, 1080}));
    CHECK(isRect(partOnMonitor({1920, -46, 3840, 2}, monitor), {0, 46, 1920, 48}));
    CHECK(isRect(partOnMonitor({1920, 1078, 3840, 1126}, monitor), {0, 0, 1920, 2}));
    CHECK(isRect(partOnMonitor({-1922, 300, -1802, 1380}, {-1920, 300, 0, 1380}), {2, 0, 120, 1080}));
    CHECK(isRect(partOnMonitor({0, 0, 120, 1080}, monitor), {0, 0, 120, 1080}));
    CHECK(isRect(partOnMonitorThroughMove(hidden, shown, monitor), {118, 0, 120, 1080}));
    CHECK(isRect(partOnMonitorThroughMove(shown, hidden, monitor), {118, 0, 120, 1080}));
    CHECK(isRect(partOnMonitorThroughMove(shown, shown, monitor), {0, 0, 120, 1080}));
    WINDOWPOS change{};
    change.x = 1802;
    change.cx = 120;
    change.cy = 1080;
    CHECK(isRect(rectAfter(shown, change), hidden));
    change.flags = SWP_NOMOVE | SWP_NOSIZE;
    CHECK(isRect(rectAfter(shown, change), shown));
}

int main() try {
    winrt::init_apartment();
    testConfig();
    testSeeThrough();
    testSetups();
    testConfigFile();
    testMonitors();
    testMouseShortcuts();
    testModuleIdentity();
    testLoadedModule();
    testScrollMath();
    testTaskbarLayouts();
    testNarrowTray();
    testCrashGuard();
    testExtras();
    testMoveCheck();
    testTurnOff();
    testPlannedState();
    testStartupTask();
    testWindowsSettings();
    testLayouts();
    testHiddenTaskbarClip();
    std::printf(failures ? "%d check(s) failed\n" : "All checks passed\n", failures);
    return failures != 0;
} catch (const std::exception& error) {
    std::printf("Unexpected error: %s\n", error.what());
    return 1;
}
