#include "core/config.h"

#include <windows.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <stdexcept>

using namespace winrt::Windows::Data::Json;

namespace {

constexpr int kVersion = 1;
constexpr const wchar_t* kEdgeNames[] = {L"left", L"top", L"right", L"bottom"};

Edge parseEdge(std::wstring_view name) {
    for (int i = 0; i < 4; ++i) {
        if (name == kEdgeNames[i]) return static_cast<Edge>(i);
    }
    throw std::runtime_error("'edge' must be left, top, right or bottom");
}

int parseWidth(double value) {
    if (value != std::floor(value) || value < kMinSideBarWidth || value > kMaxSideBarWidth) {
        throw std::runtime_error("'sideBarWidth' must be a whole number from " + std::to_string(kMinSideBarWidth) +
                                 " to " + std::to_string(kMaxSideBarWidth));
    }
    return static_cast<int>(value);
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
    for (const auto& id : displays) {
        if (const auto* monitor = findIn(layout, id)) next.monitors.push_back(*monitor);
    }
    std::erase_if(setups, [&](const Setup& setup) { return setup.displays == displays; });
    setups.push_back(std::move(next));
}

Config parseConfig(std::string_view utf8) try {
    const auto root = JsonObject::Parse(winrt::to_hstring(utf8));
    if (root.GetNamedNumber(L"version") != kVersion) throw std::runtime_error("unsupported configuration version");

    Config config;
    config.enabled = root.GetNamedBoolean(L"enabled");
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
