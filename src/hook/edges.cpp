#include "hook/edges.h"

#include <inspectable.h>
#include <winrt/Windows.Foundation.h>

#include <atomic>
#include <optional>
#include <utility>
#include <vector>

#include "hook/explorer_objects.h"
#include "hook/protocol.h"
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

class ValueItem final : public SettingItemAbi {
public:
    ValueItem(SettingItemAbi* original, int number, bool boolean)
        : original(original), number(number), boolean(boolean) {}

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
        *value = winrt::detach_abi(boolean ? winrt::box_value(number.load() != 0) : winrt::box_value(number.load()));
        return S_OK;
    } catch (...) {
        return winrt::to_hresult();
    }
    HRESULT STDMETHODCALLTYPE SetValue(HSTRING name, void* value) override { return original->SetValue(name, value); }

    SettingItemAbi* const original;
    std::atomic<int> number;
    const bool boolean;

private:
    ~ValueItem() = default;
    std::atomic<ULONG> references_ = 1;
};

const void* valueItemVtable = nullptr;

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

bool setValue(void* settings, size_t offset, std::optional<int> wanted, bool boolean = false) {
    auto& slot = field<SettingItemAbi*>(settings, offset);
    if (!slot) return false;
    if (valueItemVtable && vtableOf(slot) == valueItemVtable) {
        auto* const item = static_cast<ValueItem*>(slot);
        if (wanted) return item->number.exchange(*wanted) != *wanted;
        item->original->AddRef();
        slot = item->original;
        item->Release();
        return true;
    }
    if (!wanted) return false;
    slot = new ValueItem(slot, *wanted, boolean);
    valueItemVtable = vtableOf(slot);
    return true;
}

}

void overrideBarSettings(HWND mainBar, std::span<const BarEdge> edges, std::span<const BarAlignment> alignments,
                         std::span<const BarHidden> hidden) {
    std::vector<RegistryOverride> reads;
    for (const auto& [bar, edge] : edges) {
        if (!taskbarSettingsOf(taskListOf(bar))) continue;
        reads.push_back({static_cast<ULONG_PTR>(GetWindowLongPtrW(bar, 0)), static_cast<DWORD>(edge)});
    }
    if (!overrideRegistryReads(L"TaskbarLocation", kTrayLoadDepth, std::move(reads))) edges = {};

    std::vector<HWND> bars = secondaryBars();
    bars.push_back(mainBar);
    std::vector<HWND> changed;
    for (const HWND bar : bars) {
        std::optional<int> edge;
        for (const auto& candidate : edges) {
            if (candidate.bar == bar) edge = candidate.edge;
        }
        std::optional<int> alignment;
        for (const auto& candidate : alignments) {
            if (candidate.bar == bar) alignment = candidate.alignment;
        }
        BarHidden buttons{};
        for (const auto& candidate : hidden) {
            if (candidate.bar == bar) buttons = candidate;
        }
        const auto wanted = [&](int flag, int on) -> std::optional<int> {
            if (buttons.hidden & flag) return 0;
            if (buttons.shown & flag) return on;
            return std::nullopt;
        };
        void* const settings = taskbarSettingsOf(taskListOf(bar));
        if (!settings) continue;
        bool moved = setValue(settings, layout->settingsLocationItem, edge);
        moved |= setValue(settings, layout->settingsAlignmentItem, alignment);
        moved |= setValue(settings, layout->settingsSearchItem, wanted(kHideSearch, buttons.searchMode));
        moved |= setValue(settings, layout->settingsTaskViewItem, wanted(kHideTaskView, 1), true);
        moved |= setValue(settings, layout->settingsWidgetsItem, wanted(kHideWidgets, 1), true);
        if (moved) changed.push_back(bar);
    }
    for (const HWND changedBar : changed) reloadSettings(changedBar);
}

void reloadSettings(HWND bar) {
    const HWND taskList = taskListOf(bar);
    void* const settings = taskbarSettingsOf(taskList);
    if (const HWND band = GetParent(taskList)) SendMessageW(band, WM_SETTINGCHANGE, 0, 0);
    if (settings) raiseChanged(settings);
}
