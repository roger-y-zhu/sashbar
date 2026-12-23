#include "hook/edges.h"

#include <inspectable.h>
#include <winrt/Windows.Foundation.h>

#include <atomic>
#include <cstddef>
#include <cstring>
#include <vector>

namespace {

constexpr size_t kTaskListModel = 0x230;
constexpr size_t kModelSettings = 0x48;
constexpr size_t kSettingsLocationItem = 0x188 - 0x10;
constexpr size_t kSettingsChangedEvents[] = {0x98 - 0x10, 0xB0 - 0x10};

struct TrayEdge {
    ULONG_PTR tray;
    DWORD edge;
};

std::vector<TrayEdge> trayEdges;
DWORD taskbarThread = 0;
void** registryImport = nullptr;
decltype(&RegGetValueW) realRegGetValue = nullptr;

template <class T>
T& field(void* object, size_t offset) {
    return *reinterpret_cast<T*>(static_cast<std::byte*>(object) + offset);
}

struct SettingItemAbi : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE unused6() = 0;
    virtual HRESULT STDMETHODCALLTYPE unused7() = 0;
    virtual HRESULT STDMETHODCALLTYPE unused8() = 0;
    virtual HRESULT STDMETHODCALLTYPE unused9() = 0;
    virtual HRESULT STDMETHODCALLTYPE unused10() = 0;
    virtual HRESULT STDMETHODCALLTYPE unused11() = 0;
    virtual HRESULT STDMETHODCALLTYPE unused12() = 0;
    virtual HRESULT STDMETHODCALLTYPE GetValue(HSTRING name, void** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetValue(HSTRING name, void* value) = 0;
};

class LocationItem final : public SettingItemAbi {
public:
    LocationItem(SettingItemAbi* original, int edge) : original(original), edge(edge) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** result) override {
        return original->QueryInterface(id, result);
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++references_; }
    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG left = --references_;
        if (left == 0) {
            original->Release();
            delete this;
        }
        return left;
    }
    HRESULT STDMETHODCALLTYPE GetIids(ULONG* count, IID** ids) override { return original->GetIids(count, ids); }
    HRESULT STDMETHODCALLTYPE GetRuntimeClassName(HSTRING* name) override {
        return original->GetRuntimeClassName(name);
    }
    HRESULT STDMETHODCALLTYPE GetTrustLevel(TrustLevel* level) override { return original->GetTrustLevel(level); }
    HRESULT STDMETHODCALLTYPE unused6() override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE unused7() override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE unused8() override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE unused9() override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE unused10() override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE unused11() override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE unused12() override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetValue(HSTRING, void** value) override try {
        *value = winrt::detach_abi(winrt::box_value(edge.load()));
        return S_OK;
    } catch (...) {
        return winrt::to_hresult();
    }
    HRESULT STDMETHODCALLTYPE SetValue(HSTRING name, void* value) override { return original->SetValue(name, value); }

    SettingItemAbi* const original;
    std::atomic<int> edge;

private:
    ~LocationItem() = default;
    std::atomic<ULONG> references_ = 1;
};

const void* vtableOf(const void* object) {
    return *static_cast<const void* const*>(object);
}

const void* locationItemVtable = nullptr;

bool isInTaskbarModule(const void* address) {
    HMODULE module = nullptr;
    return GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                              static_cast<LPCWSTR>(address), &module) &&
           module == GetModuleHandleW(L"taskbar.dll");
}

HWND descendantOfClass(HWND parent, const wchar_t* className) {
    struct Search {
        const wchar_t* className;
        HWND found;
    } search{className, nullptr};
    EnumChildWindows(
        parent,
        [](HWND child, LPARAM param) -> BOOL {
            auto& current = *reinterpret_cast<Search*>(param);
            wchar_t name[64]{};
            GetClassNameW(child, name, ARRAYSIZE(name));
            if (wcscmp(name, current.className) == 0) current.found = child;
            return !current.found;
        },
        reinterpret_cast<LPARAM>(&search));
    return search.found;
}

void* settingsOf(HWND taskList) {
    void* const window = taskList ? reinterpret_cast<void*>(GetWindowLongPtrW(taskList, 0)) : nullptr;
    if (!window || !isInTaskbarModule(vtableOf(window))) return nullptr;
    void* const model = field<void*>(window, kTaskListModel);
    if (!model || !isInTaskbarModule(vtableOf(model))) return nullptr;
    void* const settings = field<void*>(model, kModelSettings);
    return settings && isInTaskbarModule(vtableOf(settings)) ? settings : nullptr;
}

