#pragma once
#include <array>

using Numbers = std::array<double, 4>;

struct Tween {
    Numbers from{};
    Numbers to{};
    Numbers now{};
    double start = 0;
    double length = 0;
    bool running = false;

    void reset(const Numbers& at) {
        from = to = now = at;
        running = false;
    }

    void aim(const Numbers& target, double time, double lasting) {
        if (running && lasting > 0 && target == to) return;
        from = now;
        to = target;
        start = time;
        length = lasting;
        running = lasting > 0 && now != target;
        if (!running) now = target;
    }

    void step(double time) {
        if (!running) return;
        const double passed = (time - start) / length;
        if (passed >= 1) {
            now = to;
            running = false;
            return;
        }
        const double left = 1 - (passed > 0 ? passed : 0);
        const double eased = 1 - left * left * left;
        for (size_t i = 0; i < now.size(); ++i) now[i] = from[i] + (to[i] - from[i]) * eased;
    }
};
