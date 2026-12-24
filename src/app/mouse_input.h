#pragma once
#include <memory>

#include "core/mouse_shortcuts.h"

class MouseInput {
public:
    MouseInput();
    ~MouseInput();
    MouseInput(const MouseInput&) = delete;
    MouseInput& operator=(const MouseInput&) = delete;

    void set(const MouseShortcuts& shortcuts);

private:
    class Session;
    std::unique_ptr<Session> session_;
    MouseShortcuts shortcuts_;
};

void printTaskbarElements();
