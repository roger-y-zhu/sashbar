#pragma once
#include <windows.h>

#include <map>
#include <string>
#include <vector>

#include "core/shared_state.h"

class Reservations {
public:
    Reservations() = default;
    ~Reservations() { clear(); }
    Reservations(const Reservations&) = delete;
    Reservations& operator=(const Reservations&) = delete;

    void set(const std::vector<Strip>& strips);
    void clear() { set({}); }

private:
    struct Held {
        HWND window{};
        Strip strip;
    };

    std::map<std::wstring, Held> held_;
};
