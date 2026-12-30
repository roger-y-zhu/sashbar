#include "core/config.h"

#include <windows.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>

#include <cmath>
#include <cwchar>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <utility>

using namespace winrt::Windows::Data::Json;

namespace {

constexpr int kVersion = 1;
constexpr const wchar_t* kEdgeNames[] = {L"left", L"top", L"right", L"bottom"};
constexpr const wchar_t* kCombineNames[] = {L"always", L"whenFull", L"never"};
constexpr const wchar_t* kAutoHideNames[] = {L"never", L"always", L"maximised"};
constexpr const wchar_t* kAlignmentNames[] = {L"left", L"centre"};
constexpr std::pair<const wchar_t*, std::optional<bool> MonitorConfig::*> kButtonSwitches[] = {
    {L"hideSearch", &MonitorConfig::hideSearch},
    {L"hideTaskView", &MonitorConfig::hideTaskView},
    {L"hideWidgets", &MonitorConfig::hideWidgets},
    {L"hideStart", &MonitorConfig::hideStart}};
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

AutoHide parseAutoHide(std::wstring_view name) {
    for (size_t i = 0; i < std::size(kAutoHideNames); ++i) {
        if (name == kAutoHideNames[i]) return static_cast<AutoHide>(i);
    }
    throw std::runtime_error("unknown auto-hide choice");
}

Alignment parseAlignment(std::wstring_view name) {
    for (int i = 0; i < 2; ++i) {
        if (name == kAlignmentNames[i]) return static_cast<Alignment>(i);
    }
    throw std::runtime_error("'alignment' must be left or centre");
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

int parseHeight(double value) {
    if (value != std::floor(value) || value < kMinBarHeight || value > kMaxBarHeight) {
        throw std::runtime_error("'barHeight' must be a whole number from " + std::to_string(kMinBarHeight) + " to " +
                                 std::to_string(kMaxBarHeight));
    }
    return static_cast<int>(value);
}

int parseSeeThrough(double value) {
    if (value != std::floor(value) || value < 1 || value > 100) {
        throw std::runtime_error("'seeThrough' must be a whole number from 1 to 100");
    }
    return static_cast<int>(value);
}

int parseRadius(double value) {
    if (value != std::floor(value) || value < 0 || value > kMaxCornerRadius) {
        throw std::runtime_error("'cornerRadius' must be a whole number from 0 to " + std::to_string(kMaxCornerRadius));
    }
    return static_cast<int>(value);
}

int parseBlur(double value) {
    if (value != std::floor(value) || value < 1 || value > kMaxBlur) {
        throw std::runtime_error("'blur' must be a whole number from 1 to " + std::to_string(kMaxBlur));
    }
    return static_cast<int>(value);
}

unsigned parseColour(std::wstring_view value) {
    const bool valid = value.size() == 7 && value[0] == L'#' &&
                       value.find_first_not_of(L"0123456789abcdefABCDEF", 1) == std::wstring_view::npos;
    if (!valid) throw std::runtime_error("'colour' must look like \"#1A2B3C\"");
    return static_cast<unsigned>(std::wcstoul(std::wstring(value.substr(1)).c_str(), nullptr, 16));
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
        if (object.HasKey(L"barHeight")) monitor.barHeight = parseHeight(object.GetNamedNumber(L"barHeight"));
        if (object.HasKey(L"combine")) monitor.combine = parseCombine(object.GetNamedString(L"combine"));
        if (object.HasKey(L"seeThrough")) monitor.seeThrough = parseSeeThrough(object.GetNamedNumber(L"seeThrough"));
        if (object.HasKey(L"blur")) monitor.blur = parseBlur(object.GetNamedNumber(L"blur"));
        if (object.HasKey(L"colour")) {
            const auto colour = object.GetNamedString(L"colour");
            monitor.colour = colour == L"accent" ? kAccentColour : parseColour(colour);
        }
        monitor.matchWindow = object.GetNamedBoolean(L"matchWindow", false);
        monitor.solidWhenMaximised = object.GetNamedBoolean(L"solidWhenMaximised", false);
        monitor.floating = object.GetNamedBoolean(L"floating", false);
        monitor.squareWhenMaximised = object.GetNamedBoolean(L"squareWhenMaximised", true);
        if (object.HasKey(L"cornerRadius")) monitor.cornerRadius = parseRadius(object.GetNamedNumber(L"cornerRadius"));
        monitor.fit = object.GetNamedBoolean(L"fit", false);
        if (object.HasKey(L"autoHide")) monitor.autoHide = parseAutoHide(object.GetNamedString(L"autoHide"));
        if (object.HasKey(L"alignment")) monitor.alignment = parseAlignment(object.GetNamedString(L"alignment"));
        for (const auto& [name, member] : kButtonSwitches) {
            if (object.HasKey(name)) monitor.*member = object.GetNamedBoolean(name);
        }
        monitor.hideTaskbar = object.GetNamedBoolean(L"hideTaskbar", false);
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
        if (monitor.barHeight) object.Insert(L"barHeight", JsonValue::CreateNumberValue(*monitor.barHeight));
        if (monitor.combine) {
            object.Insert(L"combine", JsonValue::CreateStringValue(kCombineNames[static_cast<int>(*monitor.combine)]));
        }
        if (monitor.seeThrough) object.Insert(L"seeThrough", JsonValue::CreateNumberValue(*monitor.seeThrough));
        if (monitor.blur) object.Insert(L"blur", JsonValue::CreateNumberValue(monitor.blur));
        if (monitor.colour) object.Insert(L"colour", JsonValue::CreateStringValue(
                                                  *monitor.colour == kAccentColour ? L"accent" : colourText(*monitor.colour)));
        if (monitor.matchWindow) object.Insert(L"matchWindow", JsonValue::CreateBooleanValue(true));
        if (monitor.solidWhenMaximised) object.Insert(L"solidWhenMaximised", JsonValue::CreateBooleanValue(true));
        if (monitor.floating) object.Insert(L"floating", JsonValue::CreateBooleanValue(true));
        if (!monitor.squareWhenMaximised) object.Insert(L"squareWhenMaximised", JsonValue::CreateBooleanValue(false));
        if (monitor.cornerRadius != kDefaultCornerRadius) {
            object.Insert(L"cornerRadius", JsonValue::CreateNumberValue(monitor.cornerRadius));
        }
        if (monitor.fit) object.Insert(L"fit", JsonValue::CreateBooleanValue(true));
        if (monitor.autoHide) {
            object.Insert(L"autoHide", JsonValue::CreateStringValue(kAutoHideNames[static_cast<int>(*monitor.autoHide)]));
        }
        if (monitor.alignment) {
            object.Insert(L"alignment", JsonValue::CreateStringValue(kAlignmentNames[static_cast<int>(*monitor.alignment)]));
        }
        for (const auto& [name, member] : kButtonSwitches) {
            if (monitor.*member) object.Insert(name, JsonValue::CreateBooleanValue(*(monitor.*member)));
        }
        if (monitor.hideTaskbar) object.Insert(L"hideTaskbar", JsonValue::CreateBooleanValue(true));
        array.Append(object);
    }
    return array;
}

}

