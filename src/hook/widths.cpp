#include "hook/widths.h"

#include <unknwn.h>
#undef GetCurrentTime
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.UI.Xaml.h>
#include <winrt/Windows.UI.Xaml.Media.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>
#include <vector>

#include "hook/explorer_objects.h"
#include "hook/frame.h"

using winrt::Windows::UI::Xaml::DependencyObject;
using winrt::Windows::UI::Xaml::DependencyProperty;
using winrt::Windows::UI::Xaml::FrameworkElement;

namespace {

constexpr size_t kSiteSearchSize = 0x100;

struct Frame {
    winrt::weak_ref<FrameworkElement> element;
    DependencyProperty property;
    double wanted;
    double fromWindows;
    HWND horizontalOnly;
    int64_t token;
    winrt::event_token resized;
};

std::vector<std::shared_ptr<Frame>>& frames() {
    static auto& all = *new std::vector<std::shared_ptr<Frame>>;
    return all;
}

void* siteOf(void* band) {
    auto* const module = reinterpret_cast<std::byte*>(GetModuleHandleW(L"taskbar.dll"));
    for (size_t offset = 0; offset < kSiteSearchSize; offset += sizeof(void*)) {
        for (const size_t vtable : layout->siteVtables) {
            if (field<void*>(band, offset) == module + vtable) return &field<void*>(band, offset);
        }
    }
    return nullptr;
}

}

FrameworkElement frameOf(HWND bar) {
    void* const band = objectOf(GetParent(taskListOf(bar)));
    void* const site = band ? siteOf(band) : nullptr;
    if (!site) return nullptr;
    using GetTaskbarHost = void* (*)(void*, std::shared_ptr<void>*);
    std::shared_ptr<void> host;
    (*static_cast<GetTaskbarHost* const*>(site))[layout->getTaskbarHostSlot / sizeof(void*)](site, &host);
    if (!host) return nullptr;
    winrt::com_ptr<IUnknown> element;
    element.copy_from(field<IUnknown*>(host.get(), layout->hostFrame));
    return element ? element.try_as<FrameworkElement>() : nullptr;
}

namespace {

bool onSide(HWND bar) {
    RECT bounds{};
    return GetWindowRect(bar, &bounds) && bounds.bottom - bounds.top > bounds.right - bounds.left;
}

void keepSize(Frame& frame) {
    const auto element = frame.element.get();
    if (!element) return;
    const double width = winrt::unbox_value<double>(element.GetValue(frame.property));
    if (frame.horizontalOnly && onSide(frame.horizontalOnly)) {
        if (width == frame.wanted && width != frame.fromWindows) {
            element.SetValue(frame.property, winrt::box_value(frame.fromWindows));
        } else {
            frame.fromWindows = width;
        }
        return;
    }
    if (width == frame.wanted) return;
    frame.fromWindows = width;
    if (!std::isnan(width)) element.SetValue(frame.property, winrt::box_value(frame.wanted));
}

void release(Frame& frame) {
    const auto element = frame.element.get();
    if (!element) return;
    element.UnregisterPropertyChangedCallback(frame.property, frame.token);
    if (frame.horizontalOnly) element.SizeChanged(frame.resized);
    if (winrt::unbox_value<double>(element.GetValue(frame.property)) == frame.wanted) {
        element.SetValue(frame.property, winrt::box_value(frame.fromWindows));
    }
}

void hold(const FrameworkElement& element, const DependencyProperty& property, int size, HWND horizontalOnly) {
    const double current = winrt::unbox_value<double>(element.GetValue(property));
    const auto frame = std::make_shared<Frame>(Frame{element, property, static_cast<double>(size), current, horizontalOnly, 0, {}});
    frame->token = element.RegisterPropertyChangedCallback(
        property, [frame](const DependencyObject&, const DependencyProperty&) {
            try {
                keepSize(*frame);
            } catch (...) {
            }
        });
    if (horizontalOnly) {
        frame->resized = element.SizeChanged([frame](const auto&, const auto&) {
            try {
                keepSize(*frame);
            } catch (...) {
            }
        });
    }
    frames().push_back(frame);
    keepSize(*frame);
}

}

bool isBarReady(HWND bar) try {
    const auto element = frameOf(bar);
    return element && winrt::Windows::UI::Xaml::Media::VisualTreeHelper::GetChildrenCount(element) > 0;
} catch (...) {
    return false;
}

void overrideSizes(std::span<const BarSize> sizes) try {
    std::vector<std::pair<FrameworkElement, DependencyProperty>> wanted;
    for (const auto& [bar, size, height] : sizes) {
        const auto element = frameOf(bar);
        if (!element) continue;
        const auto property = height ? FrameworkElement::HeightProperty() : FrameworkElement::WidthProperty();
        wanted.emplace_back(element, property);
        const auto held = std::ranges::find_if(frames(), [&](const auto& frame) {
            return frame->element.get() == element && frame->property == property;
        });
        if (held == frames().end()) {
            hold(element, property, size, height ? bar : nullptr);
        } else {
            if (const double previous = std::exchange((*held)->wanted, size);
                winrt::unbox_value<double>(element.GetValue(property)) == previous) {
                element.SetValue(property, winrt::box_value(static_cast<double>(size)));
            }
            keepSize(**held);
        }
    }
    std::erase_if(frames(), [&](const auto& frame) {
        const auto element = frame->element.get();
        if (std::ranges::any_of(wanted, [&](const auto& other) {
                return other.first == element && other.second == frame->property;
            })) {
            return false;
        }
        release(*frame);
        return true;
    });
} catch (...) {
}
