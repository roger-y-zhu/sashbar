#include "hook/edges.h"

#include <inspectable.h>
#include <winrt/Windows.Foundation.h>

#include <atomic>
#include <utility>
#include <vector>

#include "hook/explorer_objects.h"
#include "hook/registry.h"

namespace {

constexpr int kTrayLoadDepth = 1;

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

const void* locationItemVtable = nullptr;

void* settingsOf(HWND taskList) {
    void* const window = objectOf(taskList);
    if (!window) return nullptr;
    void* const model = field<void*>(window, layout->taskListModel);
    if (!model || !isInTaskbarModule(vtableOf(model))) return nullptr;
    void* const settings = field<void*>(model, layout->modelSettings);
    return settings && isInTaskbarModule(vtableOf(settings)) ? settings : nullptr;
}

void raiseChanged(void* settings) {
    struct Delegates {
        std::atomic<LONG> references;
        ULONG count;
        IUnknown* items[1];
    };
    using Invoke = HRESULT(STDMETHODCALLTYPE*)(void*, void*, void*);
    for (const size_t offset : layout->settingsChangedEvents) {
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
    auto& slot = field<SettingItemAbi*>(settings, layout->settingsLocationItem);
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

}

void overrideEdges(std::span<const BarEdge> edges) {
    std::vector<RegistryOverride> reads;
    for (const auto& [bar, edge] : edges) {
        if (!settingsOf(taskListOf(bar))) continue;
        reads.push_back({static_cast<ULONG_PTR>(GetWindowLongPtrW(bar, 0)), static_cast<DWORD>(edge)});
    }
    if (!overrideRegistryReads(L"TaskbarLocation", kTrayLoadDepth, std::move(reads))) edges = {};

    std::vector<HWND> changed;
    HWND bar = nullptr;
    while ((bar = FindWindowExW(nullptr, bar, L"Shell_SecondaryTrayWnd", nullptr)) != nullptr) {
        if (GetWindowThreadProcessId(bar, nullptr) != GetCurrentThreadId()) continue;
        const BarEdge* wanted = nullptr;
        for (const auto& candidate : edges) {
            if (candidate.bar == bar) wanted = &candidate;
        }
        void* const settings = settingsOf(taskListOf(bar));
        if (settings && setDrawnEdge(settings, wanted)) changed.push_back(bar);
    }
    for (const HWND changedBar : changed) reloadSettings(changedBar);
}

void reloadSettings(HWND bar) {
    const HWND taskList = taskListOf(bar);
    void* const settings = settingsOf(taskList);
    if (const HWND band = GetParent(taskList)) SendMessageW(band, WM_SETTINGCHANGE, 0, 0);
    if (settings) raiseChanged(settings);
}
