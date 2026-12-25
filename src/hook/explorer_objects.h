#pragma once
#include <windows.h>

#include <cstddef>
#include <vector>

#include "core/taskbar_layout.h"

inline const TaskbarLayout* layout = nullptr;

template <class T>
T& field(void* object, size_t offset) {
    return *reinterpret_cast<T*>(static_cast<std::byte*>(object) + offset);
}

inline const void* vtableOf(const void* object) {
    return *static_cast<const void* const*>(object);
}

struct CallerRegisters {
    ULONG_PTR rbx;
    ULONG_PTR rdi;
};

CallerRegisters registersOfCaller(int depth);
std::vector<HWND> secondaryBars();
void* taskbarSettingsOf(HWND taskList);
bool isInTaskbarModule(const void* address);
HWND taskListOf(HWND bar);
void* objectOf(HWND window);
bool writePointer(void** slot, void* value);
