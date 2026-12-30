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
enum class AutoHide { never = 0, always = 1, maximised = 2 };
enum class Alignment { left = 0, centre = 1 };

inline constexpr int kMinSideBarWidth = 48;
inline constexpr int kMaxSideBarWidth = 400;
inline constexpr int kMinBarHeight = 40;
inline constexpr int kMaxBarHeight = 96;
inline constexpr int kDefaultCornerRadius = 8;
inline constexpr int kMaxCornerRadius = 20;
inline constexpr int kMaxBlur = 60;
inline constexpr unsigned kAccentColour = 0x1000000;

struct MonitorConfig {
    std::wstring id;
    std::optional<Edge> edge;
    std::optional<int> sideBarWidth;
    std::optional<Combine> combine;
    std::optional<int> seeThrough;
    bool solidWhenMaximised = false;
    bool floating = false;
    bool squareWhenMaximised = true;
    int cornerRadius = kDefaultCornerRadius;
    bool fit = false;
    std::optional<AutoHide> autoHide;
    std::optional<Alignment> alignment;
    std::optional<bool> hideSearch;
    std::optional<bool> hideTaskView;
    std::optional<bool> hideWidgets;
    std::optional<bool> hideStart;
    bool hideTaskbar = false;
    std::optional<int> barHeight;
    int blur = 0;
    std::optional<unsigned> colour;
    bool matchWindow = false;
    bool operator==(const MonitorConfig&) const = default;
};

struct Config {
    bool enabled = true;
    std::vector<MonitorConfig> monitors;
    Extras extras;
    MouseShortcuts mouse;
    bool autoHide = false;
    bool operator==(const Config&) const = default;
    const MonitorConfig* find(std::wstring_view monitorId) const;
};

MonitorConfig& entryFor(Config& config, std::wstring_view monitorId);
std::wstring colourText(unsigned colour);
int seeThroughFor(const MonitorConfig* monitor, bool maximised, bool standDown);

Config parseConfig(std::string_view utf8);
std::string serialiseConfig(const Config& config);
Config loadConfig(const std::filesystem::path& path);
void saveConfig(const std::filesystem::path& path, const Config& config);

bool holdRestore(Config& config);
bool turnOff(Config& config);
void holdRestore(const std::filesystem::path& path);

const wchar_t* edgeName(Edge edge);
