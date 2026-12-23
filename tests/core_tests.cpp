#include <windows.h>
#include <winrt/base.h>

#include <cstdio>
#include <stdexcept>
#include <string>

#include "core/config.h"
#include "core/module_identity.h"
#include "core/monitors.h"
#include "core/taskbar_rules.h"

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
    const Config config{true, {{L"ABC1234#5&1&0&UID1", Edge::left, 96}, {L"D\u00e9#2", Edge::bottom, {}}, {L"X", {}, {}}}};
    CHECK(parseConfig(serialiseConfig(config)) == config);
    CHECK(config.find(L"X") && !config.find(L"missing"));

    CHECK(!throws([] { parseConfig(monitorJson("")); }));
    CHECK(!throws([] { parseConfig(monitorJson(R"(,"sideBarWidth":48)")); }));
    CHECK(!throws([] { parseConfig(monitorJson(R"(,"sideBarWidth":400)")); }));
    for (const char* bad : {R"(,"sideBarWidth":47)", R"(,"sideBarWidth":401)", R"(,"sideBarWidth":96.5)",
                            R"(,"sideBarWidth":"96")", R"(,"edge":"middle")", R"(,"edge":1)", R"(},{"id":"A")"}) {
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

    for (const auto& real : listMonitors()) CHECK(real.bounds.right > real.bounds.left && real.dpi >= 96);
}

void testModuleIdentity() {
    const std::string identity = moduleIdentity(GetModuleHandleW(L"ntdll.dll"));
    CHECK(identity.size() > 32);
    const HMODULE mapped = LoadLibraryExW(L"ntdll.dll", nullptr, LOAD_LIBRARY_AS_IMAGE_RESOURCE | LOAD_LIBRARY_SEARCH_SYSTEM32);
    CHECK(moduleIdentity(mapped) == identity);
    FreeLibrary(mapped);
    CHECK(moduleIdentity(nullptr).empty());
    CHECK(!isSupportedTaskbar(""));
    CHECK(!isSupportedTaskbar(identity));
}

void testSideBarWidth() {
    const RECT monitor{0, 0, 2560, 1440};
    WINDOWPOS left{nullptr, nullptr, 0, 0, 160, 1440, 0};
    applySideBarWidth(left, monitor, 96);
    CHECK(left.x == 0 && left.cx == 96 && left.cy == 1440);
    WINDOWPOS right{nullptr, nullptr, 2400, 0, 160, 1440, 0};
    applySideBarWidth(right, monitor, 96);
    CHECK(right.x == 2464 && right.cx == 96);
    WINDOWPOS bottom{nullptr, nullptr, 0, 1392, 2560, 48, 0};
    applySideBarWidth(bottom, monitor, 96);
    CHECK(bottom.x == 0 && bottom.cx == 2560 && bottom.cy == 48);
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

}

int main() try {
    winrt::init_apartment();
    testConfig();
    testConfigFile();
    testMonitors();
    testModuleIdentity();
    testSideBarWidth();
    testCrashGuard();
    std::printf(failures ? "%d check(s) failed\n" : "All checks passed\n", failures);
    return failures != 0;
} catch (const std::exception& error) {
    std::printf("Unexpected error: %s\n", error.what());
    return 1;
}
