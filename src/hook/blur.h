#pragma once
#include <unknwn.h>
#undef GetCurrentTime
#include <winrt/Windows.UI.Xaml.h>
#include <winrt/Windows.UI.Xaml.Media.h>

winrt::Windows::UI::Xaml::Media::Brush testFill(HWND bar, const winrt::Windows::UI::Xaml::FrameworkElement& root);
void forgetTestFills();
