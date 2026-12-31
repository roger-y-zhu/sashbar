#include "hook/extras.h"

#include "core/monitors.h"
#include "core/taskbar_rules.h"
#include "hook/blur.h"
#include "hook/fit_layout.h"
#include "hook/frame.h"

#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.Numerics.h>
#include <winrt/Windows.UI.Xaml.Automation.h>
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Data.h>
#include <winrt/Windows.UI.Xaml.Media.Animation.h>
#include <winrt/Windows.UI.Xaml.Media.h>
#include <winrt/Windows.UI.Xaml.Shapes.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

using winrt::Windows::Foundation::IInspectable;
using winrt::Windows::UI::Xaml::DependencyObject;
using winrt::Windows::UI::Xaml::DependencyProperty;
using winrt::Windows::UI::Xaml::DispatcherTimer;
using winrt::Windows::UI::Xaml::FrameworkElement;
using winrt::Windows::UI::Xaml::UIElement;
using winrt::Windows::UI::Xaml::VerticalAlignment;
using winrt::Windows::UI::Xaml::Visibility;
using winrt::Windows::UI::Xaml::Automation::AutomationProperties;
using winrt::Windows::UI::Xaml::Controls::FontIcon;
using winrt::Windows::UI::Xaml::Controls::ItemsPresenter;
using winrt::Windows::UI::Xaml::Controls::TextBlock;
using winrt::Windows::UI::Xaml::Controls::WrapGrid;
using winrt::Windows::UI::Xaml::Data::BindingExpression;
using winrt::Windows::UI::Xaml::Data::BindingOperations;
using winrt::Windows::UI::Xaml::Media::Brush;
using winrt::Windows::UI::Xaml::Media::TranslateTransform;
using winrt::Windows::UI::Xaml::Media::VisualTreeHelper;
using winrt::Windows::UI::Xaml::Media::Animation::DiscreteObjectKeyFrame;
using winrt::Windows::UI::Xaml::Media::Animation::KeyTimeHelper;
using winrt::Windows::UI::Xaml::Media::Animation::ObjectAnimationUsingKeyFrames;
using winrt::Windows::UI::Xaml::Media::Animation::Storyboard;
using winrt::Windows::UI::Xaml::Shapes::Rectangle;
using winrt::Windows::UI::Xaml::Shapes::Shape;
using winrt::Windows::UI::Xaml::Thickness;

namespace {

constexpr double kCompactFontSize = 10.5;
constexpr double kClockFontSize = 12;
constexpr double kTrayIconWidth = 24;
constexpr double kNetworkRowHeight = 38;
constexpr double kFloatGap = 4;
constexpr double kFitPadding = 4;
constexpr double kIndicatorGap = 3;
constexpr double kWindowsIcon = 24;
constexpr double kWindowsHeight = 48;
constexpr std::chrono::milliseconds kSettleTime{200};
constexpr std::chrono::milliseconds kRealignTime{600};
constexpr ULONGLONG kRealignHoldMs = 500;

using winrt::Windows::UI::Xaml::TextWrapping;
using winrt::Windows::UI::Xaml::Controls::Orientation;
using winrt::Windows::UI::Xaml::Controls::StackPanel;

struct DateText {
    std::wstring format;
};

struct Shift {
    double x;
    double y;
};

using Value = std::variant<double, Visibility, DateText, Orientation, TextWrapping, Thickness, Shift,
                           VerticalAlignment, Brush>;

struct Change {
    DependencyObject element;
    DependencyProperty property;
    Value value;
};

struct Held {
    winrt::weak_ref<DependencyObject> element;
    DependencyProperty property;
    Value value;
    IInspectable fromWindows;
    int64_t token = 0;
    bool writing = false;
    Brush shown{nullptr};
    Storyboard animation{nullptr};
};

struct Bar {
    HWND window;
    FrameworkElement root;
    int seeThrough;
    int sideWidth;
    bool floating;
    bool fit;
    int alignment;
    int radius;
    int iconSize;
    int blur;
    int colour;
};

struct State {
    ExtraState extras{};
    std::vector<std::shared_ptr<Held>> held;
    std::vector<Bar> bars;
    std::vector<FrameworkElement::LayoutUpdated_revoker> watches;
    std::vector<FrameworkElement::ActualThemeChanged_revoker> themeWatches;
    DispatcherTimer timer{nullptr};
    std::map<HWND, bool> centred;
    ULONGLONG fitAfter = 0;
};

State& state() {
    static auto& only = *new State;
    return only;
}

winrt::hstring today(const std::wstring& format) {
    wchar_t text[128]{};
    GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, nullptr, format.c_str(), text, ARRAYSIZE(text), nullptr);
    return text;
}

