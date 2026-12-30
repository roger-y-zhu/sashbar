#include <windows.h>
#include <winrt/base.h>

#include <cstdio>
#include <filesystem>
#include <set>
#include <stdexcept>
#include <string>

#include "core/config.h"
#include "core/loaded_module.h"
#include "core/module_identity.h"
#include "core/monitors.h"
#include "core/scroll_math.h"
#include "core/shared_state.h"
#include "core/startup_task.h"
#include "core/taskbar_layout.h"
#include "core/taskbar_rules.h"
#include "core/window_colour.h"
#include "core/windows_settings.h"
#include "hook/fit_layout.h"
#include "hook/tween.h"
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
    hiding.monitors = {{L"A"}, {L"B"}, {L"C"}};
    hiding.monitors[0].autoHide = AutoHide::always;
    hiding.monitors[1].autoHide = AutoHide::never;
    CHECK(parseConfig(serialiseConfig(hiding)) == hiding);
    CHECK(&entryFor(hiding, L"B") == &hiding.monitors[1]);
    CHECK(entryFor(hiding, L"D").id == L"D" && hiding.monitors.size() == 4);
    CHECK(throws([] { parseConfig(R"({"version":1,"enabled":true,"monitors":[],"autoHide":1})"); }));

    CHECK(!throws([] { parseConfig(monitorJson("")); }));
    CHECK(!throws([] { parseConfig(monitorJson(R"(,"sideBarWidth":48)")); }));
    CHECK(!throws([] { parseConfig(monitorJson(R"(,"sideBarWidth":400)")); }));
    for (const char* bad : {R"(,"sideBarWidth":47)", R"(,"sideBarWidth":401)", R"(,"sideBarWidth":96.5)",
                            R"(,"sideBarWidth":"96")", R"(,"edge":"middle")", R"(,"autoHide":1)", R"(,"autoHide":true)", R"(,"autoHide":"sometimes")", R"(,"combine":"sometimes")", R"(,"combine":1)", R"(,"edge":1)", R"(},{"id":"A")"}) {
        CHECK(throws([&] { parseConfig(monitorJson(bad)); }));
    }
    for (const char* bad : {"", "{", "[]", "{}", R"({"version":2,"enabled":true,"monitors":[]})",
                            R"({"version":1,"monitors":[]})", R"({"version":1,"enabled":true,"monitors":[{"id":""}]})"}) {
        CHECK(throws([&] { parseConfig(bad); }));
    }
}

