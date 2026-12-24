#include "hook/extras.h"

#include "hook/frame.h"

#include <winrt/Windows.UI.Xaml.Automation.h>
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Data.h>
#include <winrt/Windows.UI.Xaml.Media.h>

#include <algorithm>
#include <chrono>
#include <memory>
#include <string>
#include <variant>
#include <vector>

using winrt::Windows::Foundation::IInspectable;
using winrt::Windows::UI::Xaml::DependencyObject;
using winrt::Windows::UI::Xaml::DependencyProperty;
using winrt::Windows::UI::Xaml::DispatcherTimer;
using winrt::Windows::UI::Xaml::FrameworkElement;
using winrt::Windows::UI::Xaml::UIElement;
using winrt::Windows::UI::Xaml::Visibility;
using winrt::Windows::UI::Xaml::Automation::AutomationProperties;
using winrt::Windows::UI::Xaml::Controls::TextBlock;
using winrt::Windows::UI::Xaml::Data::BindingExpression;
using winrt::Windows::UI::Xaml::Data::BindingOperations;
using winrt::Windows::UI::Xaml::Media::VisualTreeHelper;

namespace {

constexpr double kCompactFontSize = 10.5;
constexpr double kTrayIconWidth = 24;
constexpr std::chrono::milliseconds kSettleTime{200};

struct DateText {
    std::wstring format;
};

using Value = std::variant<double, Visibility, DateText>;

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
};

struct Bar {
    HWND window;
    FrameworkElement root;
    double backgroundOpacity;
};

struct State {
    ExtraState extras{};
    std::vector<std::shared_ptr<Held>> held;
    std::vector<Bar> bars;
    std::vector<FrameworkElement::LayoutUpdated_revoker> watches;
    DispatcherTimer timer{nullptr};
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

bool write(const DependencyObject& element, const DependencyProperty& property, const Value& value) {
    const IInspectable current = element.GetValue(property);
    IInspectable next{nullptr};
    if (const auto* number = std::get_if<double>(&value)) {
        if (winrt::unbox_value_or<double>(current, -1.0) != *number) next = winrt::box_value(*number);
    } else if (const auto* visibility = std::get_if<Visibility>(&value)) {
        if (winrt::unbox_value_or<Visibility>(current, Visibility::Visible) != *visibility) {
            next = winrt::box_value(*visibility);
        }
    } else {
        const winrt::hstring text = today(std::get<DateText>(value).format);
        if (!text.empty() && winrt::unbox_value_or<winrt::hstring>(current, L"") != text) next = winrt::box_value(text);
    }
    if (next) element.SetValue(property, next);
    return next != nullptr;
}

void update(Held& held, const DependencyObject& element) {
    held.writing = true;
    write(element, held.property, held.value);
    held.writing = false;
}

void hold(const Change& change) {
    const auto held = std::make_shared<Held>(
        Held{change.element, change.property, change.value, change.element.ReadLocalValue(change.property)});
    write(change.element, change.property, held->value);
    held->token = change.element.RegisterPropertyChangedCallback(
        change.property, [held](const DependencyObject& element, const DependencyProperty& property) {
            try {
                if (held->writing) return;
                const IInspectable local = element.ReadLocalValue(property);
                const auto* number = std::get_if<double>(&held->value);
                if (!number || winrt::unbox_value_or<double>(local, -1.0) != *number) held->fromWindows = local;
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

void findChanges(const DependencyObject& node, bool side, double opacity, bool background, std::vector<Change>& changes) {
    const ExtraState& extras = state().extras;
    const bool compact = side && (extras.flags & kCompactClock);
    const wchar_t* const format = side ? extras.sideDateFormat : extras.dateFormat;
    if (const auto element = node.try_as<FrameworkElement>()) {
        const winrt::hstring name = element.Name();
        if (background && (name == L"BackgroundFill" || name == L"BackgroundStroke")) {
            changes.push_back({node, UIElement::OpacityProperty(), opacity});
        }
        background = background || (opacity < 1.0 && winrt::get_class_name(element) == L"Taskbar.TaskbarBackground");
        if (const auto text = node.try_as<TextBlock>()) {
            const bool date = name == L"DateInnerTextBlock";
            if ((date || name == L"TimeInnerTextBlock") && compact) {
                changes.push_back({node, TextBlock::FontSizeProperty(), kCompactFontSize});
            }
            if (date && format[0]) {
                changes.push_back({node, TextBlock::TextProperty(), DateText{format}});
            }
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
    for (int i = 0; i < count; ++i) findChanges(VisualTreeHelper::GetChild(node, i), side, opacity, background, changes);
}

void refresh() {
    std::vector<Change> changes;
    for (const auto& [window, root, opacity] : state().bars) {
        RECT bounds{};
        GetWindowRect(window, &bounds);
        findChanges(root, bounds.bottom - bounds.top > bounds.right - bounds.left, opacity, false, changes);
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
}

FrameworkElement rootOf(FrameworkElement element) {
    while (const auto parent = VisualTreeHelper::GetParent(element).try_as<FrameworkElement>()) element = parent;
    return element;
}

void refreshSoon() {
    if (!state().timer) {
        state().timer = DispatcherTimer();
        state().timer.Interval(kSettleTime);
        state().timer.Tick([](const IInspectable&, const IInspectable&) {
            try {
                state().timer.Stop();
                refresh();
            } catch (...) {
            }
        });
    }
    if (!state().timer.IsEnabled()) state().timer.Start();
}

}

void overrideExtras(std::span<const BarLook> bars, const ExtraState& extras) try {
    state().extras = extras;
    state().extras.dateFormat[ARRAYSIZE(extras.dateFormat) - 1] = L'\0';
    state().extras.sideDateFormat[ARRAYSIZE(extras.sideDateFormat) - 1] = L'\0';
    state().watches.clear();
    state().bars.clear();
    const bool extrasOn = extras.flags || extras.dateFormat[0] || extras.sideDateFormat[0];
    for (const auto& [bar, seeThrough] : bars) {
        if (!extrasOn && !seeThrough) continue;
        const auto frame = frameOf(bar);
        if (!frame) continue;
        const auto root = rootOf(frame);
        state().bars.push_back({bar, root, (100 - seeThrough) / 100.0});
        state().watches.push_back(root.LayoutUpdated(winrt::auto_revoke, [](const IInspectable&, const IInspectable&) {
            try {
                refreshSoon();
            } catch (...) {
            }
        }));
    }
    if (state().bars.empty() && state().timer) state().timer.Stop();
    refresh();
} catch (...) {
}