void raiseChanged(void* settings) {
    struct Delegates {
        std::atomic<LONG> references;
        ULONG count;
        IUnknown* items[1];
    };
    using Invoke = HRESULT(STDMETHODCALLTYPE*)(void*, void*, void*);
    for (const size_t offset : kSettingsChangedEvents) {
        std::vector<winrt::com_ptr<IUnknown>> targets;
        if (const auto* delegates = field<Delegates*>(settings, offset)) {
            for (ULONG i = 0; i < delegates->count; ++i) targets.emplace_back().copy_from(delegates->items[i]);
        }
        for (const auto& target : targets) {
            (*reinterpret_cast<Invoke* const*>(target.get()))[3](target.get(), settings, nullptr);
        }
    }
}

bool setDrawnEdge(void* settings, const BarEdge* wanted) {
    auto& slot = field<SettingItemAbi*>(settings, kSettingsLocationItem);
    if (!slot) return false;
    if (locationItemVtable && vtableOf(slot) == locationItemVtable) {
        auto* const item = static_cast<LocationItem*>(slot);
        if (wanted) return item->edge.exchange(wanted->edge) != wanted->edge;
        item->original->AddRef();
        slot = item->original;
        item->Release();
        return true;
    }
    if (!wanted) return false;
    slot = new LocationItem(slot, wanted->edge);
    locationItemVtable = vtableOf(slot);
    return true;
}

__declspec(noinline) ULONG_PTR callersRbx() {
    CONTEXT context{};
    RtlCaptureContext(&context);
    for (int frame = 0; frame < 2; ++frame) {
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
    if (GetCurrentThreadId() == taskbarThread && !trayEdges.empty() && value && data && size &&
        *size == sizeof(DWORD) && wcscmp(value, L"TaskbarLocation") == 0) {
        const ULONG_PTR tray = callersRbx();
        for (const auto& candidate : trayEdges) {
            if (candidate.tray != tray) continue;
            *static_cast<DWORD*>(data) = candidate.edge;
            if (type) *type = REG_DWORD;
            return ERROR_SUCCESS;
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

bool writeImport(void* target) {
    DWORD protection = 0;
    if (!VirtualProtect(registryImport, sizeof(void*), PAGE_READWRITE, &protection)) return false;
    InterlockedExchangePointer(registryImport, target);
    VirtualProtect(registryImport, sizeof(void*), protection, &protection);
    return true;
}

bool redirectRegistryReads() {
    if (registryImport) return true;
    registryImport = findImport(GetModuleHandleW(L"taskbar.dll"), "RegGetValueW");
    if (!registryImport) return false;
    realRegGetValue = reinterpret_cast<decltype(&RegGetValueW)>(*registryImport);
    if (writeImport(reinterpret_cast<void*>(&regGetValue))) return true;
    registryImport = nullptr;
    return false;
}

void restoreRegistryReads() {
    if (registryImport && *registryImport == reinterpret_cast<void*>(&regGetValue) &&
        writeImport(reinterpret_cast<void*>(realRegGetValue))) {
        registryImport = nullptr;
    }
}

}

void overrideEdges(std::span<const BarEdge> edges) {
    taskbarThread = GetCurrentThreadId();
    trayEdges.clear();
    if (!edges.empty() && !redirectRegistryReads()) edges = {};

    struct ChangedBar {
        HWND band;
        void* settings;
    };
    std::vector<ChangedBar> changed;
    HWND bar = nullptr;
    while ((bar = FindWindowExW(nullptr, bar, L"Shell_SecondaryTrayWnd", nullptr)) != nullptr) {
        if (GetWindowThreadProcessId(bar, nullptr) != taskbarThread) continue;
        const BarEdge* wanted = nullptr;
        for (const auto& candidate : edges) {
            if (candidate.bar == bar) wanted = &candidate;
        }
        const HWND taskList = descendantOfClass(bar, L"MSTaskListWClass");
        void* const settings = settingsOf(taskList);
        if (!settings) continue;
        if (setDrawnEdge(settings, wanted)) changed.push_back({GetParent(taskList), settings});
        if (wanted) trayEdges.push_back({static_cast<ULONG_PTR>(GetWindowLongPtrW(bar, 0)), static_cast<DWORD>(wanted->edge)});
    }
    if (trayEdges.empty()) restoreRegistryReads();
    for (const auto& [band, settings] : changed) {
        SendMessageW(band, WM_SETTINGCHANGE, 0, 0);
        raiseChanged(settings);
    }
}