void testBarHeight() {
    CHECK(parseConfig(monitorJson(R"(,"barHeight":40)")).monitors[0].barHeight == 40);
    CHECK(parseConfig(monitorJson(R"(,"barHeight":96)")).monitors[0].barHeight == 96);
    CHECK(!parseConfig(monitorJson("")).monitors[0].barHeight);
    for (const char* bad : {R"(,"barHeight":39)", R"(,"barHeight":97)", R"(,"barHeight":48.5)", R"(,"barHeight":"60")"}) {
        CHECK(throws([&] { parseConfig(monitorJson(bad)); }));
    }
    Config saved{true, {{L"A"}}};
    saved.monitors[0].barHeight = 60;
    CHECK(parseConfig(serialiseConfig(saved)) == saved);

    CHECK(iconSizeFor(0) == 0 && iconSizeFor(40) == 0 && iconSizeFor(48) == 0);
    CHECK(iconSizeFor(56) == 28 && iconSizeFor(64) == 32 && iconSizeFor(96) == 32);

    const HMONITOR primary = reinterpret_cast<HMONITOR>(1);
    const HMONITOR other = reinterpret_cast<HMONITOR>(2);
    const std::vector<MonitorInfo> monitors{{L"A", L"", L"\\\\.\\DISPLAY1", primary, {0, 0, 1920, 1080}, 96, true},
                                            {L"B", L"", L"\\\\.\\DISPLAY2", other, {1920, 0, 3840, 1080}, 96, false}};
    std::vector<TaskbarInfo> bars{{nullptr, primary}, {nullptr, other}};
    const auto plan = [&](const Config& config) { return planState(config, monitors, bars, {}, false, L"dd/MM/yyyy"); };

    Config tall{true, {{L"A"}, {L"B"}}};
    tall.monitors[1].barHeight = 72;
    const SharedState second = plan(tall);
    CHECK(second.barCount == 1 && second.bars[0].height == 72);
    tall.monitors[1].edge = Edge::left;
    CHECK(plan(tall).bars[0].height == kKeepHeight);

    tall.monitors[1].edge = {};
    bars[0].edge = Edge::right;
    CHECK(plan(tall).barCount == 0);
    tall.monitors[1].edge = Edge::top;
    CHECK(plan(tall).bars[0].height == 72);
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

void testBlurAndColour() {
    Config config{true, {{L"A"}, {L"B"}}};
    config.monitors[1].blur = 30;
    config.monitors[1].colour = 0x0A3CFF;
    CHECK(parseConfig(serialiseConfig(config)) == config);
    CHECK(serialiseConfig(config).find("#0A3CFF") != std::string::npos);
    const std::string plain = serialiseConfig(Config{true, {{L"A"}}});
    CHECK(plain.find("blur") == std::string::npos && plain.find("colour") == std::string::npos);
    CHECK(!parseConfig(monitorJson("")).monitors[0].blur && !parseConfig(monitorJson("")).monitors[0].colour);
    CHECK(parseConfig(monitorJson(R"(,"blur":60,"colour":"#000000")")).monitors[0].colour == 0u);
    CHECK(colourText(0xFF0000) == L"#FF0000");
    for (const char* bad : {R"(,"blur":0)", R"(,"blur":61)", R"(,"blur":1.5)", R"(,"blur":"30")", R"(,"colour":1)",
                            R"(,"colour":"FF0000")", R"(,"colour":"#FF00")", R"(,"colour":"#GG0000")",
                            R"(,"colour":"#+1FFFF")", R"(,"colour":"#FF000000")"}) {
        CHECK(throws([&] { parseConfig(monitorJson(bad)); }));
    }

    const HMONITOR primary = reinterpret_cast<HMONITOR>(1);
    const std::vector<MonitorInfo> monitors{{L"A", L"", L"\\\\.\\DISPLAY1", primary, {0, 0, 1920, 1080}, 96, true}};
    const std::vector<TaskbarInfo> bars{{nullptr, primary}};
    const auto plan = [&](const Config& chosen, const std::vector<HMONITOR>& maximised) {
        return planState(chosen, monitors, bars, maximised, false, L"dd/MM/yyyy");
    };

    Config tinted{true, {{L"A"}}};
    tinted.monitors[0].colour = 0x102030;
    const SharedState solid = plan(tinted, {});
    CHECK(solid.barCount == 1 && solid.bars[0].colour == 0x102030 && solid.bars[0].blur == 0);

    Config accented{true, {{L"A"}}};
    accented.monitors[0].colour = kAccentColour;
    CHECK(serialiseConfig(accented).find("\"accent\"") != std::string::npos);
    CHECK(parseConfig(serialiseConfig(accented)) == accented);
    const auto resolved = [&](std::optional<unsigned> accent) {
        return planState(accented, monitors, bars, {}, false, L"dd/MM/yyyy", true, {}, accent);
    };
    CHECK(resolved(0x0078D4).barCount == 1 && resolved(0x0078D4).bars[0].colour == 0x0078D4);
    CHECK(resolved(std::nullopt).bars[0].colour == kKeepColour);

    Config blurred{true, {{L"A"}}};
    blurred.monitors[0].blur = 20;
    CHECK(plan(blurred, {}).barCount == 0);
    blurred.monitors[0].seeThrough = 50;
    const SharedState frosted = plan(blurred, {});
    CHECK(frosted.barCount == 1 && frosted.bars[0].blur == 20 && frosted.bars[0].colour == kKeepColour);
    blurred.monitors[0].solidWhenMaximised = true;
    const SharedState covered = plan(blurred, {primary});
    CHECK(covered.barCount == 1 && covered.bars[0].seeThrough == 0 && covered.bars[0].blur == 0);
    blurred.enabled = false;
    CHECK(plan(blurred, {}).barCount == 0);
}

void testWindowColour() {
    CHECK(!dominantColour({}));
    CHECK(dominantColour({0x313338, 0x313338, 0x333539, 0xFFFFFF}) == 0x313338u);
    CHECK(similarColours(0x313338, 0x35373C) && !similarColours(0x313338, 0x505050));
    CHECK(readableColour(0x313338, false) == 0x313338u);
    CHECK(readableColour(0xF0F0F0, true) == 0xF0F0F0u);
    CHECK(readableColour(0xFFFFFF, false) < 0x808080u);
    CHECK(readableColour(0x000000, true) > 0x707070u);

    SettledColour colour;
    colour.offer(0x313338);
    CHECK(!colour.shown);
    colour.offer(0x313338);
    CHECK(colour.shown == 0x313338u && !colour.candidate);
    colour.offer(0xFF0000);
    colour.offer(0x00FF00);
    CHECK(colour.shown == 0x313338u);
    colour.offer(0x00FF00);
    CHECK(colour.shown == 0x00FF00u);

    colour = {};
    colour.offer(0x313338);
    colour.offer(0x313338);
    colour.offer(0x303237);
    colour.offer(0x313338);
    CHECK(colour.shown == 0x313338u && !colour.candidate);
    colour.offer(0x303237);
    CHECK(colour.shown == 0x313338u);
    colour.offer(0x303237);
    CHECK(colour.shown == 0x303237u);

    int first{}, second{};
    colour = {};
    colour.follow(&first);
    colour.offer(0x313338);
    colour.offer(0x313338);
    colour.follow(&first);
    colour.offer(std::nullopt);
    CHECK(colour.shown == 0x313338u);
    colour.follow(&second);
    colour.offer(std::nullopt);
    CHECK(!colour.shown);
    colour.offer(0x313338);
    colour.offer(0x313338);
    colour.follow(&first);
    colour.offer(0xFF0000);
    CHECK(colour.shown == 0x313338u);
    colour.offer(0x00FF00);
    colour.offer(0x0000FF);
    colour.offer(0xFF00FF);
    CHECK(colour.shown == 0x313338u);
    colour.offer(0xFFFF00);
    CHECK(!colour.shown);

    colour = {};
    CHECK(colour.offer(0x101010));
    CHECK(colour.offer(0x804020));
    CHECK(!colour.offer(0x804020));
    CHECK(colour.shown == 0x804020u);

    colour = {};
    for (const unsigned sample : {0x100000u, 0x300000u, 0x500000u, 0x700000u}) CHECK(colour.offer(sample));
    CHECK(!colour.offer(0x900000));
    CHECK(!colour.offer(std::nullopt));
    CHECK(!colour.offer(0x900000));
    CHECK(colour.offer(0xB00000));

    colour = {};
    colour.offer(0x101010);
    colour.offer(0x101010);
    int quick = 0;
    for (int i = 0; i < 20; ++i) quick += colour.offer(i % 2 ? 0x101010u : 0x804020u);
    CHECK(quick == SettledColour::kRechecks);
    colour.offer(0x101010);
    colour.offer(0x101010);
    CHECK(colour.offer(0x804020));

    colour = {};
    colour.follow(&first);
    colour.offer(0x101010);
    colour.offer(0x101010);
    colour.follow(&second);
    CHECK(colour.offer(0x804020));
    for (int i = 1; i < SettledColour::kRechecks; ++i) {
        CHECK(colour.offer(std::nullopt));
        CHECK(colour.shown == 0x101010u);
    }
    CHECK(!colour.offer(std::nullopt));
    CHECK(!colour.shown);

    colour = {};
    CHECK(colour.follow(&first, 0x313338));
    CHECK(colour.shown == 0x313338u);
    CHECK(!colour.follow(&first, 0x804020));
    CHECK(colour.shown == 0x313338u);
    colour.offer(std::nullopt);
    CHECK(colour.shown == 0x313338u);
    CHECK(colour.offer(0x804020));
    CHECK(colour.shown == 0x313338u);
    colour.offer(0x804020);
    CHECK(colour.shown == 0x804020u);
    CHECK(colour.follow(&second, 0x101010));
    CHECK(colour.shown == 0x101010u);
    CHECK(!colour.inherited);

    CHECK(readableColour(0x313338, false, 30) == 0x313338u);
    CHECK(readableColour(0xFFFFFF, false, 30) < readableColour(0xFFFFFF, false));
    CHECK(readableColour(0x000000, true, 30) > readableColour(0x000000, true));
    CHECK(readableColour(0xFFFFFF, false, 90) == 0x000000u);

    colour = {};
    colour.follow(&first);
    colour.offer(0x313338);
    colour.offer(0x313338);
    CHECK(colour.cover());
    CHECK(colour.shown == 0x313338u);
    CHECK(!colour.cover());
    CHECK(!colour.shown);
    CHECK(!colour.cover());
    CHECK(!colour.follow(&first, 0x313338));
    CHECK(!colour.shown);
    CHECK(colour.offer(0x313338));
    colour.offer(0x313338);
    CHECK(colour.shown == 0x313338u);
    CHECK(colour.cover());
    colour.offer(0x313338);
    CHECK(colour.cover());
    CHECK(colour.shown == 0x313338u);
    colour.rechecks = 0;
    colour.cover();
    CHECK(colour.offer(0x313338));

    Config config{true, {{L"A"}}};
    config.monitors[0].matchWindow = true;
    config.monitors[0].colour = 0x00FF00;
    CHECK(parseConfig(serialiseConfig(config)) == config);
    CHECK(serialiseConfig(Config{true, {{L"A"}}}).find("matchWindow") == std::string::npos);
    const auto primary = reinterpret_cast<HMONITOR>(1);
    const std::vector<MonitorInfo> monitors{{L"A", L"", L"\\\\.\\DISPLAY1", primary, {0, 0, 1920, 1080}, 96, true}};
    const std::vector<TaskbarInfo> bars{{nullptr, primary}};
    const auto plan = [&](const std::vector<WindowColour>& matched) {
        return planState(config, monitors, bars, {}, false, L"dd/MM/yyyy", true, {}, std::nullopt, matched);
    };
    CHECK(plan({}).bars[0].colour == 0x00FF00);
    CHECK(plan({{primary, 0x313338}}).bars[0].colour == 0x313338);
}

void testFloating() {
    Config config{true, {{L"A"}, {L"B"}}};
    config.monitors[1].floating = true;
    CHECK(parseConfig(serialiseConfig(config)) == config);
    CHECK(serialiseConfig(Config{true, {{L"A"}}}).find("floating") == std::string::npos);
    CHECK(!parseConfig(monitorJson("")).monitors[0].floating);
    CHECK(parseConfig(monitorJson("")).monitors[0].squareWhenMaximised);
    CHECK(parseConfig(monitorJson("")).monitors[0].cornerRadius == kDefaultCornerRadius);
    config.monitors[1].squareWhenMaximised = false;
    config.monitors[1].cornerRadius = 0;
    CHECK(parseConfig(serialiseConfig(config)) == config);
    const std::string plain = serialiseConfig(Config{true, {{L"A"}}});
    CHECK(plain.find("squareWhenMaximised") == std::string::npos);
    CHECK(plain.find("cornerRadius") == std::string::npos);
    CHECK(parseConfig(monitorJson(R"(,"cornerRadius":20)")).monitors[0].cornerRadius == 20);
    for (const char* bad : {R"(,"floating":1)", R"(,"floating":"true")", R"(,"squareWhenMaximised":1)",
                            R"(,"cornerRadius":-1)", R"(,"cornerRadius":21)", R"(,"cornerRadius":4.5)",
                            R"(,"cornerRadius":"8")"}) {
        CHECK(throws([&] { parseConfig(monitorJson(bad)); }));
    }
}

void testEdgeShift() {
    CHECK(edgeShift({40, 3}, 48, 7) == -2);
    CHECK(edgeShift({5, 3}, 100, 7) == 2);
    CHECK(edgeShift({92, 3}, 100, 7) == -2);
    CHECK(edgeShift({38, 3}, 48, 7) == 0);
    CHECK(edgeShift({64, 3}, 96, 7) == 22);
    CHECK(markerEdge(40, 3, 24, 7, 4) == 5);
    CHECK(markerEdge(48, 3, 24, 7, 4) == 7);
    CHECK(markerEdge(32, 3, 24, 7, 4) == 4);
}

void testFit() {
    Config config{true, {{L"A"}, {L"B"}}};
    config.monitors[1].fit = true;
    CHECK(parseConfig(serialiseConfig(config)) == config);
    CHECK(serialiseConfig(Config{true, {{L"A"}}}).find("fit") == std::string::npos);
    CHECK(!parseConfig(monitorJson("")).monitors[0].fit);
    for (const char* bad : {R"(,"fit":1)", R"(,"fit":"true")"}) {
        CHECK(throws([&] { parseConfig(monitorJson(bad)); }));
    }
}

void testIconsAndButtons() {
    Config config{true, {{L"A"}, {L"B"}}};
    config.monitors[1].alignment = Alignment::left;
    config.monitors[1].hideSearch = true;
    config.monitors[1].hideTaskView = true;
    config.monitors[1].hideWidgets = true;
    CHECK(parseConfig(serialiseConfig(config)) == config);
    CHECK(serialiseConfig(Config{true, {{L"A"}}}).find("hide") == std::string::npos);
    CHECK(!parseConfig(monitorJson("")).monitors[0].alignment);
    for (const char* bad : {R"(,"alignment":"right")", R"(,"hideSearch":1)"}) {
        CHECK(throws([&] { parseConfig(monitorJson(bad)); }));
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
    Config following{true, {{L"A", {}, 96}}};
    following.autoHide = true;
    saveConfig(path, following);
    holdRestore(path);
    const Config held = loadConfig(path);
    CHECK(held.enabled && !held.autoHide && held.monitors == following.monitors);

    Config mixed{true, {{L"A", {}, 96}}};
    mixed.monitors[0].autoHide = AutoHide::always;
    saveConfig(path, mixed);
    holdRestore(path);
    CHECK(!loadConfig(path).monitors[0].autoHide);

    Config vanished{true, {{L"A", {}, 96}, {L"B"}}};
    vanished.monitors[0].autoHide = AutoHide::maximised;
    vanished.monitors[1].hideTaskbar = true;
    saveConfig(path, vanished);
    CHECK(loadConfig(path) == vanished);
    holdRestore(path);
    CHECK(!loadConfig(path).monitors[0].autoHide && !loadConfig(path).monitors[1].hideTaskbar);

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
        CHECK(layout.getAutoHideFlagsSlot % sizeof(void*) == 0 && layout.checkSizeSlot % sizeof(void*) == 0);
        CHECK(layout.getAutoHideFlags && layout.secondaryTrayVtable);
        CHECK(layout.secondaryInterface && layout.secondaryAutoHideFlags);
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
    config.monitors = {{L"A"}};
    config.monitors[0].autoHide = AutoHide::never;
    CHECK(turnOff(config) && !config.monitors[0].autoHide);
    CHECK(!turnOff(config));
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

    Config floating{true, {{L"A"}, {L"B"}}};
    floating.monitors[0].floating = true;
    const SharedState lifted = planState(floating, monitors, bars, {}, false, L"dd/MM/yyyy");
    CHECK(lifted.barCount == 1 && lifted.bars[0].floating == 1);
    CHECK(std::wstring_view(lifted.bars[0].device) == L"\\\\.\\DISPLAY1");
    CHECK(planState(floating, monitors, {}, {}, false, L"dd/MM/yyyy").barCount == 0);
    CHECK(lifted.bars[0].radius == kDefaultCornerRadius);
    floating.monitors[0].cornerRadius = 16;
    CHECK(planState(floating, monitors, bars, {monitors[1].handle}, false, L"dd/MM/yyyy").bars[0].radius == 16);
    const SharedState squared = planState(floating, monitors, bars, {monitors[0].handle}, false, L"dd/MM/yyyy");
    CHECK(squared.barCount == 1 && squared.bars[0].floating == 0 && squared.bars[0].radius == 0);
    floating.monitors[0].squareWhenMaximised = false;
    const SharedState kept = planState(floating, monitors, bars, {monitors[0].handle}, false, L"dd/MM/yyyy");
    CHECK(kept.barCount == 1 && kept.bars[0].floating == 1 && kept.bars[0].radius == 16);
    floating.enabled = false;
    CHECK(planState(floating, monitors, bars, {}, false, L"dd/MM/yyyy").barCount == 0);

    Config fitted{true, {{L"A"}, {L"B"}}};
    fitted.monitors[0].fit = true;
    const SharedState shortened = planState(fitted, monitors, bars, {}, false, L"dd/MM/yyyy");
    CHECK(shortened.barCount == 1 && shortened.bars[0].fit == 1);
    const auto first = monitors[0].handle;
    const SharedState full = planState(fitted, monitors, bars, {first}, false, L"dd/MM/yyyy");
    CHECK(full.barCount == 1 && full.bars[0].fit == 0);
    CHECK(planState(fitted, monitors, bars, {monitors[1].handle}, false, L"dd/MM/yyyy").bars[0].fit == 1);
    CHECK(planState(fitted, monitors, bars, {}, true, L"dd/MM/yyyy").bars[0].fit == 1);
    CHECK(planState(fitted, monitors, {}, {}, false, L"dd/MM/yyyy").barCount == 0);
    fitted.enabled = false;
    CHECK(planState(fitted, monitors, bars, {}, false, L"dd/MM/yyyy").barCount == 0);

    Config aligned{true, {{L"A"}, {L"B"}}};
    aligned.monitors[0].alignment = Alignment::left;
    aligned.monitors[1].alignment = Alignment::left;
    const SharedState leftward = planState(aligned, monitors, bars, {}, false, L"dd/MM/yyyy");
    CHECK(leftward.barCount == 1 && leftward.bars[0].alignment == static_cast<int>(Alignment::left));
    CHECK(std::wstring_view(leftward.bars[0].device) == L"\\\\.\\DISPLAY2");
    aligned.monitors[1].edge = Edge::right;
    CHECK(planState(aligned, monitors, bars, {}, false, L"dd/MM/yyyy").bars[0].alignment == static_cast<int>(Alignment::left));

    Config hidden{true, {{L"A"}, {L"B"}}};
    hidden.monitors[0].hideSearch = true;
    hidden.monitors[0].hideWidgets = true;
    const SharedState fewer = planState(hidden, monitors, bars, {}, false, L"dd/MM/yyyy");
    CHECK(fewer.barCount == 1 && fewer.bars[0].hidden == (kHideSearch | kHideWidgets));
    CHECK(planState(hidden, monitors, {}, {}, false, L"dd/MM/yyyy").barCount == 0);

    Config tidy;
    tidy.extras.hideStart = true;
    CHECK(planState(tidy, monitors, bars, {}, false, L"dd/MM/yyyy").barCount == 2);
    CHECK(planState(tidy, monitors, {}, {}, false, L"dd/MM/yyyy").barCount == 0);

    const auto plan = [&](const Config& chosen) { return planState(chosen, monitors, bars, {}, false, L"dd/MM/yyyy"); };
    Config hiding{true, {{L"A"}, {L"B"}}};
    CHECK(!mainHiding(hiding, monitors) && plan(hiding).barCount == 0);
    hiding.autoHide = true;
    CHECK(mainHiding(hiding, monitors) == true && plan(hiding).autoHide && plan(hiding).barCount == 0);

    hiding.autoHide = false;
    hiding.monitors[1].autoHide = AutoHide::always;
    const SharedState secondOnly = plan(hiding);
    CHECK(!mainHiding(hiding, monitors) && secondOnly.autoHide && secondOnly.barCount == 1);
    CHECK(secondOnly.bars[0].autoHide == 1 && std::wstring_view(secondOnly.bars[0].device) == L"\\\\.\\DISPLAY2");

    hiding.monitors[0].autoHide = AutoHide::always;
    hiding.monitors[1].autoHide = AutoHide::never;
    const SharedState mainOnly = plan(hiding);
    CHECK(mainHiding(hiding, monitors) == true && mainOnly.autoHide && mainOnly.barCount == 1);
    CHECK(mainOnly.bars[0].autoHide == 0);

    hiding.monitors[0].autoHide = AutoHide::never;
    CHECK(mainHiding(hiding, monitors) == false && !plan(hiding).autoHide);
    CHECK(plan(hiding).barCount == 0);
    hiding.monitors[1].autoHide = {};
    hiding.monitors[0].autoHide = AutoHide::always;
    CHECK(plan(hiding).autoHide && plan(hiding).barCount == 0);
    hiding.monitors[1].autoHide = AutoHide::always;
    CHECK(plan(hiding).barCount == 0);

    hiding.monitors[0].autoHide = AutoHide::never;
    hiding.monitors[1].autoHide = AutoHide::never;
    hiding.autoHide = true;
    CHECK(!plan(hiding).autoHide);

    hiding.enabled = false;
    hiding.monitors[1].autoHide = AutoHide::always;
    CHECK(!plan(hiding).autoHide && plan(hiding).barCount == 0);

    const auto at = [&](const Config& chosen, const std::vector<HMONITOR>& maximised) {
        return planState(chosen, monitors, bars, {}, false, L"dd/MM/yyyy", true, maximised);
    };
    Config waiting{true, {{L"A"}, {L"B"}}};
    waiting.monitors[1].autoHide = AutoHide::maximised;
    CHECK(at(waiting, {}).autoHide && at(waiting, {}).barCount == 1 && at(waiting, {}).bars[0].autoHide == 0);
    CHECK(at(waiting, {primary}).bars[0].autoHide == 0);
    CHECK(at(waiting, {other}).barCount == 1 && at(waiting, {other}).bars[0].autoHide == 1);
    CHECK(!mainHidingIsTemporary(waiting, monitors) && at(waiting, {}).restoreHiding == kKeepHiding);
    waiting.monitors[0].autoHide = AutoHide::maximised;
    Config following{true, {{L"A"}}};
    following.monitors[0].autoHide = AutoHide::maximised;
    CHECK(at(following, {primary}).autoHide && at(following, {primary}).bars[0].autoHide == 0);
    CHECK(at(following, {other}).bars[0].autoHide == 1);
    following.monitors[0].hideTaskbar = true;
    CHECK(at(following, {other}).barCount == 1);
    CHECK(at(following, {}).barCount == 2 && at(following, {}).bars[1].autoHide == 0);
    CHECK(mainHiding(waiting, monitors, {other}) == false && mainHiding(waiting, monitors, {primary}) == true);
    CHECK(mainHidingIsTemporary(waiting, monitors));

    Config gone{true, {{L"A"}, {L"B"}}};
    gone.monitors[1].hideTaskbar = true;
    const SharedState secondGone = at(gone, {});
    CHECK(secondGone.autoHide && secondGone.barCount == 1 && secondGone.bars[0].gone == 1);
    CHECK(secondGone.bars[0].autoHide == 1 && !mainHiding(gone, monitors));
    CHECK(!canHideTaskbar(gone, monitors, monitors[0]) && canHideTaskbar(gone, monitors, monitors[1]));
    gone.monitors[0].hideTaskbar = true;
    CHECK(taskbarHidden(gone, monitors, monitors[1]) && !taskbarHidden(gone, monitors, monitors[0]));

    gone.monitors[1].hideTaskbar = false;
    CHECK(mainHiding(gone, monitors) == true && mainHidingIsTemporary(gone, monitors));
    const SharedState mainGone = at(gone, {});
    CHECK(std::wstring_view(mainGone.bars[0].device) == L"\\\\.\\DISPLAY1" && mainGone.bars[0].gone == 1);
    CHECK(mainGone.barCount == 2 && mainGone.bars[1].autoHide == 0);
    CHECK(!taskbarHidden(gone, monitors, monitors[0], false) && !canHideTaskbar(gone, monitors, monitors[0], false));
    gone.enabled = false;
    CHECK(!taskbarHidden(gone, monitors, monitors[0]));

    config.enabled = false;
    CHECK(planState(config, monitors, bars, {}, false, L"dd/MM/yyyy").barCount == 0);
    CHECK(planState(Config{}, monitors, bars, {}, false, L"dd/MM/yyyy").barCount == 0);
}

void testReservedStrips() {
    const HMONITOR primary = reinterpret_cast<HMONITOR>(1);
    const HMONITOR other = reinterpret_cast<HMONITOR>(2);
    const std::vector<MonitorInfo> monitors{{L"A", L"", L"\\\\.\\DISPLAY1", primary, {0, 0, 1600, 900}, 96, true},
                                            {L"B", L"", L"\\\\.\\DISPLAY2", other, {1600, 0, 3520, 1200}, 96, false}};
    const std::vector<TaskbarInfo> bars{{nullptr, primary, {0, 852, 1600, 900}},
                                        {nullptr, other, {1600, 1152, 3520, 1200}}};
    Config config{true, {{L"A"}, {L"B"}}};
    config.monitors[0].autoHide = AutoHide::always;
    CHECK(reservedStrips(config, monitors, bars, true).empty());

    config.monitors[1].autoHide = AutoHide::never;
    const auto bottom = reservedStrips(config, monitors, bars, true);
    const RECT below{1600, 1151, 3520, 1200};
    CHECK(bottom.size() == 1 && bottom[0].edge == Edge::bottom && EqualRect(&bottom[0].bounds, &below));
    CHECK(bottom.size() == 1 && bottom[0].device == monitors[1].device);

    const auto side = [&](Edge edge, const RECT& bar, const RECT& expected) {
        const auto strips = reservedStrips(config, monitors, {{nullptr, other, bar, edge}}, true);
        return strips.size() == 1 && strips[0].edge == edge && EqualRect(&strips[0].bounds, &expected);
    };
    CHECK(side(Edge::left, {1600, 0, 1696, 1200}, {1600, 0, 1697, 1200}));
    CHECK(side(Edge::top, {1600, 0, 3520, 48}, {1600, 0, 3520, 49}));
    CHECK(side(Edge::right, {3424, 0, 3520, 1200}, {3423, 0, 3520, 1200}));

    CHECK(reservedStrips(config, monitors, {{nullptr, other, {1600, 1198, 3520, 1246}}}, true).empty());
    CHECK(reservedStrips(config, monitors, {bars[0]}, true).empty());
    CHECK(reservedStrips(config, monitors, bars, false).empty());
    config.monitors[0].autoHide = AutoHide::never;
    CHECK(reservedStrips(config, monitors, bars, true).empty());
    config.monitors[0].autoHide.reset();
    CHECK(reservedStrips(config, monitors, bars, true).size() == 1);
    config.monitors[1].autoHide = AutoHide::maximised;
    CHECK(reservedStrips(config, monitors, bars, true, {}).size() == 1);
    config.monitors[0].autoHide = AutoHide::always;
    CHECK(reservedStrips(config, monitors, bars, true, {}).size() == 1);
    CHECK(reservedStrips(config, monitors, bars, true, {other}).empty());
    config.enabled = false;
    CHECK(reservedStrips(config, monitors, bars, true).empty());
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

void testOldLayoutKeys() {
    const Config loaded = parseConfig(
        R"({"version":1,"enabled":true,"autoHide":true,"layoutPerSetup":true,)"
        R"("setups":[{"displays":["A","B"],"mainEdge":"top","monitors":[{"id":"A","sideBarWidth":120}]},)"
        R"({"displays":[],"monitors":[]}],"extras":{"weekday":true},"mouse":{"scrollVolume":true},)"
        R"("monitors":[{"id":"A","edge":"right","sideBarWidth":96,"combine":"never"}]})");
    CHECK(loaded.enabled && loaded.autoHide && loaded.extras.weekday && loaded.mouse.scrollVolume);
    CHECK(loaded.monitors == (std::vector<MonitorConfig>{{L"A", Edge::right, 96, Combine::never}}));
    const std::string saved = serialiseConfig(loaded);
    CHECK(saved.find("setups") == std::string::npos && saved.find("layoutPerSetup") == std::string::npos);
    CHECK(parseConfig(saved) == loaded);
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
    const auto confinedTo = [](const RECT& wanted, const RECT& within, POINT at, const RECT& part) {
        const auto confined = confine(wanted, within);
        return confined && confined->at.x == at.x && confined->at.y == at.y && isRect(confined->part, part);
    };
    CHECK(!confine(shown, monitor));
    CHECK(!confine({0, 0, 120, 1080}, monitor));
    CHECK(confinedTo(hidden, monitor, {1920, 0}, {0, 0, 2, 1080}));
    CHECK(confinedTo({3838, 0, 3958, 1080}, monitor, {3720, 0}, {118, 0, 120, 1080}));
    CHECK(confinedTo({1920, -46, 3840, 2}, monitor, {1920, 0}, {0, 0, 1920, 2}));
    CHECK(confinedTo({1920, 1078, 3840, 1126}, monitor, {1920, 1032}, {0, 46, 1920, 48}));
    CHECK(confinedTo({-2038, 300, -1918, 1380}, {-1920, 300, 0, 1380}, {-1920, 300}, {0, 0, 2, 1080}));
    WINDOWPOS change{};
    change.x = 1802;
    change.cx = 120;
    change.cy = 1080;
    CHECK(isRect(rectAfter(shown, change), hidden));
    change.flags = SWP_NOMOVE | SWP_NOSIZE;
    CHECK(isRect(rectAfter(shown, change), shown));
}

}

void testPacking() {
    const Span items[] = {{500, 40}, {0, 60}, {540, 40}, {900, 100}};
    const auto centred = pack(items, 1000, 8, true);
    CHECK(centred && centred->start == 380 && centred->end == 620);
    CHECK((centred->shifts == std::vector<double>{-60, 380, -60, -380}));
    const auto left = pack(items, 1000, 8, false);
    CHECK(left && left->start == 8 && left->shifts[1] == 8);
    CHECK(!pack(items, 250, 8, true));
    CHECK(!pack({}, 1000, 8, true));
}

void testTween() {
    Tween tween;
    tween.reset({0, 100});
    tween.aim({100, 0}, 1000, 200);
    CHECK(tween.running && tween.now[0] == 0);
    tween.step(1100);
    CHECK(tween.now[0] == 87.5 && tween.now[1] == 12.5);
    tween.aim({100, 0}, 1100, 200);
    tween.step(1200);
    CHECK(!tween.running && (tween.now == Numbers{100, 0}));

    tween.aim({0, 0}, 2000, 200);
    tween.step(2100);
    const Numbers halfway = tween.now;
    tween.aim({50, 0}, 2100, 200);
    CHECK(tween.from == halfway && tween.now == halfway);
    tween.step(2300);
    CHECK((tween.now == Numbers{50, 0}));

    tween.aim({10}, 3000, 0);
    CHECK(!tween.running && (tween.now == Numbers{10}));
    tween.aim({10}, 3000, 200);
    CHECK(!tween.running);
}

int main() try {
    winrt::init_apartment();
    testConfig();
    testPacking();
    testBarHeight();
    testSeeThrough();
    testBlurAndColour();
    testWindowColour();
    testFloating();
    testEdgeShift();
    testTween();
    testFit();
    testIconsAndButtons();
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
    testReservedStrips();
    testStartupTask();
    testWindowsSettings();
    testOldLayoutKeys();
    testHiddenTaskbarClip();
    std::printf(failures ? "%d check(s) failed\n" : "All checks passed\n", failures);
    return failures != 0;
} catch (const std::exception& error) {
    std::printf("Unexpected error: %s\n", error.what());
    return 1;
}
