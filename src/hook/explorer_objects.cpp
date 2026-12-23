#include "hook/explorer_objects.h"

#include <cwchar>

bool isInTaskbarModule(const void* address) {
    HMODULE module = nullptr;
    return GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                              static_cast<LPCWSTR>(address), &module) &&
           module == GetModuleHandleW(L"taskbar.dll");
}

HWND taskListOf(HWND bar) {
    HWND found = nullptr;
    EnumChildWindows(
        bar,
        [](HWND child, LPARAM result) -> BOOL {
            wchar_t name[64]{};
            GetClassNameW(child, name, ARRAYSIZE(name));
            if (wcscmp(name, L"MSTaskListWClass") != 0) return TRUE;
            *reinterpret_cast<HWND*>(result) = child;
            return FALSE;
        },
        reinterpret_cast<LPARAM>(&found));
    return found;
}

void* objectOf(HWND window) {
    void* const object = window ? reinterpret_cast<void*>(GetWindowLongPtrW(window, 0)) : nullptr;
    return object && isInTaskbarModule(vtableOf(object)) ? object : nullptr;
}

bool writePointer(void** slot, void* value) {
    DWORD protection = 0;
    if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &protection)) return false;
    InterlockedExchangePointer(slot, value);
    VirtualProtect(slot, sizeof(void*), protection, &protection);
    return true;
}