template <class T>
IInspectable unlessAlready(const IInspectable& current, T wanted, T absent) {
    return winrt::unbox_value_or<T>(current, absent) != wanted ? winrt::box_value(wanted) : IInspectable{nullptr};
}

bool sameNumber(double a, double b) {
    return a == b || (std::isnan(a) && std::isnan(b));
}

bool write(const DependencyObject& element, const DependencyProperty& property, const Value& value) {
    const IInspectable current = element.GetValue(property);
    IInspectable next{nullptr};
    if (const auto* number = std::get_if<double>(&value)) {
        if (!sameNumber(winrt::unbox_value_or<double>(current, -1.0), *number)) next = winrt::box_value(*number);
    } else if (const auto* visibility = std::get_if<Visibility>(&value)) {
        next = unlessAlready(current, *visibility, Visibility::Visible);
    } else if (const auto* orientation = std::get_if<Orientation>(&value)) {
        next = unlessAlready(current, *orientation, Orientation::Vertical);
    } else if (const auto* wrapping = std::get_if<TextWrapping>(&value)) {
        next = unlessAlready(current, *wrapping, TextWrapping::NoWrap);
    } else if (const auto* margin = std::get_if<Thickness>(&value)) {
        next = unlessAlready(current, *margin, Thickness{});
    } else if (const auto* shift = std::get_if<Shift>(&value)) {
        const auto moved = current.try_as<TranslateTransform>();
        if (!moved || moved.X() != shift->x || moved.Y() != shift->y) {
            TranslateTransform transform;
            transform.X(shift->x);
            transform.Y(shift->y);
            next = transform;
        }
    } else if (const auto* aligned = std::get_if<VerticalAlignment>(&value)) {
        next = unlessAlready(current, *aligned, VerticalAlignment::Stretch);
    } else {
        const winrt::hstring text = today(std::get<DateText>(value).format);
        if (!text.empty() && winrt::unbox_value_or<winrt::hstring>(current, L"") != text) next = winrt::box_value(text);
    }
    if (next) element.SetValue(property, next);
    return next != nullptr;
}

void animate(Held& held, const DependencyObject& element, const Brush& brush) {
    DiscreteObjectKeyFrame frame;
    frame.KeyTime(KeyTimeHelper::FromTimeSpan({}));
    frame.Value(brush);
    ObjectAnimationUsingKeyFrames keys;
    keys.KeyFrames().Append(frame);
    Storyboard::SetTarget(keys, element);
    Storyboard::SetTargetProperty(keys, L"Fill");
    Storyboard board;
    board.Children().Append(keys);
    if (held.animation) held.animation.Stop();
    board.Begin();
    held.shown = brush;
    held.animation = board;
}

void update(Held& held, const DependencyObject& element) {
    if (const auto* brush = std::get_if<Brush>(&held.value)) {
        if (held.shown != *brush) animate(held, element, *brush);
        return;
    }
    held.writing = true;
    write(element, held.property, held.value);
    held.writing = false;
}

void hold(const Change& change) {
    if (const auto* brush = std::get_if<Brush>(&change.value)) {
        const auto painted = std::make_shared<Held>(Held{change.element, change.property, change.value, nullptr});
        animate(*painted, change.element, *brush);
        state().held.push_back(painted);
        return;
    }
    const auto held = std::make_shared<Held>(
        Held{change.element, change.property, change.value, change.element.ReadLocalValue(change.property)});
    write(change.element, change.property, held->value);
    held->token = change.element.RegisterPropertyChangedCallback(
        change.property, [held](const DependencyObject& element, const DependencyProperty& property) {
            try {
                if (held->writing) return;
                const IInspectable local = element.ReadLocalValue(property);
                const auto* number = std::get_if<double>(&held->value);
                if (!number || !sameNumber(winrt::unbox_value_or<double>(local, -1.0), *number)) held->fromWindows = local;
                update(*held, element);
            } catch (...) {
                held->writing = false;
            }
        });
    state().held.push_back(held);
}