const wchar_t* edgeName(Edge edge) { return kEdgeNames[static_cast<int>(edge)]; }

std::wstring colourText(unsigned colour) {
    wchar_t text[8]{};
    swprintf_s(text, L"#%06X", colour & 0xFFFFFF);
    return text;
}

int seeThroughFor(const MonitorConfig* monitor, bool maximised, bool standDown) {
    if (!monitor || !monitor->seeThrough || standDown || (maximised && monitor->solidWhenMaximised)) return 0;
    return *monitor->seeThrough;
}

const MonitorConfig* Config::find(std::wstring_view monitorId) const { return findIn(monitors, monitorId); }

MonitorConfig& entryFor(Config& config, std::wstring_view monitorId) {
    for (auto& monitor : config.monitors) {
        if (monitor.id == monitorId) return monitor;
    }
    return config.monitors.emplace_back(MonitorConfig{std::wstring(monitorId)});
}

Config parseConfig(std::string_view utf8) try {
    const auto root = JsonObject::Parse(winrt::to_hstring(utf8));
    if (root.GetNamedNumber(L"version") != kVersion) throw std::runtime_error("unsupported configuration version");

    Config config;
    config.enabled = root.GetNamedBoolean(L"enabled");
    if (root.HasKey(L"autoHide")) config.autoHide = root.GetNamedBoolean(L"autoHide");
    if (root.HasKey(L"mouse")) config.mouse = parseMouse(root.GetNamedObject(L"mouse"));
    config.monitors = parseMonitors(root.GetNamedArray(L"monitors"));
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
    for (auto& monitor : config.monitors) {
        held |= std::exchange(monitor.autoHide, std::nullopt).has_value();
        held |= std::exchange(monitor.hideTaskbar, false);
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
