#pragma once
#include <unknwn.h>
#undef GetCurrentTime
#include <winrt/Windows.UI.Xaml.h>
#include <winrt/Windows.UI.Xaml.Media.h>

struct Fill {
    winrt::Windows::UI::Xaml::Media::Brush brush{nullptr};
    bool opaque = false;
};

Fill barFill(HWND bar, const winrt::Windows::UI::Xaml::FrameworkElement& root,
             const winrt::Windows::UI::Xaml::FrameworkElement& background, int seeThrough, int blur, int colour);
void forgetFills();