void release(const Held& held) try {
    const auto element = held.element.get();
    if (!element) return;
    if (held.animation) {
        held.animation.Stop();
        return;
    }
    element.UnregisterPropertyChangedCallback(held.property, held.token);
    if (const auto bound = held.fromWindows.try_as<BindingExpression>()) {
        BindingOperations::SetBinding(element, held.property, bound.ParentBinding());
    } else if (held.fromWindows == DependencyProperty::UnsetValue()) {
        element.ClearValue(held.property);
    } else {
        element.SetValue(held.property, held.fromWindows);
    }
} catch (...) {
}

FrameworkElement ancestorNamed(DependencyObject node, std::wstring_view name) {
    while ((node = VisualTreeHelper::GetParent(node))) {
        const auto element = node.try_as<FrameworkElement>();
        if (element && element.Name() == name) return element;
    }
    return nullptr;
}

bool hasShownText(const DependencyObject& node) {
    if (const auto element = node.try_as<FrameworkElement>()) {
        if (element.Visibility() != Visibility::Visible || node.try_as<FontIcon>()) return false;
        if (node.try_as<TextBlock>()) return element.ActualWidth() > 0;
    }
    const int count = VisualTreeHelper::GetChildrenCount(node);
    for (int i = 0; i < count; ++i) {
        if (hasShownText(VisualTreeHelper::GetChild(node, i))) return true;
    }
    return false;
}

bool besideSearchText(DependencyObject node) {
    DependencyObject search{nullptr};
    while ((node = VisualTreeHelper::GetParent(node))) {
        if (std::wstring_view{winrt::get_class_name(node)}.starts_with(L"SearchUx.")) search = node;
    }
    return search && hasShownText(search);
}

double heightToStack(const DependencyObject& panel) {
    double total = 0;
    int rows = 0;
    const int count = VisualTreeHelper::GetChildrenCount(panel);
    for (int i = 0; i < count; ++i) {
        const auto row = VisualTreeHelper::GetChild(panel, i).try_as<FrameworkElement>();
        if (!row || row.ActualHeight() <= 0) continue;
        total += row.ActualHeight();
        ++rows;
    }
    return stackedButtonHeight(total, rows);
}

FrameworkElement backgroundOf(const DependencyObject& node) {
    const auto element = node.try_as<FrameworkElement>();
    if (element && element.Name() == L"BackgroundFill") return element;
    const int count = VisualTreeHelper::GetChildrenCount(node);
    for (int i = 0; i < count; ++i) {
        if (const auto found = backgroundOf(VisualTreeHelper::GetChild(node, i))) return found;
    }
    return nullptr;
}

struct FitParts {
    FrameworkElement repeater{nullptr};
    FrameworkElement tray{nullptr};
};

void findFitParts(const DependencyObject& node, FitParts& parts) {
    if (const auto element = node.try_as<FrameworkElement>()) {
        if (element.Name() == L"TaskbarFrameRepeater") {
            parts.repeater = element;
            return;
        }
        if (winrt::get_class_name(element) == L"SystemTray.SystemTrayFrame") {
            parts.tray = element;
            return;
        }
    }
    const int count = VisualTreeHelper::GetChildrenCount(node);
    for (int i = 0; i < count; ++i) findFitParts(VisualTreeHelper::GetChild(node, i), parts);
}

Span spanOf(const FrameworkElement& element, const FrameworkElement& root, bool side) {
    const auto offset = element.ActualOffset();
    const auto parent = VisualTreeHelper::GetParent(element).as<UIElement>();
    const auto at = parent.TransformToVisual(root).TransformPoint({offset.x, offset.y});
    return {side ? at.Y : at.X, side ? element.ActualHeight() : element.ActualWidth()};
}

void pinIndicators(const DependencyObject& node, const FrameworkElement& root, bool side, double scale,
                   std::vector<Change>& changes) {
    const auto element = node.try_as<FrameworkElement>();
    if (element && element.Name() == L"RunningIndicator") {
        const double width = element.ActualWidth();
        const double height = element.ActualHeight();
        if (element.Visibility() != Visibility::Visible || width <= 0 || height <= 0) return;
        if (side ? width >= height : height >= width) return;
        const double thickness = side ? root.ActualWidth() : root.ActualHeight();
        const Span across = spanOf(element, root, !side);
        if (across.start < -1 || across.start + across.length > thickness + 1) return;
        const double wanted = edgeShift(
            across, thickness, markerEdge(thickness, across.length, kWindowsIcon, kFloatGap + kIndicatorGap, kFloatGap));
        const double shift = std::round(wanted * scale) / scale;
        if (shift == 0) return;
        changes.push_back({node, UIElement::RenderTransformProperty(), side ? Shift{shift, 0} : Shift{0, shift}});
        return;
    }
    const int count = VisualTreeHelper::GetChildrenCount(node);
    for (int i = 0; i < count; ++i) pinIndicators(VisualTreeHelper::GetChild(node, i), root, side, scale, changes);
}

