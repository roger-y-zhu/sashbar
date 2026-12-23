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

using winrt::Windows::UI::Xaml::DependencyObject;
using winrt::Windows::UI::Xaml::DependencyProperty;
using winrt::Windows::UI::Xaml::FrameworkElement;

namespace {

constexpr size_t kSiteVtables[] = {0x1D3C28, 0x1D7630};
constexpr size_t kSiteSearchSize = 0x100;
constexpr size_t kGetTaskbarHost = 0xE0 / sizeof(void*);
constexpr size_t kHostFrame = 0x10;

struct Frame {
    winrt::weak_ref<FrameworkElement> element;
    double wanted;
    double fromWindows;
    int64_t token;
};

std::vector<std::shared_ptr<Frame>>& frames() {
    static auto& all = *new std::vector<std::shared_ptr<Frame>>;
    return all;
}

void* siteOf(void* band) {
    auto* const module = reinterpret_cast<std::byte*>(GetModuleHandleW(L"taskbar.dll"));
    for (size_t offset = 0; offset < kSiteSearchSize; offset += sizeof(void*)) {
        for (const size_t vtable : kSiteVtables) {
            if (field<void*>(band, offset) == module + vtable) return &field<void*>(band, offset);
        }
    }
    return nullptr;
}

FrameworkElement frameOf(HWND bar) {
    void* const band = objectOf(GetParent(taskListOf(bar)));
    void* const site = band ? siteOf(band) : nullptr;
    if (!site) return nullptr;
    using GetTaskbarHost = void* (*)(void*, std::shared_ptr<void>*);
    std::shared_ptr<void> host;
    (*static_cast<GetTaskbarHost* const*>(site))[kGetTaskbarHost](site, &host);
    if (!host) return nullptr;
    winrt::com_ptr<IUnknown> element;
    element.copy_from(field<IUnknown*>(host.get(), kHostFrame));
    return element ? element.try_as<FrameworkElement>() : nullptr;
}

void keepWidth(Frame& frame) {
    const auto element = frame.element.get();
    if (!element) return;
    const double width = element.Width();
    if (width == frame.wanted) return;
    frame.fromWindows = width;
    if (!std::isnan(width)) element.Width(frame.wanted);
}

void release(Frame& frame) {
    const auto element = frame.element.get();
    if (!element) return;
    element.UnregisterPropertyChangedCallback(FrameworkElement::WidthProperty(), frame.token);
    if (element.Width() == frame.wanted) element.Width(frame.fromWindows);
}

void hold(const FrameworkElement& element, int width) {
    const auto frame = std::make_shared<Frame>(Frame{element, static_cast<double>(width), element.Width(), 0});
    frame->token = element.RegisterPropertyChangedCallback(
        FrameworkElement::WidthProperty(), [frame](const DependencyObject&, const DependencyProperty&) {
            try {
                keepWidth(*frame);
            } catch (...) {
            }
        });
    frames().push_back(frame);
    keepWidth(*frame);
}

}

bool isBarReady(HWND bar) try {
    const auto element = frameOf(bar);
    return element && winrt::Windows::UI::Xaml::Media::VisualTreeHelper::GetChildrenCount(element) > 0;
} catch (...) {
    return false;
}

void overrideWidths(std::span<const BarWidth> widths) try {
    std::vector<FrameworkElement> wanted;
    for (const auto& [bar, width] : widths) {
        const auto element = frameOf(bar);
        if (!element) continue;
        wanted.push_back(element);
        const auto held = std::ranges::find_if(frames(), [&](const auto& frame) { return frame->element.get() == element; });
        if (held == frames().end()) {
            hold(element, width);
        } else if (const double previous = std::exchange((*held)->wanted, width); element.Width() == previous) {
            element.Width(width);
        }
    }
    std::erase_if(frames(), [&](const auto& frame) {
        if (std::ranges::find(wanted, frame->element.get()) != wanted.end()) return false;
        release(*frame);
        return true;
    });
} catch (...) {
}
