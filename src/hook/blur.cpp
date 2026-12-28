#include "hook/blur.h"

#include <d2d1_1.h>
#include <d2d1effects.h>
#include <windows.graphics.effects.interop.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Graphics.Effects.h>
#include <winrt/Windows.UI.Composition.h>
#include <winrt/Windows.UI.Xaml.Hosting.h>

#include <algorithm>
#include <map>
#include <utility>
#include <vector>

using winrt::Windows::Foundation::IPropertyValue;
using winrt::Windows::Foundation::PropertyValue;
using winrt::Windows::Graphics::Effects::IGraphicsEffect;
using winrt::Windows::Graphics::Effects::IGraphicsEffectSource;
using winrt::Windows::UI::Color;
using winrt::Windows::UI::Composition::CompositionBackdropBrush;
using winrt::Windows::UI::Composition::CompositionEffectSourceParameter;
using winrt::Windows::UI::Composition::Compositor;
using winrt::Windows::UI::Xaml::FrameworkElement;
using winrt::Windows::UI::Xaml::Media::AcrylicBackgroundSource;
using winrt::Windows::UI::Xaml::Media::AcrylicBrush;
using winrt::Windows::UI::Xaml::Media::Brush;
using winrt::Windows::UI::Xaml::Media::XamlCompositionBrushBaseT;
namespace abi = ABI::Windows::Graphics::Effects;

namespace {

constexpr DWORD kAcrylic = 1;
constexpr DWORD kBackdrop = 2;
constexpr DWORD kHostBackdrop = 3;
constexpr DWORD kMaxAmount = 100;
constexpr Color kFailed{255, 255, 0, 0};

struct Look {
    DWORD mode = 0;
    DWORD amount = 0;
    DWORD tint = 0;
    bool operator==(const Look&) const = default;
};

struct Effect : winrt::implements<Effect, IGraphicsEffect, IGraphicsEffectSource, abi::IGraphicsEffectD2D1Interop> {
    Effect(const GUID& effect, std::vector<IPropertyValue> values, std::vector<IGraphicsEffectSource> inputs)
        : id(effect), properties(std::move(values)), sources(std::move(inputs)) {}

    winrt::hstring Name() const { return name; }
    void Name(const winrt::hstring& value) { name = value; }