bool iconsCentred() {
    DWORD alignment = 1;
    DWORD size = sizeof(alignment);
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced", L"TaskbarAl",
                 RRF_RT_REG_DWORD, nullptr, &alignment, &size);
    return alignment != 0;
}

void logFit(HWND window, const std::wstring& line) {
    static std::map<HWND, std::wstring> last;
    if (last[window] == line) return;
    wchar_t folder[MAX_PATH]{};
    const DWORD length = GetTempPathW(MAX_PATH, folder);
    if (!length || length >= MAX_PATH) return;
    const std::wstring path = std::wstring{folder} + L"sashbar-fit.log";
    FILE* file = nullptr;
    if (_wfopen_s(&file, path.c_str(), L"a")) return;
    fseek(file, 0, SEEK_END);
    if (ftell(file) < 1 << 20) {
        SYSTEMTIME now{};
        GetLocalTime(&now);
        fwprintf(file, L"%02d:%02d:%02d %p %ls\n", now.wHour, now.wMinute, now.wSecond, window, line.c_str());
        last[window] = line;
    }
    fclose(file);
}

std::wstring describeFit(const FrameworkElement& root, bool side) try {
    FitParts parts;
    findFitParts(root, parts);
    const auto number = [](double value) {
        wchar_t text[32]{};
        swprintf_s(text, L"%.7g", value);
        return std::wstring{text};
    };
    std::wstring text = L"root " + number(root.ActualWidth()) + L"x" + number(root.ActualHeight());
    const auto describe = [&](const FrameworkElement& element) {
        if (!element) return;
        const Span span = spanOf(element, root, side);
        text += L" [" + std::wstring{winrt::get_class_name(element)} + L" " + std::wstring{element.Name()} + L" " +
                number(span.start) + L"+" + number(span.length) + L" across " + number(side ? element.ActualWidth() : element.ActualHeight()) +
                (element.Visibility() == Visibility::Visible ? L"]" : L" hidden]");
    };
    if (!parts.repeater) return text + L" no repeater";
    const int count = VisualTreeHelper::GetChildrenCount(parts.repeater);
    for (int i = 0; i < count; ++i) describe(VisualTreeHelper::GetChild(parts.repeater, i).try_as<FrameworkElement>());
    if (!parts.tray) return text + L" no tray";
    describe(parts.tray);
    return text;
} catch (const winrt::hresult_error& error) {
    return L"describe threw " + std::to_wstring(static_cast<int32_t>(error.code()));
}

std::optional<Thickness> fitItems(const FrameworkElement& root, bool side, bool floating, bool centred, double scale,
                                  std::vector<Change>& changes) {
    FitParts parts;
    findFitParts(root, parts);
    if (!parts.repeater || !parts.tray) return std::nullopt;
    const double length = side ? root.ActualHeight() : root.ActualWidth();

    std::vector<FrameworkElement> elements;
    std::vector<Span> spans;
    const auto add = [&](const FrameworkElement& element) {
        if (!element || element.Visibility() != Visibility::Visible) return;
        const Span span = spanOf(element, root, side);
        if (span.length <= 0 || span.start < -1 || span.start + span.length > length + 1) return;
        elements.push_back(element);
        spans.push_back(span);
    };
    const int count = VisualTreeHelper::GetChildrenCount(parts.repeater);
    for (int i = 0; i < count; ++i) add(VisualTreeHelper::GetChild(parts.repeater, i).try_as<FrameworkElement>());
    const size_t icons = elements.size();
    add(parts.tray);
    const bool trayShown = parts.tray.Visibility() == Visibility::Visible &&
                           (side ? parts.tray.ActualHeight() : parts.tray.ActualWidth()) > 0;
    if (!icons || (trayShown && elements.size() == icons)) return std::nullopt;

    const double gap = floating ? kFloatGap : 0;
    const auto packed = pack(spans, length, gap + kFitPadding, centred);
    if (!packed) return std::nullopt;
    for (size_t i = 0; i < elements.size(); ++i) {
        const double shift = std::round(packed->shifts[i] * scale) / scale;
        if (shift == 0) continue;
        changes.push_back({elements[i], UIElement::RenderTransformProperty(),
                           side ? Shift{0, shift} : Shift{shift, 0}});
    }
    const double before = std::floor(packed->start - kFitPadding);
    const double after = std::floor(length - packed->end - kFitPadding);
    return side ? Thickness{gap, before, gap, after} : Thickness{before, gap, after, gap};
}

