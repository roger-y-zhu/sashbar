#include "hook/blur.h"
#include "hook/protocol.h"

#include <d2d1_1.h>
#include <d2d1effects.h>
#include <windows.graphics.effects.interop.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Graphics.Effects.h>
#include <winrt/Windows.UI.Composition.h>
#include <winrt/Windows.UI.Xaml.Hosting.h>

#include <map>
#include <utility>
#include <vector>

using winrt::Windows::Foundation::IPropertyValue;
using winrt::Windows::Foundation::PropertyValue;
using winrt::Windows::Graphics::Effects::IGraphicsEffect;
using winrt::Windows::Graphics::Effects::IGraphicsEffectSource;
using winrt::Windows::UI::Color;
using winrt::Windows::UI::Composition::CompositionEffectSourceParameter;
using winrt::Windows::UI::Composition::Compositor;
using winrt::Windows::UI::Xaml::ElementTheme;
using winrt::Windows::UI::Xaml::FrameworkElement;
using winrt::Windows::UI::Xaml::Media::Brush;
using winrt::Windows::UI::Xaml::Media::SolidColorBrush;
using winrt::Windows::UI::Xaml::Media::XamlCompositionBrushBaseT;
namespace abi = ABI::Windows::Graphics::Effects;

namespace {

constexpr unsigned kDarkTint = 0x1C1C1C;
constexpr unsigned kLightTint = 0xEEEEEE;

struct Look {
    int blur = 0;
    Color colour{};
    bool operator==(const Look& other) const { return blur == other.blur && colour == other.colour; }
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

struct BlurBrush : XamlCompositionBrushBaseT<BlurBrush> {
    BlurBrush(const Compositor& owner, const Look& wanted) : compositor(owner), look(wanted) {
        FallbackColor(look.colour);
    }

    void OnConnected() try {
        if (CompositionBrush()) return;
        const IGraphicsEffectSource behind = CompositionEffectSourceParameter{L"backdrop"};
        const auto blur = winrt::make<Effect>(
            CLSID_D2D1GaussianBlur,
            std::vector<IPropertyValue>{single(static_cast<float>(look.blur)),
                                        unsignedValue(D2D1_GAUSSIANBLUR_OPTIMIZATION_BALANCED),
                                        unsignedValue(D2D1_BORDER_MODE_HARD)},
            std::vector<IGraphicsEffectSource>{behind});
        const IGraphicsEffectSource tint = CompositionEffectSourceParameter{L"tint"};
        const auto mixed = winrt::make<Effect>(
            CLSID_D2D1Composite, std::vector<IPropertyValue>{unsignedValue(D2D1_COMPOSITE_MODE_SOURCE_OVER)},
            std::vector<IGraphicsEffectSource>{blur.as<IGraphicsEffectSource>(), tint});
        const auto brush = compositor.CreateEffectFactory(mixed).CreateBrush();
        brush.SetSourceParameter(L"backdrop", compositor.CreateBackdropBrush());
        brush.SetSourceParameter(L"tint", compositor.CreateColorBrush(look.colour));
        CompositionBrush(brush);
    } catch (...) {
        showPlain();
    }

    void showPlain() try {
        CompositionBrush(compositor.CreateColorBrush(look.colour));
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

Color colourOf(unsigned rgb, uint8_t alpha) {
    return {alpha, static_cast<uint8_t>(rgb >> 16), static_cast<uint8_t>(rgb >> 8), static_cast<uint8_t>(rgb)};
}

}

Fill barFill(HWND bar, const FrameworkElement& root, const FrameworkElement& background, int seeThrough, int blur, int colour) try {
    if (!blur && colour == kKeepColour) {
        made().erase(bar);
        return {};
    }
    const unsigned themed = background.ActualTheme() == ElementTheme::Light ? kLightTint : kDarkTint;
    const unsigned rgb = colour == kKeepColour ? themed : static_cast<unsigned>(colour);
    const auto alpha = static_cast<uint8_t>(blur ? (100 - seeThrough) * 255 / 100 : 255);
    const Look look{blur, colourOf(rgb, alpha)};
    Made& entry = made()[bar];
    if (!entry.brush || !(entry.look == look)) {
        entry.brush = nullptr;
        if (blur) {
            const auto compositor =
                winrt::Windows::UI::Xaml::Hosting::ElementCompositionPreview::GetElementVisual(root).Compositor();
            entry.brush = winrt::make<BlurBrush>(compositor, look);
        } else {
            entry.brush = SolidColorBrush{look.colour};
        }
        entry.look = look;
    }
    return {entry.brush, blur > 0};
} catch (...) {
    return {};
}

void forgetFills() { made().clear(); }
