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
using winrt::Windows::UI::Composition::CompositionColorBrush;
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
    BlurBrush(const Compositor& owner, int amount, const Color& wanted) : compositor(owner), blurred(amount), colour(wanted) {
        FallbackColor(colour);
    }

    void paint(const Color& wanted) try {
        colour = wanted;
        FallbackColor(colour);
        if (tint) tint.Color(colour);
    } catch (...) {
    }

    void OnConnected() try {
        if (CompositionBrush()) return;
        const IGraphicsEffectSource behind = CompositionEffectSourceParameter{L"backdrop"};
        const auto blur = winrt::make<Effect>(
            CLSID_D2D1GaussianBlur,
            std::vector<IPropertyValue>{single(static_cast<float>(blurred)),
                                        unsignedValue(D2D1_GAUSSIANBLUR_OPTIMIZATION_BALANCED),
                                        unsignedValue(D2D1_BORDER_MODE_HARD)},
            std::vector<IGraphicsEffectSource>{behind});
        const IGraphicsEffectSource over = CompositionEffectSourceParameter{L"tint"};
        const auto mixed = winrt::make<Effect>(
            CLSID_D2D1Composite, std::vector<IPropertyValue>{unsignedValue(D2D1_COMPOSITE_MODE_SOURCE_OVER)},
            std::vector<IGraphicsEffectSource>{blur.as<IGraphicsEffectSource>(), over});
        const auto brush = compositor.CreateEffectFactory(mixed).CreateBrush();
        brush.SetSourceParameter(L"backdrop", compositor.CreateBackdropBrush());
        tint = compositor.CreateColorBrush(colour);
        brush.SetSourceParameter(L"tint", tint);
        CompositionBrush(brush);
    } catch (...) {
        showPlain();
    }

    void showPlain() try {
        tint = compositor.CreateColorBrush(colour);
        CompositionBrush(tint);
    } catch (...) {
    }

    void OnDisconnected() try {
        if (const auto brush = CompositionBrush()) {
            CompositionBrush(nullptr);
            tint = nullptr;
            brush.Close();
        }
    } catch (...) {
    }

    Compositor compositor;
    int blurred;
    Color colour;
    CompositionColorBrush tint{nullptr};
};

struct Made {
    int blur = 0;
    Brush brush{nullptr};
    std::function<void(Color)> paint;
};

std::map<HWND, Made>& made() {
    static auto& only = *new std::map<HWND, Made>;
    return only;
}

Color colourOf(unsigned rgb, uint8_t alpha) {
    return {alpha, static_cast<uint8_t>(rgb >> 16), static_cast<uint8_t>(rgb >> 8), static_cast<uint8_t>(rgb)};
}

}

Color themeColour(const FrameworkElement& element) {
    return colourOf(element.ActualTheme() == ElementTheme::Light ? kLightTint : kDarkTint, 255);
}

Fill barFill(HWND bar, const FrameworkElement& root, const FrameworkElement& background, int seeThrough, int blur, int colour) try {
    if (!blur && colour == kKeepColour) {
        made().erase(bar);
        return {};
    }
    const auto alpha = static_cast<uint8_t>(blur ? (100 - seeThrough) * 255 / 100 : 255);
    Color wanted = colour == kKeepColour ? themeColour(background) : colourOf(static_cast<unsigned>(colour), 255);
    wanted.A = alpha;
    Made& entry = made()[bar];
    if (!entry.brush || (blur && entry.blur != blur)) {
        entry.brush = nullptr;
        if (blur) {
            const auto compositor =
                winrt::Windows::UI::Xaml::Hosting::ElementCompositionPreview::GetElementVisual(root).Compositor();
            const auto blurred = winrt::make_self<BlurBrush>(compositor, blur, wanted);
            entry.paint = [blurred](Color next) { blurred->paint(next); };
            entry.brush = blurred.as<Brush>();
        } else {
            const SolidColorBrush solid{wanted};
            entry.paint = [solid](Color next) { solid.Color(next); };
            entry.brush = solid;
        }
        entry.blur = blur;
    }
    return {entry.brush, blur > 0, wanted, entry.paint};
} catch (...) {
    return {};
}

void forgetFills() { made().clear(); }
