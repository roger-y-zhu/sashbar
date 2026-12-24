#include "core/config.h"

#include <windows.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <utility>

using namespace winrt::Windows::Data::Json;

namespace {

constexpr int kVersion = 1;
constexpr const wchar_t* kEdgeNames[] = {L"left", L"top", L"right", L"bottom"};
constexpr const wchar_t* kCombineNames[] = {L"always", L"whenFull", L"never"};
constexpr const wchar_t* kDoubleClickNames[] = {L"none", L"showDesktop", L"taskManager"};
constexpr std::pair<const wchar_t*, bool MouseShortcuts::*> kMouseSwitches[] = {
    {L"scrollVolume", &MouseShortcuts::scrollVolume},
    {L"middleClickClose", &MouseShortcuts::middleClickClose},
    {L"cycleGroup", &MouseShortcuts::cycleGroup},
    {L"scrollSwitch", &MouseShortcuts::scrollSwitch}};

MouseShortcuts parseMouse(const JsonObject& object) {
    MouseShortcuts mouse;
    for (const auto& [name, member] : kMouseSwitches) {
        if (object.HasKey(name)) mouse.*member = object.GetNamedBoolean(name);
    }
    if (!object.HasKey(L"doubleClick")) return mouse;
    const auto action = object.GetNamedString(L"doubleClick");
    for (int i = 0; i < 3; ++i) {
        if (action != kDoubleClickNames[i]) continue;
        mouse.doubleClick = static_cast<DoubleClickAction>(i);
        return mouse;
    }
    throw std::runtime_error("'doubleClick' must be none, showDesktop or taskManager");
}

JsonObject serialiseMouse(const MouseShortcuts& mouse) {
    JsonObject object;
    for (const auto& [name, member] : kMouseSwitches) {
        if (mouse.*member) object.Insert(name, JsonValue::CreateBooleanValue(true));
    }
    if (mouse.doubleClick != DoubleClickAction::none) {
        object.Insert(L"doubleClick", JsonValue::CreateStringValue(kDoubleClickNames[static_cast<int>(mouse.doubleClick)]));
    }
    return object;
}

Edge parseEdge(std::wstring_view name) {
    for (int i = 0; i < 4; ++i) {
        if (name == kEdgeNames[i]) return static_cast<Edge>(i);
    }
    throw std::runtime_error("'edge' must be left, top, right or bottom");
}

Combine parseCombine(std::wstring_view name) {
    for (int i = 0; i < 3; ++i) {
        if (name == kCombineNames[i]) return static_cast<Combine>(i);
    }
    throw std::runtime_error("'combine' must be always, whenFull or never");
}

int parseWidth(double value) {
    if (value != std::floor(value) || value < kMinSideBarWidth || value > kMaxSideBarWidth) {
        throw std::runtime_error("'sideBarWidth' must be a whole number from " + std::to_string(kMinSideBarWidth) +
                                 " to " + std::to_string(kMaxSideBarWidth));
    }
    return static_cast<int>(value);
}

int parseSeeThrough(double value) {
    if (value != std::floor(value) || value < 1 || value > 100) {
        throw std::runtime_error("'seeThrough' must be a whole number from 1 to 100");
    }
    return static_cast<int>(value);
}

Extras parseExtras(const JsonObject& object) {
    Extras extras;
    extras.compactClock = object.GetNamedBoolean(L"compactClock", false);
    extras.weekday = object.GetNamedBoolean(L"weekday", false);
    extras.tighterTray = object.GetNamedBoolean(L"tighterTray", false);
    extras.hideStart = object.GetNamedBoolean(L"hideStart", false);
    extras.dateFormat = object.GetNamedString(L"dateFormat", L"");
    if (extras.dateFormat.size() > kMaxDateFormatLength) {
        throw std::runtime_error("'dateFormat' must be at most " + std::to_string(kMaxDateFormatLength) + " characters");
    }
    return extras;
}

JsonObject serialiseExtras(const Extras& extras) {
    JsonObject object;
    const auto add = [&](const wchar_t* name, bool on) {
        if (on) object.Insert(name, JsonValue::CreateBooleanValue(true));
    };
    add(L"compactClock", extras.compactClock);
    add(L"weekday", extras.weekday);
    add(L"tighterTray", extras.tighterTray);
    add(L"hideStart", extras.hideStart);
    if (!extras.dateFormat.empty()) object.Insert(L"dateFormat", JsonValue::CreateStringValue(extras.dateFormat));
    return object;
}

[[noreturn]] void throwFileError(const char* action, DWORD error = GetLastError()) {
    throw std::runtime_error(std::string(action) + " (Windows error " + std::to_string(error) + ")");
}

const MonitorConfig* findIn(const std::vector<MonitorConfig>& monitors, std::wstring_view id) {
    for (const auto& monitor : monitors) {
        if (monitor.id == id) return &monitor;
    }
    return nullptr;
}

MonitorConfig entryOf(const std::vector<MonitorConfig>& monitors, const std::wstring& id) {
    const auto* const found = findIn(monitors, id);
    return found ? *found : MonitorConfig{id};
}

void put(std::vector<MonitorConfig>& monitors, const MonitorConfig& entry) {
    const auto found = std::ranges::find(monitors, entry.id, &MonitorConfig::id);
    if (entry == MonitorConfig{entry.id}) {
        if (found != monitors.end()) monitors.erase(found);
    } else if (found != monitors.end()) {
        *found = entry;
    } else {
        monitors.push_back(entry);
    }
}

std::vector<MonitorConfig> parseMonitors(const JsonArray& array) {
    std::vector<MonitorConfig> monitors;
    for (const auto& value : array) {
        const auto object = value.GetObject();
        MonitorConfig monitor;
        monitor.id = object.GetNamedString(L"id");
        if (monitor.id.empty()) throw std::runtime_error("a monitor has an empty 'id'");
        if (findIn(monitors, monitor.id)) throw std::runtime_error("a monitor is listed twice");
        if (object.HasKey(L"edge")) monitor.edge = parseEdge(object.GetNamedString(L"edge"));
        if (object.HasKey(L"sideBarWidth")) monitor.sideBarWidth = parseWidth(object.GetNamedNumber(L"sideBarWidth"));
        if (object.HasKey(L"combine")) monitor.combine = parseCombine(object.GetNamedString(L"combine"));
        if (object.HasKey(L"seeThrough")) monitor.seeThrough = parseSeeThrough(object.GetNamedNumber(L"seeThrough"));
        monitor.solidWhenMaximised = object.GetNamedBoolean(L"solidWhenMaximised", false);
        monitors.push_back(std::move(monitor));
    }
    return monitors;
}

JsonArray serialiseMonitors(const std::vector<MonitorConfig>& monitors) {
    JsonArray array;
    for (const auto& monitor : monitors) {
        JsonObject object;
        object.Insert(L"id", JsonValue::CreateStringValue(monitor.id));
        if (monitor.edge) object.Insert(L"edge", JsonValue::CreateStringValue(edgeName(*monitor.edge)));
        if (monitor.sideBarWidth) object.Insert(L"sideBarWidth", JsonValue::CreateNumberValue(*monitor.sideBarWidth));
        if (monitor.combine) {
            object.Insert(L"combine", JsonValue::CreateStringValue(kCombineNames[static_cast<int>(*monitor.combine)]));
        }
        if (monitor.seeThrough) object.Insert(L"seeThrough", JsonValue::CreateNumberValue(*monitor.seeThrough));
        if (monitor.solidWhenMaximised) object.Insert(L"solidWhenMaximised", JsonValue::CreateBooleanValue(true));
        array.Append(object);
    }
    return array;
}

Setup parseSetup(const JsonObject& object) {
    Setup setup;
    for (const auto& value : object.GetNamedArray(L"displays")) {
        setup.displays.emplace_back(value.GetString());
        if (setup.displays.back().empty()) throw std::runtime_error("a setup lists an empty display");
    }
    std::ranges::sort(setup.displays);
    if (setup.displays.empty()) throw std::runtime_error("a setup lists no displays");
    if (std::ranges::adjacent_find(setup.displays) != setup.displays.end()) {
        throw std::runtime_error("a setup lists a display twice");
    }
    if (object.HasKey(L"mainEdge")) setup.mainEdge = parseEdge(object.GetNamedString(L"mainEdge"));
    setup.monitors = parseMonitors(object.GetNamedArray(L"monitors"));
    return setup;
}

JsonObject serialiseSetup(const Setup& setup) {
    JsonArray displays;
    for (const auto& display : setup.displays) displays.Append(JsonValue::CreateStringValue(display));
    JsonObject object;
    object.Insert(L"displays", displays);
    if (setup.mainEdge) object.Insert(L"mainEdge", JsonValue::CreateStringValue(edgeName(*setup.mainEdge)));
    object.Insert(L"monitors", serialiseMonitors(setup.monitors));
    return object;
}

}