bool madeAutoHigh(const DependencyObject& element) {
    return std::ranges::any_of(state().held, [&](const std::shared_ptr<Held>& held) {
        const auto* number = std::get_if<double>(&held->value);
        return number && std::isnan(*number) && held->property == FrameworkElement::HeightProperty() &&
               held->element.get() == element;
    });
}

void fillTray(const DependencyObject& node, std::vector<Change>& changes) {
    if (const auto element = node.try_as<FrameworkElement>()) {
        if (element.Height() == kWindowsHeight || madeAutoHigh(node)) {
            changes.push_back({node, FrameworkElement::HeightProperty(), std::numeric_limits<double>::quiet_NaN()});
        }
    }
    const int count = VisualTreeHelper::GetChildrenCount(node);
    for (int i = 0; i < count; ++i) fillTray(VisualTreeHelper::GetChild(node, i), changes);
}

void findChanges(const DependencyObject& node, bool side, double opacity, bool floating, double radius,
                 const std::optional<Thickness>& inset, bool background, int narrowWidth, bool tray,
                 int iconSize, const Fill& fill, std::vector<Change>& changes) {
    const ExtraState& extras = state().extras;
    const bool compact = side && (extras.flags & kCompactClock);
    const wchar_t* const format = side ? extras.sideDateFormat : extras.dateFormat;
    if (const auto element = node.try_as<FrameworkElement>()) {
        const winrt::hstring name = element.Name();
        if (background && (name == L"BackgroundFill" || name == L"BackgroundStroke")) {
            const bool stroke = name == L"BackgroundStroke";
            const double wanted = stroke && (floating || inset) ? 0.0 : opacity;
            const double shown = !stroke && fill.opaque ? 1.0 : wanted;
            if (shown < 1.0) changes.push_back({node, UIElement::OpacityProperty(), shown});
            if (fill.brush && !stroke) changes.push_back({node, Shape::FillProperty(), fill.brush});
            if (inset && !stroke) changes.push_back({node, FrameworkElement::MarginProperty(), *inset});
            if (floating && !stroke) {
                changes.push_back({node, Rectangle::RadiusXProperty(), radius});
                changes.push_back({node, Rectangle::RadiusYProperty(), radius});
            }
        }
        background = background || ((opacity < 1.0 || floating || inset || fill.brush) &&
                                    winrt::get_class_name(element) == L"Taskbar.TaskbarBackground");
        if (const auto text = node.try_as<TextBlock>()) {
            const bool date = name == L"DateInnerTextBlock";
            if (date || name == L"TimeInnerTextBlock") {
                const double preferred = compact ? kCompactFontSize : kClockFontSize;
                const double size = narrowWidth ? clockFontSize(narrowWidth, preferred, text.Text()) : preferred;
                if (compact || size < kClockFontSize) changes.push_back({node, TextBlock::FontSizeProperty(), size});
                if (narrowWidth) changes.push_back({node, TextBlock::TextWrappingProperty(), TextWrapping::Wrap});
            }
            if (date && format[0]) {
                changes.push_back({node, TextBlock::TextProperty(), DateText{format}});
            }
        }
        if (narrowWidth && winrt::get_class_name(element) == L"SystemTray.SystemTrayFrame") {
            changes.push_back({node, FrameworkElement::WidthProperty(), static_cast<double>(narrowWidth)});
            tray = true;
        }
        if (const auto grid = tray ? node.try_as<WrapGrid>() : nullptr) {
            const int items = VisualTreeHelper::GetChildrenCount(node);
            const auto network = ancestorNamed(node, L"ControlCenterButton");
            const int columns = network ? networkColumns(narrowWidth, items) : trayColumns(narrowWidth, items);
            if (network && items > columns) {
                const int rows = (items + columns - 1) / columns;
                changes.push_back({network, FrameworkElement::HeightProperty(), rows * kNetworkRowHeight});
            }
            changes.push_back({node, WrapGrid::ItemWidthProperty(), static_cast<double>(narrowWidth / columns)});
        }
        if (tray && node.try_as<StackPanel>() && VisualTreeHelper::GetParent(node).try_as<ItemsPresenter>()) {
            if (const auto button = ancestorNamed(node, L"NotificationCenterButton")) {
                changes.push_back({node, StackPanel::OrientationProperty(), Orientation::Vertical});
                changes.push_back({button, FrameworkElement::HeightProperty(), heightToStack(node)});
            }
        }
        if (iconSize && winrt::get_class_name(element) == L"SystemTray.SystemTrayFrame") {
            changes.push_back({node, FrameworkElement::VerticalAlignmentProperty(), VerticalAlignment::Stretch});
            fillTray(node, changes);
        }
        if (iconSize && name == L"SystemTrayFrameGrid") {
            changes.push_back({node, FrameworkElement::VerticalAlignmentProperty(), VerticalAlignment::Stretch});
        }
        if (iconSize && name == L"Icon" && element.Width() > 0 && !besideSearchText(node)) {
            changes.push_back({node, FrameworkElement::WidthProperty(), static_cast<double>(iconSize)});
            changes.push_back({node, FrameworkElement::HeightProperty(), static_cast<double>(iconSize)});
        }
        if ((extras.flags & kHideStart) && AutomationProperties::GetAutomationId(element) == L"StartButton") {
            changes.push_back({node, UIElement::VisibilityProperty(), Visibility::Collapsed});
            return;
        }
        if (!side && (extras.flags & kTighterTray) && winrt::get_class_name(element) == L"SystemTray.NotifyIconView") {
            changes.push_back({node, FrameworkElement::MinWidthProperty(), kTrayIconWidth});
            changes.push_back({node, FrameworkElement::MaxWidthProperty(), kTrayIconWidth});
            if (VisualTreeHelper::GetChildrenCount(node) > 0) {
                changes.push_back({VisualTreeHelper::GetChild(node, 0), FrameworkElement::MinWidthProperty(), kTrayIconWidth});
            }
        }
    }
    const int count = VisualTreeHelper::GetChildrenCount(node);
    for (int i = 0; i < count; ++i) {
        findChanges(VisualTreeHelper::GetChild(node, i), side, opacity, floating, radius, inset, background, narrowWidth, tray,
                    iconSize, fill, changes);
    }
}

