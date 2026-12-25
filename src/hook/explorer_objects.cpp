#include "hook/explorer_objects.h"

#include <cwchar>

__declspec(noinline) CallerRegisters registersOfCaller(int depth) {
    CONTEXT context{};
    RtlCaptureContext(&context);
    for (int frame = 0; frame <= depth; ++frame) {
        DWORD64 imageBase = 0;
        const auto function = RtlLookupFunctionEntry(context.Rip, &imageBase, nullptr);
        if (!function) return {};
        void* handlerData = nullptr;
        DWORD64 establisherFrame = 0;
        RtlVirtualUnwind(UNW_FLAG_NHANDLER, imageBase, context.Rip, function, &context, &handlerData,
                         &establisherFrame, nullptr);
    }
    return {context.Rbx, context.Rdi};
}

std::vector<HWND> secondaryBars() {
    std::vector<HWND> bars;
    HWND bar = nullptr;
    while ((bar = FindWindowExW(nullptr, bar, L"Shell_SecondaryTrayWnd", nullptr)) != nullptr) {
        if (GetWindowThreadProcessId(bar, nullptr) == GetCurrentThreadId()) bars.push_back(bar);
    }
    return bars;
}

void* taskbarSettingsOf(HWND taskList) {
    void* const window = objectOf(taskList);
    if (!window) return nullptr;
    void* const model = field<void*>(window, layout->taskListModel);
    if (!model || !isInTaskbarModule(vtableOf(model))) return nullptr;
    void* const settings = field<void*>(model, layout->modelSettings);
    return settings && isInTaskbarModule(vtableOf(settings)) ? settings : nullptr;
}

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
