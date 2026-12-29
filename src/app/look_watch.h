#pragma once
#include <windows.h>

#include <optional>
#include <vector>

struct LookConditions {
    bool translucentTb = false;
    bool highContrast = false;
    std::vector<HMONITOR> maximised;
    std::optional<unsigned> accent;
    bool operator==(const LookConditions&) const = default;
};

struct MaximisedWindow {
    HMONITOR monitor;
    HWND window;
};

std::vector<MaximisedWindow> topMaximisedWindows();

class LookWatch {
public:
    static constexpr UINT_PTR kChangedTimer = 3;
    static constexpr UINT_PTR kPollTimer = 4;
    static constexpr UINT_PTR kUrgentTimer = 7;

    LookWatch() = default;
    ~LookWatch();
    LookWatch(const LookWatch&) = delete;
    LookWatch& operator=(const LookWatch&) = delete;

    void watch(HWND window, bool looks, bool maximised);
    void follow(std::vector<HWND> windows, bool matching);
    void urgentHandled();
    bool refresh();
    bool refreshMaximised();
    const LookConditions& conditions() const { return conditions_; }

private:
    bool update(LookConditions now);

    HWND window_{};
    bool looks_ = false;
    std::vector<HWINEVENTHOOK> hooks_;
    LookConditions conditions_;
};