void refreshSoon(std::chrono::milliseconds wait = kSettleTime);

void arrangeAgain(const FrameworkElement& root) {
    FitParts parts;
    findFitParts(root, parts);
    if (!parts.repeater) return;
    parts.repeater.InvalidateMeasure();
    parts.repeater.InvalidateArrange();
}

void refresh() {
    std::vector<Change> changes;
    const bool windowsCentres = iconsCentred();
    const auto centres = [&](const Bar& bar) {
        return bar.alignment == kKeepAlignment ? windowsCentres : bar.alignment != 0;
    };
    bool realign = false;
    for (const Bar& bar : state().bars) {
        const auto [known, added] = state().centred.try_emplace(bar.window, centres(bar));
        if (added || known->second == centres(bar)) continue;
        known->second = centres(bar);
        realign = true;
    }
    if (realign) state().fitAfter = GetTickCount64() + kRealignHoldMs;
    const bool settling = GetTickCount64() < state().fitAfter;
    for (const Bar& bar : state().bars) {
        const auto& [window, root, seeThrough, sideWidth, floating, fit, alignment, radius, iconSize, blur, colour] = bar;
        RECT bounds{};
        GetWindowRect(window, &bounds);
        const bool side = bounds.bottom - bounds.top > bounds.right - bounds.left;
        const int narrowWidth = side && sideWidth < kWindowsSideTrayWidth ? sideWidth : 0;
        std::optional<Thickness> inset;
        const UINT dpi = GetDpiForWindow(window);
        const auto record = [&](const std::wstring& threw) {
            try {
                logFit(window, L"fit " + std::to_wstring(fit) + L" settling " + std::to_wstring(settling) + L" side " +
                                   std::to_wstring(side) + L" floating " + std::to_wstring(floating) + L" dpi " +
                                   std::to_wstring(dpi) + L" packed " + std::to_wstring(inset.has_value()) + threw + L" " +
                                   describeFit(root, side));
            } catch (...) {
            }
        };
        if (fit && dpi && !settling) {
            try {
                inset = fitItems(root, side, floating, centres(bar), dpi / 96.0, changes);
            } catch (const winrt::hresult_error& error) {
                record(L" fit threw " + std::to_wstring(static_cast<int32_t>(error.code())));
                throw;
            }
        }
        record(L"");
        if (!inset && floating) inset = Thickness{kFloatGap, kFloatGap, kFloatGap, kFloatGap};
        const auto painted = backgroundOf(root);
        const Fill fill = barFill(window, root, painted ? painted : root, seeThrough, blur, colour);
        findChanges(root, side, (100 - seeThrough) / 100.0, floating, radius, inset, false, narrowWidth, false,
                    side ? 0 : iconSize, fill, changes);
        if (floating && dpi) pinIndicators(root, root, side, dpi / 96.0, changes);
    }

    std::erase_if(state().held, [&](const std::shared_ptr<Held>& held) {
        const auto element = held->element.get();
        const bool wanted = std::ranges::any_of(changes, [&](const Change& change) {
            return change.element == element && change.property == held->property;
        });
        if (!wanted) release(*held);
        return !wanted;
    });
    for (const Change& change : changes) {
        const auto held = std::ranges::find_if(state().held, [&](const std::shared_ptr<Held>& existing) {
            return existing->element.get() == change.element && existing->property == change.property;
        });
        if (held == state().held.end()) {
            hold(change);
        } else {
            (*held)->value = change.value;
            update(**held, change.element);
        }
    }

    if (!realign) return;
    for (const Bar& bar : state().bars) {
        if (bar.fit) arrangeAgain(bar.root);
    }
    refreshSoon(kRealignTime);
}

