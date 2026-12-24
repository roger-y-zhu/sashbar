#pragma once
#include <unknwn.h>
#undef GetCurrentTime
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.UI.Xaml.h>

winrt::Windows::UI::Xaml::FrameworkElement frameOf(HWND bar);