const wchar_t* edgeName(Edge edge) { return kEdgeNames[static_cast<int>(edge)]; }

int seeThroughFor(const MonitorConfig* monitor, bool maximised, bool standDown) {
    if (!monitor || !monitor->seeThrough || standDown || (maximised && monitor->solidWhenMaximised)) return 0;
    return *monitor->seeThrough;
}

const Setup* Config::setupFor(const std::vector<std::wstring>& displays) const {
    if (!layoutPerSetup) return nullptr;
    for (const auto& setup : setups) {
        if (setup.displays == displays) return &setup;
    }
    return nullptr;
}

const MonitorConfig* Config::find(std::wstring_view monitorId, const std::vector<std::wstring>& displays) const {
    const Setup* const setup = setupFor(displays);
    return findIn(setup ? setup->monitors : monitors, monitorId);
}

void Config::remember(const std::vector<std::wstring>& displays, std::optional<Edge> mainEdge,
                      const std::vector<MonitorConfig>& layout) {
    if (!layoutPerSetup || displays.empty()) return;
    Setup next{displays, mainEdge, {}};
    for (const auto& id : displays) put(next.monitors, entryOf(layout, id));
    const auto found = std::ranges::find(setups, displays, &Setup::displays);
    if (found != setups.end()) *found = std::move(next);
    else setups.push_back(std::move(next));
}

