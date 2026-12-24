#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/extras.h"
#include "core/mouse_shortcuts.h"

enum class Edge { left = 0, top = 1, right = 2, bottom = 3 };

enum class Combine { always = 0, whenFull = 1, never = 2 };

inline constexpr int kMinSideBarWidth = 48;
inline constexpr int kMaxSideBarWidth = 400;

struct MonitorConfig {
    std::wstring id;
    std::optional<Edge> edge;
    std::optional<int> sideBarWidth;
    std::optional<Combine> combine;
    std::optional<int> seeThrough;
    bool solidWhenMaximised = false;
    bool operator==(const MonitorConfig&) const = default;
};

struct Setup {
    std::vector<std::wstring> displays;
    std::optional<Edge> mainEdge;
    std::vector<MonitorConfig> monitors;
    bool operator==(const Setup&) const = default;
};

struct Config {
    bool enabled = true;
    std::vector<MonitorConfig> monitors;
    bool layoutPerSetup = false;
    std::vector<Setup> setups;
    Extras extras;
    MouseShortcuts mouse;
    bool autoHide = false;
    bool operator==(const Config&) const = default;
    const Setup* setupFor(const std::vector<std::wstring>& displays) const;
    const MonitorConfig* find(std::wstring_view monitorId, const std::vector<std::wstring>& displays = {}) const;
    void remember(const std::vector<std::wstring>& displays, std::optional<Edge> mainEdge,
                  const std::vector<MonitorConfig>& layout);
    Config effective(const std::vector<std::wstring>& displays) const;
    void adopt(const Config& changed, const std::vector<std::wstring>& displays, std::optional<Edge> mainEdge);
};

int seeThroughFor(const MonitorConfig* monitor, bool maximised, bool standDown);

Config parseConfig(std::string_view utf8);
std::string serialiseConfig(const Config& config);
Config loadConfig(const std::filesystem::path& path);
void saveConfig(const std::filesystem::path& path, const Config& config);

bool holdRestore(Config& config);
bool turnOff(Config& config);
void holdRestore(const std::filesystem::path& path);

const wchar_t* edgeName(Edge edge);
