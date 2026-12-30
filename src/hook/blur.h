#pragma once
#include <unknwn.h>
#undef GetCurrentTime
#include <winrt/Windows.UI.Xaml.h>
#include <winrt/Windows.UI.Xaml.Media.h>

#include <functional>

struct Fill {
    winrt::Windows::UI::Xaml::Media::Brush brush{nullptr};
    bool opaque = false;
    winrt::Windows::UI::Color colour{};
    std::function<void(winrt::Windows::UI::Color)> paint;
};

Fill barFill(HWND bar, const winrt::Windows::UI::Xaml::FrameworkElement& root,
             const winrt::Windows::UI::Xaml::FrameworkElement& background, int seeThrough, int blur, int colour);
winrt::Windows::UI::Color themeColour(const winrt::Windows::UI::Xaml::FrameworkElement& element);
void forgetFills();