    HRESULT STDMETHODCALLTYPE GetEffectId(GUID* effect) noexcept override {
        *effect = id;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetNamedPropertyMapping(LPCWSTR, UINT*, abi::GRAPHICS_EFFECT_PROPERTY_MAPPING*) noexcept override {
        return E_INVALIDARG;
    }
    HRESULT STDMETHODCALLTYPE GetPropertyCount(UINT* count) noexcept override {
        *count = static_cast<UINT>(properties.size());
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetProperty(UINT index, ABI::Windows::Foundation::IPropertyValue** value) noexcept override {
        if (index >= properties.size()) return E_BOUNDS;
        IPropertyValue copy = properties[index];
        *value = static_cast<ABI::Windows::Foundation::IPropertyValue*>(winrt::detach_abi(copy));
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetSource(UINT index, abi::IGraphicsEffectSource** source) noexcept override {
        if (index >= sources.size()) return E_BOUNDS;
        IGraphicsEffectSource copy = sources[index];
        *source = static_cast<abi::IGraphicsEffectSource*>(winrt::detach_abi(copy));
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetSourceCount(UINT* count) noexcept override {
        *count = static_cast<UINT>(sources.size());
        return S_OK;
    }

    GUID id;
    std::vector<IPropertyValue> properties;
    std::vector<IGraphicsEffectSource> sources;
    winrt::hstring name;
};

IPropertyValue single(float value) { return PropertyValue::CreateSingle(value).as<IPropertyValue>(); }
IPropertyValue unsignedValue(uint32_t value) { return PropertyValue::CreateUInt32(value).as<IPropertyValue>(); }

Color colourOf(DWORD argb) {
    return {static_cast<uint8_t>(argb >> 24), static_cast<uint8_t>(argb >> 16), static_cast<uint8_t>(argb >> 8),
            static_cast<uint8_t>(argb)};
}

struct BlurBrush : XamlCompositionBrushBaseT<BlurBrush> {
    BlurBrush(const Compositor& owner, const Look& wanted) : compositor(owner), look(wanted) {
        FallbackColor(kFailed);
    }

    void OnConnected() try {
        if (CompositionBrush()) return;
        const IGraphicsEffectSource behind = CompositionEffectSourceParameter{L"backdrop"};
        const auto blur = winrt::make<Effect>(
            CLSID_D2D1GaussianBlur,
            std::vector<IPropertyValue>{single(static_cast<float>(look.amount)),
                                        unsignedValue(D2D1_GAUSSIANBLUR_OPTIMIZATION_BALANCED),
                                        unsignedValue(D2D1_BORDER_MODE_HARD)},
            std::vector<IGraphicsEffectSource>{behind});
        const IGraphicsEffectSource tint = CompositionEffectSourceParameter{L"tint"};
        const auto mixed = winrt::make<Effect>(
            CLSID_D2D1Composite, std::vector<IPropertyValue>{unsignedValue(D2D1_COMPOSITE_MODE_SOURCE_OVER)},
            std::vector<IGraphicsEffectSource>{blur.as<IGraphicsEffectSource>(), tint});
        const auto brush = compositor.CreateEffectFactory(mixed).CreateBrush();
        const CompositionBackdropBrush backdrop =
            look.mode == kHostBackdrop ? compositor.CreateHostBackdropBrush() : compositor.CreateBackdropBrush();
        brush.SetSourceParameter(L"backdrop", backdrop);
        brush.SetSourceParameter(L"tint", compositor.CreateColorBrush(colourOf(look.tint)));
        CompositionBrush(brush);
    } catch (...) {
        ShowFailure();
    }

    void ShowFailure() try {
        CompositionBrush(compositor.CreateColorBrush(kFailed));
    } catch (...) {
    }

    void OnDisconnected() try {
        if (const auto brush = CompositionBrush()) {
            CompositionBrush(nullptr);
            brush.Close();
        }
    } catch (...) {
    }

    Compositor compositor;
    Look look;
};

struct Made {
    Look look;
    Brush brush{nullptr};
};

std::map<HWND, Made>& made() {
    static auto& only = *new std::map<HWND, Made>;
    return only;
}

DWORD testValue(const wchar_t* name) {
    DWORD value = 0;
    DWORD size = sizeof(value);
    const LSTATUS read =
        RegGetValueW(HKEY_CURRENT_USER, L"Software\\SashbarBlurTest", name, RRF_RT_REG_DWORD, nullptr, &value, &size);
    return read == ERROR_SUCCESS ? value : 0;
}

Brush failedFill() try {
    struct Kept {
        Brush brush{winrt::Windows::UI::Xaml::Media::SolidColorBrush{kFailed}};
    };
    static const Kept& red = *new Kept;
    return red.brush;
} catch (...) {
    return nullptr;
}

}

Brush testFill(HWND bar, const FrameworkElement& root) try {
    const Look look{testValue(L"Mode"), std::min(testValue(L"Amount"), kMaxAmount), testValue(L"Tint")};
    if (look.mode < kAcrylic || look.mode > kHostBackdrop) return nullptr;
    Made& entry = made()[bar];
    if (entry.brush && entry.look == look) return entry.brush;
    entry.brush = nullptr;
    if (look.mode == kAcrylic) {
        AcrylicBrush acrylic;
        const Color tint = colourOf(look.tint);
        acrylic.BackgroundSource(AcrylicBackgroundSource::HostBackdrop);
        acrylic.TintColor({255, tint.R, tint.G, tint.B});
        acrylic.TintOpacity(tint.A / 255.0);
        acrylic.FallbackColor(kFailed);
        entry.brush = acrylic;
    } else {
        const auto compositor =
            winrt::Windows::UI::Xaml::Hosting::ElementCompositionPreview::GetElementVisual(root).Compositor();
        entry.brush = winrt::make<BlurBrush>(compositor, look);
    }
    entry.look = look;
    return entry.brush;
} catch (...) {
    return failedFill();
}

void forgetTestFills() { made().clear(); }
