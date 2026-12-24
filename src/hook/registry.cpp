#include "hook/registry.h"

#include <algorithm>
#include <cstring>
#include <cwchar>
#include <utility>

#include "hook/explorer_objects.h"

namespace {

struct ValueOverrides {
    const wchar_t* value;
    int callerDepth;
    std::vector<RegistryOverride> overrides;
};

std::vector<ValueOverrides> active;
DWORD taskbarThread = 0;
void** registryImport = nullptr;
decltype(&RegGetValueW) realRegGetValue = nullptr;

__declspec(noinline) ULONG_PTR rbxOfCaller(int depth) {
    CONTEXT context{};
    RtlCaptureContext(&context);
    for (int frame = 0; frame <= depth; ++frame) {
        DWORD64 imageBase = 0;
        const auto function = RtlLookupFunctionEntry(context.Rip, &imageBase, nullptr);
        if (!function) return 0;
        void* handlerData = nullptr;
        DWORD64 establisherFrame = 0;
        RtlVirtualUnwind(UNW_FLAG_NHANDLER, imageBase, context.Rip, function, &context, &handlerData,
                         &establisherFrame, nullptr);
    }
    return context.Rbx;
}

LSTATUS WINAPI regGetValue(HKEY key, LPCWSTR subKey, LPCWSTR value, DWORD flags, LPDWORD type, PVOID data,
                           LPDWORD size) {
    if (GetCurrentThreadId() == taskbarThread && value && data && size && *size == sizeof(DWORD)) {
        for (const auto& entry : active) {
            if (wcscmp(value, entry.value) != 0) continue;
            const ULONG_PTR caller = rbxOfCaller(entry.callerDepth);
            for (const auto& candidate : entry.overrides) {
                if (candidate.callersRbx != caller) continue;
                *static_cast<DWORD*>(data) = candidate.data;
                if (type) *type = REG_DWORD;
                return ERROR_SUCCESS;
            }
        }
    }
    return realRegGetValue(key, subKey, value, flags, type, data, size);
}

void** findImport(HMODULE module, const char* name) {
    auto* const base = reinterpret_cast<BYTE*>(module);
    const auto* const headers =
        reinterpret_cast<IMAGE_NT_HEADERS*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
    const auto& directory = headers->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!directory.VirtualAddress) return nullptr;
    for (auto* library = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + directory.VirtualAddress); library->Name;
         ++library) {
        const auto* names = reinterpret_cast<IMAGE_THUNK_DATA*>(base + library->OriginalFirstThunk);
        auto* addresses = reinterpret_cast<IMAGE_THUNK_DATA*>(base + library->FirstThunk);
        for (; names->u1.AddressOfData; ++names, ++addresses) {
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) continue;
            const auto* import = reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + names->u1.AddressOfData);
            if (strcmp(import->Name, name) == 0) return reinterpret_cast<void**>(&addresses->u1.Function);
        }
    }
    return nullptr;
}

bool redirectRegistryReads() {
    if (registryImport) return true;
    registryImport = findImport(GetModuleHandleW(L"taskbar.dll"), "RegGetValueW");
    if (!registryImport) return false;
    realRegGetValue = reinterpret_cast<decltype(&RegGetValueW)>(*registryImport);
    if (writePointer(registryImport, reinterpret_cast<void*>(&regGetValue))) return true;
    registryImport = nullptr;
    return false;
}

void restoreRegistryReads() {
    if (registryImport && *registryImport == reinterpret_cast<void*>(&regGetValue) &&
        writePointer(registryImport, reinterpret_cast<void*>(realRegGetValue))) {
        registryImport = nullptr;
    }
}

}

bool overrideRegistryReads(const wchar_t* value, int callerDepth, std::vector<RegistryOverride> overrides) {
    taskbarThread = GetCurrentThreadId();
    std::erase_if(active, [value](const auto& entry) { return wcscmp(entry.value, value) == 0; });
    if (!overrides.empty()) {
        if (!redirectRegistryReads()) return false;
        active.push_back({value, callerDepth, std::move(overrides)});
    }
    if (active.empty()) restoreRegistryReads();
    return true;
}
