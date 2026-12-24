#pragma once
#include <windows.h>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

enum class DoubleClickAction { none, showDesktop, taskManager };

struct MouseShortcuts {
    bool scrollVolume = false;
    bool middleClickClose = false;
    bool cycleGroup = false;
    bool scrollSwitch = false;
    DoubleClickAction doubleClick = DoubleClickAction::none;
    bool operator==(const MouseShortcuts&) const = default;
    bool any() const;
};

enum class TaskbarTarget { unknown, empty, appButton, other };
enum class WheelAction { passThrough, volume, switchWindow };

WheelAction wheelAction(const MouseShortcuts& shortcuts, TaskbarTarget target);
int runningWindows(std::wstring_view buttonName);
std::wstring appNameOf(std::wstring_view buttonName);
HWND windowOfButtonId(std::wstring_view automationId);

class WheelSteps {
public:
    int add(int delta);

private:
    int pending_ = 0;
};

class DoubleClick {
public:
    bool click(POINT point, DWORD time, DWORD maxDelay, SIZE area);

private:
    std::optional<std::pair<POINT, DWORD>> first_;
};

class HoverPacing {
public:
    static constexpr ULONGLONG kRestMs = 50;
    static constexpr ULONGLONG kMovingMs = 150;

    void moved(ULONGLONG now) { movedAt_ = now; }
    void lookedUp(ULONGLONG now) { lookedUpAt_ = now; }
    ULONGLONG dueAt() const;

private:
    ULONGLONG movedAt_ = 0;
    ULONGLONG lookedUpAt_ = 0;
};

struct AppWindow {
    HWND window;
    std::wstring app;
};

class WindowOrder {
public:
    const std::vector<AppWindow>& update(const std::vector<AppWindow>& open);

private:
    std::vector<AppWindow> order_;
};

HWND nextWindow(const std::vector<AppWindow>& order, HWND current, int step);