FrameworkElement rootOf(FrameworkElement element) {
    while (const auto parent = VisualTreeHelper::GetParent(element).try_as<FrameworkElement>()) element = parent;
    return element;
}

void refreshSoon(std::chrono::milliseconds wait) {
    if (!state().timer) {
        state().timer = DispatcherTimer();
        state().timer.Tick([](const IInspectable&, const IInspectable&) {
            try {
                state().timer.Stop();
                refresh();
            } catch (...) {
            }
        });
    }
    if (wait == kSettleTime && state().timer.IsEnabled()) return;
    state().timer.Stop();
    state().timer.Interval(wait);
    state().timer.Start();
}

}

void overrideExtras(std::span<const BarLook> bars, const ExtraState& extras) try {
    state().extras = extras;
    state().extras.dateFormat[ARRAYSIZE(extras.dateFormat) - 1] = L'\0';
    state().extras.sideDateFormat[ARRAYSIZE(extras.sideDateFormat) - 1] = L'\0';
    state().watches.clear();
    state().themeWatches.clear();
    state().bars.clear();
    const bool extrasOn = extras.flags || extras.dateFormat[0] || extras.sideDateFormat[0];
    for (const auto& [bar, seeThrough, sideWidth, floating, fit, alignment, radius, iconSize, blur, colour] : bars) {
        const bool narrow = sideWidth && sideWidth < kWindowsSideTrayWidth;
        if (!extrasOn && !seeThrough && colour == kKeepColour && !narrow && !floating && !fit && !iconSize) continue;
        const auto frame = frameOf(bar);
        if (!frame) {
            logFit(bar, L"fit " + std::to_wstring(fit) + L" no frame");
            continue;
        }
        const auto root = rootOf(frame);
        state().bars.push_back({bar, root, seeThrough, sideWidth, floating, fit, alignment, radius, iconSize, blur, colour});
        state().watches.push_back(root.LayoutUpdated(winrt::auto_revoke, [](const IInspectable&, const IInspectable&) {
            try {
                refreshSoon();
            } catch (...) {
            }
        }));
        if (!blur || colour != kKeepColour) continue;
        const auto painted = backgroundOf(root);
        state().themeWatches.push_back((painted ? painted : root).ActualThemeChanged(winrt::auto_revoke, [](const FrameworkElement&, const IInspectable&) {
            try {
                refreshSoon();
            } catch (...) {
            }
        }));
    }
    if (state().bars.empty() && state().timer) state().timer.Stop();
    refresh();
    if (state().bars.empty()) forgetFills();
} catch (...) {
}
