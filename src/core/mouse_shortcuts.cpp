#include "core/mouse_shortcuts.h"

#include <algorithm>
#include <cstdlib>
#include <cwctype>

bool MouseShortcuts::any() const { return *this != MouseShortcuts{}; }

WheelAction wheelAction(const MouseShortcuts& shortcuts, TaskbarTarget target) {
    if (shortcuts.scrollSwitch && target == TaskbarTarget::appButton) return WheelAction::switchWindow;
    return shortcuts.scrollVolume ? WheelAction::volume : WheelAction::passThrough;
}

int runningWindows(std::wstring_view buttonName) {
    const size_t end = buttonName.rfind(L" running window");
    if (end == std::wstring_view::npos) return 0;
    size_t start = end;
    while (start > 0 && std::iswdigit(buttonName[start - 1])) --start;
    if (start == end || !buttonName.substr(0, start).ends_with(L" - ")) return 0;
    int count = 0;
    for (const wchar_t c : buttonName.substr(start, end - start)) count = std::min(count * 10 + (c - L'0'), 1000);
    return count;
}

std::wstring appNameOf(std::wstring_view buttonName) {
    if (!runningWindows(buttonName)) return {};
    return std::wstring(buttonName.substr(0, buttonName.rfind(L" - ")));
}

HWND windowOfButtonId(std::wstring_view automationId) {
    constexpr std::wstring_view prefix = L"Window: ";
    if (!automationId.starts_with(prefix)) return nullptr;
    const std::wstring handle(automationId.substr(prefix.size()));
    return reinterpret_cast<HWND>(static_cast<UINT_PTR>(std::wcstoull(handle.c_str(), nullptr, 16)));
}

int WheelSteps::add(int delta) {
    if ((delta > 0) != (pending_ > 0)) pending_ = 0;
    pending_ += delta;
    const int steps = pending_ / WHEEL_DELTA;
    pending_ -= steps * WHEEL_DELTA;
    return steps;
}

bool DoubleClick::click(POINT point, DWORD time, DWORD maxDelay, SIZE area) {
    if (first_ && time - first_->second <= maxDelay && std::abs(point.x - first_->first.x) <= area.cx / 2 &&
        std::abs(point.y - first_->first.y) <= area.cy / 2) {
        first_.reset();
        return true;
    }
    first_ = {point, time};
    return false;
}

ULONGLONG HoverPacing::dueAt() const { return std::min(movedAt_ + kRestMs, lookedUpAt_ + kMovingMs); }

const std::vector<AppWindow>& WindowOrder::update(const std::vector<AppWindow>& open) {
    std::erase_if(order_, [&](const AppWindow& known) {
        return std::ranges::none_of(open, [&](const AppWindow& window) { return window.window == known.window; });
    });
    for (const auto& window : open) {
        if (std::ranges::any_of(order_, [&](const AppWindow& known) { return known.window == window.window; })) continue;
        auto place = order_.end();
        for (auto known = order_.begin(); known != order_.end(); ++known) {
            if (known->app == window.app) place = known + 1;
        }
        order_.insert(place, window);
    }
    return order_;
}

HWND nextWindow(const std::vector<AppWindow>& order, HWND current, int step) {
    const int size = static_cast<int>(order.size());
    if (!size) return nullptr;
    const auto found = std::ranges::find_if(order, [&](const AppWindow& window) { return window.window == current; });
    if (found == order.end()) return order[step > 0 ? 0 : size - 1].window;
    const int index = static_cast<int>(found - order.begin());
    return order[((index + step) % size + size) % size].window;
}
