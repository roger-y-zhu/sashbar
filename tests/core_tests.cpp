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
#include "core/update_notice.h"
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

    const RECT main{0, 0, 1920, 1080};
    CHECK(placeBeside({-1080, -400, 0, 1520}, main) == std::wstring_view(L"left of the main display"));
    CHECK(placeBeside({1920, 300, 3840, 1380}, main) == std::wstring_view(L"right of the main display"));
    CHECK(placeBeside({300, -1080, 2220, 0}, main) == std::wstring_view(L"above the main display"));
    CHECK(placeBeside({0, 1080, 1920, 2160}, main) == std::wstring_view(L"below the main display"));

    for (const auto& real : listMonitors()) CHECK(real.bounds.right > real.bounds.left && real.dpi >= 96);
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
    }
}

std::string releaseJson(const std::string& tag, const std::string& body, const std::string& draft = "false",
                        const std::string& host = "https://github.com/roger-y-zhu/sashbar/releases/tag/") {
    return R"({"tag_name":")" + tag + R"(","draft":)" + draft + R"(,"prerelease":true,"html_url":")" + host + tag +
           R"(","body":)" + body + "}";
}

void testUpdateNotice() {
    CHECK(parseVersion(L"v0.2.0") == (Version{0, 2, 0}));
    CHECK(parseVersion(L"10.0.1") == (Version{10, 0, 1}));
    for (const wchar_t* bad : {L"", L"v1.2", L"1.2.3-beta", L"latest"}) CHECK(!parseVersion(bad));

    const Version current{0, 2, 0};
    const std::string lists = R"("Notes.\r\n\r\nTaskbar build: ABC1\r\n")";
    const auto find = [&](const std::string& releases) { return findFix("[" + releases + "]", current, "ABC1"); };

    const auto fix = find(releaseJson("v0.4.0", lists) + "," + releaseJson("v0.10.0", lists) + "," +
                          releaseJson("v0.3.0", lists));
    CHECK(fix && fix->version == L"0.10.0");
    CHECK(fix && fix->page == L"https://github.com/roger-y-zhu/sashbar/releases/tag/v0.10.0");
    CHECK(find(releaseJson("v0.3.0", R"("- Taskbar build: ABC1")")));
    CHECK(!find(releaseJson("v0.2.0", lists)));
    CHECK(!find(releaseJson("v0.1.0", lists)));
    CHECK(!find(releaseJson("v0.3.0", lists, "true")));
    CHECK(!find(releaseJson("v0.3.0", R"("Taskbar build: ABC12")")));
    CHECK(!find(releaseJson("v0.3.0", R"("Not yet: ABC1")")));
    CHECK(!find(releaseJson("v0.3.0", R"("Not yet supported: Taskbar build: ABC1")")));
    CHECK(!find(releaseJson("v0.3.0", R"("Taskbar build: ABC1 is not supported yet")")));
    CHECK(find(releaseJson("v0.3.0", R"("Builds:\r\n* Taskbar build: ABC1 \r\n")")));
    CHECK(!find(releaseJson("v0.3.0", "null")));
    CHECK(!find(releaseJson("v0.3.0", lists, "false", "https://example.com/")));
    CHECK(!findFix("[" + releaseJson("v0.3.0", lists) + "]", current, ""));
    for (const char* bad : {"", "{}", "[1]", R"({"message":"rate limited"})"}) CHECK(!findFix(bad, current, "ABC1"));

    const std::wstring path = L"Software\\SashbarNoticeTests" + std::to_wstring(GetCurrentProcessId());
    HKEY user = nullptr;
    CHECK(RegCreateKeyExW(HKEY_CURRENT_USER, path.c_str(), 0, nullptr, REG_OPTION_VOLATILE, KEY_ALL_ACCESS, nullptr, &user,
                          nullptr) == ERROR_SUCCESS);
    if (!user) return;
    HKEY notices = nullptr;
    RegCreateKeyExW(user, L"Software\\Sashbar\\Notices", 0, nullptr, REG_OPTION_VOLATILE, KEY_ALL_ACCESS, nullptr, &notices,
                    nullptr);
    RegCloseKey(notices);
    CHECK(readNoticeHistory(user) == NoticeHistory{});
    const NoticeHistory history{"ABC1", "DEF2", L"0.3.0", L"https://github.com/roger-y-zhu/sashbar/releases/tag/v0.3.0"};
    writeNoticeHistory(history, user);
    CHECK(readNoticeHistory(user) == history);
    writeNoticeHistory({}, user);
    CHECK(readNoticeHistory(user) == NoticeHistory{});
    RegCloseKey(user);
    RegDeleteTreeW(HKEY_CURRENT_USER, path.c_str());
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
    testModuleIdentity();
    testTaskbarLayouts();
    testUpdateNotice();
    testCrashGuard();
    testWindowsSettings();
    std::printf(failures ? "%d check(s) failed\n" : "All checks passed\n", failures);
    return failures != 0;
} catch (const std::exception& error) {
    std::printf("Unexpected error: %s\n", error.what());
    return 1;
}