Config Config::effective(const std::vector<std::wstring>& displays) const {
    Config result = *this;
    if (const Setup* const setup = setupFor(displays)) {
        for (const auto& id : displays) put(result.monitors, entryOf(setup->monitors, id));
    }
    return result;
}

void Config::adopt(const Config& changed, const std::vector<std::wstring>& displays, std::optional<Edge> mainEdge) {
    const Config shown = effective(displays);
    enabled = changed.enabled;
    for (const auto& id : displays) {
        const MonitorConfig entry = entryOf(changed.monitors, id);
        if (entry != entryOf(shown.monitors, id)) put(monitors, entry);
    }
    remember(displays, mainEdge, changed.monitors);
}

Config parseConfig(std::string_view utf8) try {
    const auto root = JsonObject::Parse(winrt::to_hstring(utf8));
    if (root.GetNamedNumber(L"version") != kVersion) throw std::runtime_error("unsupported configuration version");

    Config config;
    config.enabled = root.GetNamedBoolean(L"enabled");
    if (root.HasKey(L"autoHide")) config.autoHide = root.GetNamedBoolean(L"autoHide");
    if (root.HasKey(L"mouse")) config.mouse = parseMouse(root.GetNamedObject(L"mouse"));
    config.monitors = parseMonitors(root.GetNamedArray(L"monitors"));
    if (root.HasKey(L"layoutPerSetup")) config.layoutPerSetup = root.GetNamedBoolean(L"layoutPerSetup");
    if (root.HasKey(L"setups")) {
        for (const auto& value : root.GetNamedArray(L"setups")) {
            Setup setup = parseSetup(value.GetObject());
            if (std::ranges::any_of(config.setups, [&](const Setup& other) { return other.displays == setup.displays; })) {
                throw std::runtime_error("a setup is listed twice");
            }
            config.setups.push_back(std::move(setup));
        }
    }
    if (root.HasKey(L"extras")) config.extras = parseExtras(root.GetNamedObject(L"extras"));
    return config;
} catch (const winrt::hresult_error& error) {
    throw std::runtime_error("invalid configuration: " + winrt::to_string(error.message()));
}

std::string serialiseConfig(const Config& config) {
    JsonObject root;
    root.Insert(L"version", JsonValue::CreateNumberValue(kVersion));
    root.Insert(L"enabled", JsonValue::CreateBooleanValue(config.enabled));
    root.Insert(L"monitors", serialiseMonitors(config.monitors));
    if (config.layoutPerSetup) root.Insert(L"layoutPerSetup", JsonValue::CreateBooleanValue(true));
    if (!config.setups.empty()) {
        JsonArray setups;
        for (const auto& setup : config.setups) setups.Append(serialiseSetup(setup));
        root.Insert(L"setups", setups);
    }
    if (config.extras != Extras{}) root.Insert(L"extras", serialiseExtras(config.extras));
    if (config.mouse.any()) root.Insert(L"mouse", serialiseMouse(config.mouse));
    if (config.autoHide) root.Insert(L"autoHide", JsonValue::CreateBooleanValue(true));
    return winrt::to_string(root.Stringify());
}

Config loadConfig(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("cannot open the configuration file");
    return parseConfig(std::string(std::istreambuf_iterator<char>(file), {}));
}

void saveConfig(const std::filesystem::path& path, const Config& config) {
    const std::string text = serialiseConfig(config);
    parseConfig(text);

    const std::filesystem::path temporary = path.wstring() + L".tmp";
    const std::filesystem::path backup = path.wstring() + L".bak";
    winrt::file_handle file{CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr)};
    if (!file) throwFileError("cannot create the temporary configuration file");
    DWORD written = 0;
    if (!WriteFile(file.get(), text.data(), static_cast<DWORD>(text.size()), &written, nullptr) ||
        written != text.size() || !FlushFileBuffers(file.get())) {
        throwFileError("cannot write the configuration file");
    }
    file.close();

    if (ReplaceFileW(path.c_str(), temporary.c_str(), backup.c_str(), 0, nullptr, nullptr)) return;
    const DWORD error = GetLastError();
    if (error != ERROR_FILE_NOT_FOUND) throwFileError("cannot replace the configuration file", error);
    if (!MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_WRITE_THROUGH)) {
        throwFileError("cannot save the configuration file");
    }
}

bool holdRestore(Config& config) {
    bool held = std::exchange(config.autoHide, false);
    if (config.layoutPerSetup && config.enabled) {
        config.enabled = false;
        held = true;
    }
    return held;
}

bool turnOff(Config& config) {
    const bool held = holdRestore(config);
    return std::exchange(config.enabled, false) || held;
}

void holdRestore(const std::filesystem::path& path) {
    if (!std::filesystem::exists(path)) return;
    Config config = loadConfig(path);
    if (holdRestore(config)) saveConfig(path, config);
}
