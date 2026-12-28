#include "app/mouse_input.h"

#include <windows.h>
#include <dwmapi.h>
#include <ole2.h>
#include <shellapi.h>
#include <uiautomation.h>
#include <windowsx.h>
#include <winrt/base.h>

#include <algorithm>
#include <chrono>
#include <clocale>
#include <condition_variable>
#include <cstdlib>
#include <cwchar>
#include <deque>
#include <initializer_list>
#include <mutex>
#include <optional>
#include <thread>
#include <utility>
#include <vector>

#include "core/monitors.h"
#include "core/windows_settings.h"

namespace {

constexpr ULONG_PTR kOwnInput = 0x53617368;
constexpr ULONGLONG kHitLifetimeMs = 300;
constexpr ULONGLONG kJumpListWaitMs = 1000;
constexpr DWORD kStaleClickMs = 500;
constexpr ULONGLONG kRestMs = 50;
constexpr std::chrono::milliseconds kClickLookupLimit{150};
constexpr DWORD kCloseCooldownMs = 1000;
constexpr DWORD kDragStartLimitMs = 1500;
constexpr ULONG_PTR kTouchSignature = 0xFF515700;
constexpr ULONG_PTR kTouchSignatureMask = 0xFFFFFF00;
constexpr DWORD kShownWhereOpen = 2;
constexpr DWORD kShownOnMainAndWhereOpen = 1;

constexpr UINT kReplayDown = WM_APP;

enum class Kind { hover, wheel, middlePress, middleClick, groupClick, emptyClick };

struct Button {
    std::vector<int> id;
    std::wstring name;
    RECT area{};
    HWND window{};
    bool is(const Button& other) const {
        return !id.empty() && id == other.id && window == other.window && name == other.name && EqualRect(&area, &other.area);
    }
};

struct Event {
    Kind kind{};
    POINT point{};
    HWND bar{};
    int delta = 0;
    DWORD time = 0;
    Button button;
};

struct Hit {
    TaskbarTarget target = TaskbarTarget::unknown;
    int windows = 0;
    RECT area{};
    Button button;
};

std::wstring classOf(HWND window) {
    wchar_t name[128]{};
    GetClassNameW(window, name, ARRAYSIZE(name));
    return name;
}

bool barWindow(HWND window) {
    const std::wstring name = classOf(window);
    return name == L"Shell_TrayWnd" || name == L"Shell_SecondaryTrayWnd";
}

HWND barAt(POINT point) {
    const HWND root = GetAncestor(WindowFromPoint(point), GA_ROOT);
    return root && barWindow(root) ? root : nullptr;
}

INPUT mouseInput(DWORD flags) {
    INPUT input{INPUT_MOUSE};
    input.mi.dwFlags = flags;
    input.mi.dwExtraInfo = kOwnInput;
    return input;
}

INPUT keyInput(WORD key, bool down) {
    INPUT input{INPUT_KEYBOARD};
    input.ki.wVk = key;
    input.ki.dwFlags = down ? 0 : KEYEVENTF_KEYUP;
    input.ki.dwExtraInfo = kOwnInput;
    return input;
}

void send(std::initializer_list<INPUT> inputs) {
    std::vector<INPUT> copy(inputs);
    SendInput(static_cast<UINT>(copy.size()), copy.data(), sizeof(INPUT));
}

INPUT moveTo(POINT point) {
    const int left = GetSystemMetrics(SM_XVIRTUALSCREEN);
    const int top = GetSystemMetrics(SM_YVIRTUALSCREEN);
    INPUT input = mouseInput(MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK);
    input.mi.dx = MulDiv(point.x - left, 65535, GetSystemMetrics(SM_CXVIRTUALSCREEN) - 1);
    input.mi.dy = MulDiv(point.y - top, 65535, GetSystemMetrics(SM_CYVIRTUALSCREEN) - 1);
    return input;
}

bool buttonsSwapped() { return GetSystemMetrics(SM_SWAPBUTTON) != 0; }
DWORD primaryDown() { return buttonsSwapped() ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_LEFTDOWN; }
DWORD primaryUp() { return buttonsSwapped() ? MOUSEEVENTF_RIGHTUP : MOUSEEVENTF_LEFTUP; }
DWORD secondaryDown() { return buttonsSwapped() ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_RIGHTDOWN; }
DWORD secondaryUp() { return buttonsSwapped() ? MOUSEEVENTF_LEFTUP : MOUSEEVENTF_RIGHTUP; }

std::wstring textOf(BSTR text) {
    std::wstring result = text ? text : L"";
    SysFreeString(text);
    return result;
}

class Inspector {
public:
    Inspector() {
        automation_ = winrt::try_create_instance<IUIAutomation>(__uuidof(CUIAutomation));
        if (automation_) automation_->get_ControlViewWalker(walker_.put());
    }

    Hit hit(POINT point, HWND bar) const {
        Hit result;
        result.area = {point.x - 4, point.y - 4, point.x + 5, point.y + 5};
        winrt::com_ptr<IUIAutomationElement> element;
        if (!walker_ || FAILED(automation_->ElementFromPoint(point, element.put()))) return result;
        for (int depth = 0; element && depth < 12; ++depth) {
            if (isAppButton(element.get())) {
                result.target = TaskbarTarget::appButton;
                BSTR name = nullptr;
                element->get_CurrentName(&name);
                result.button.name = textOf(name);
                BSTR automationId = nullptr;
                element->get_CurrentAutomationId(&automationId);
                result.button.window = windowOfButtonId(textOf(automationId));
                result.windows = result.button.window ? 1 : runningWindows(result.button.name);
                element->get_CurrentBoundingRectangle(&result.area);
                result.button.area = result.area;
                result.button.id = runtimeId(element.get());
                return result;
            }
            if (isControl(element.get())) {
                result.target = TaskbarTarget::other;
                element->get_CurrentBoundingRectangle(&result.area);
                return result;
            }
            UIA_HWND window = nullptr;
            element->get_CurrentNativeWindowHandle(&window);
            if (static_cast<HWND>(window) == bar) break;
            winrt::com_ptr<IUIAutomationElement> parent;
            walker_->GetParentElement(element.get(), parent.put());
            element = std::move(parent);
        }
        if (element) result.target = TaskbarTarget::empty;
        return result;
    }

    bool closeFromJumpList(HWND jumpList, const Button& button, POINT point, HWND bar) const {
        const std::wstring app = appNameOf(button.name);
        winrt::com_ptr<IUIAutomationElement> root;
        if (!automation_ || FAILED(automation_->ElementFromHandle(jumpList, root.put())) || !root) return false;
        if (named(root.get(), app).empty()) return false;
        const auto close = named(root.get(), L"Close window");
        if (close.size() != 1) return false;
        winrt::com_ptr<IUnknown> pattern;
        if (FAILED(close.front()->GetCurrentPattern(UIA_InvokePatternId, pattern.put())) || !pattern) return false;
        const auto invoke = pattern.try_as<IUIAutomationInvokePattern>();
        return invoke && hit(point, bar).button.is(button) && GetForegroundWindow() == jumpList &&
               SUCCEEDED(invoke->Invoke());
    }

    void print(IUIAutomationElement* element, int depth) const {
        BSTR type = nullptr, id = nullptr, name = nullptr;
        element->get_CurrentClassName(&type);
        element->get_CurrentAutomationId(&id);
        element->get_CurrentName(&name);
        wprintf(L"%*s%s | %s | %s\n", depth * 2, L"", textOf(type).c_str(), textOf(id).c_str(), textOf(name).c_str());
        winrt::com_ptr<IUIAutomationElement> child;
        walker_->GetFirstChildElement(element, child.put());
        while (child && depth < 12) {
            print(child.get(), depth + 1);
            winrt::com_ptr<IUIAutomationElement> next;
            walker_->GetNextSiblingElement(child.get(), next.put());
            child = std::move(next);
        }
    }

    void printBar(HWND bar) const {
        winrt::com_ptr<IUIAutomationElement> element;
        if (walker_ && SUCCEEDED(automation_->ElementFromHandle(bar, element.put())) && element) print(element.get(), 0);
    }

private:
    std::vector<winrt::com_ptr<IUIAutomationElement>> named(IUIAutomationElement* root, const std::wstring& name) const {
        std::vector<winrt::com_ptr<IUIAutomationElement>> found;
        VARIANT value{};
        value.vt = VT_BSTR;
        value.bstrVal = SysAllocString(name.c_str());
        winrt::com_ptr<IUIAutomationCondition> condition;
        winrt::com_ptr<IUIAutomationElementArray> matches;
        int count = 0;
        if (SUCCEEDED(automation_->CreatePropertyCondition(UIA_NamePropertyId, value, condition.put())) &&
            SUCCEEDED(root->FindAll(TreeScope_Descendants, condition.get(), matches.put())) && matches) {
            matches->get_Length(&count);
        }
        SysFreeString(value.bstrVal);
        for (int i = 0; i < count; ++i) {
            winrt::com_ptr<IUIAutomationElement> element;
            if (SUCCEEDED(matches->GetElement(i, element.put())) && element) found.push_back(std::move(element));
        }
        return found;
    }

    static std::vector<int> runtimeId(IUIAutomationElement* element) {
        SAFEARRAY* array = nullptr;
        std::vector<int> id;
        if (FAILED(element->GetRuntimeId(&array)) || !array) return id;
        LONG first = 0, last = -1;
        SafeArrayGetLBound(array, 1, &first);
        SafeArrayGetUBound(array, 1, &last);
        for (LONG i = first; i <= last; ++i) {
            int part = 0;
            SafeArrayGetElement(array, &i, &part);
            id.push_back(part);
        }
        SafeArrayDestroy(array);
        return id;
    }

    static bool isAppButton(IUIAutomationElement* element) {
        BSTR type = nullptr, id = nullptr;
        element->get_CurrentClassName(&type);
        element->get_CurrentAutomationId(&id);
        const std::wstring className = textOf(type);
        return textOf(id).starts_with(L"Appid:") || className.find(L"TaskListButton") != std::wstring::npos;
    }

    static bool isControl(IUIAutomationElement* element) {
        CONTROLTYPEID type = 0;
        element->get_CurrentControlType(&type);
        for (const CONTROLTYPEID control : {UIA_ButtonControlTypeId, UIA_SplitButtonControlTypeId, UIA_MenuItemControlTypeId,
                                            UIA_ListItemControlTypeId, UIA_EditControlTypeId, UIA_HyperlinkControlTypeId}) {
            if (type == control) return true;
        }
        return false;
    }

    winrt::com_ptr<IUIAutomation> automation_;
    winrt::com_ptr<IUIAutomationTreeWalker> walker_;
};

bool isAppWindow(HWND window) {
    if (!IsWindowVisible(window) || !GetWindowTextLengthW(window)) return false;
    DWORD cloaked = 0;
    DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked));
    if (cloaked) return false;
    const LONG_PTR style = GetWindowLongPtrW(window, GWL_EXSTYLE);
    if (style & WS_EX_APPWINDOW) return true;
    if ((style & (WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE)) || GetWindow(window, GW_OWNER)) return false;
    const std::wstring name = classOf(window);
    return name != L"Progman" && name != L"WorkerW" && name != L"Shell_TrayWnd" && name != L"Shell_SecondaryTrayWnd";
}

std::wstring appOf(HWND window) {
    DWORD processId = 0;
    GetWindowThreadProcessId(window, &processId);
    const winrt::handle process{OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, processId)};
    wchar_t path[MAX_PATH]{};
    DWORD size = ARRAYSIZE(path);
    if (process && QueryFullProcessImageNameW(process.get(), 0, path, &size) &&
        std::wstring_view(path).find(L"ApplicationFrameHost.exe") == std::wstring_view::npos) {
        return path;
    }
    return std::to_wstring(reinterpret_cast<ULONG_PTR>(window));
}

std::vector<AppWindow> appWindows() {
    std::vector<AppWindow> windows;
    EnumWindows(
        [](HWND window, LPARAM result) -> BOOL {
            if (isAppWindow(window)) {
                reinterpret_cast<std::vector<AppWindow>*>(result)->insert(
                    reinterpret_cast<std::vector<AppWindow>*>(result)->begin(), {window, appOf(window)});
            }
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&windows));
    return windows;
}

bool isJumpListHost(HWND window) {
    return appOf(window).ends_with(L"\\ShellExperienceHost.exe");
}

bool isShownOn(HWND window, HWND bar) {
    const DWORD mode = readSetting(kWindowsShownOn);
    const bool mainBar = classOf(bar) == L"Shell_TrayWnd";
    if (mode != kShownWhereOpen && !(mode == kShownOnMainAndWhereOpen && !mainBar)) return true;
    return MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST) == monitorOfTaskbar(bar);
}

class Actions {
public:
    explicit Actions(MouseShortcuts shortcuts) : shortcuts_(shortcuts) {}

    void wheel(const Event& event, TaskbarTarget target) {
        const WheelAction action = wheelAction(shortcuts_, target);
        const int steps = (action == WheelAction::volume ? volumeWheel_ : switchWheel_).add(event.delta);
        for (int i = 0; i < std::abs(steps); ++i) {
            if (action == WheelAction::volume) {
                const WORD key = steps > 0 ? VK_VOLUME_UP : VK_VOLUME_DOWN;
                send({keyInput(key, true), keyInput(key, false)});
            } else if (action == WheelAction::switchWindow) {
                switchWindow(event.bar, steps > 0 ? -1 : 1);
            }
        }
    }

    void close(const Event& event, const Hit& hit, const Inspector& inspector) {
        if (GetTickCount() - event.time > kStaleClickMs) return;
        if (closedAt_ && GetTickCount64() - (GetTickCount() - event.time) < *closedAt_ + kCloseCooldownMs) return;
        POINT cursor{};
        GetCursorPos(&cursor);
        if (!PtInRect(&hit.area, cursor) || !hit.button.is(event.button) || barAt(event.point) != event.bar) return;
        if (hit.windows > 1) {
            send({mouseInput(primaryDown()), mouseInput(primaryUp())});
            return;
        }
        if (const HWND window = event.button.window) {
            if (IsWindow(window) && IsWindowEnabled(window)) PostMessageW(window, WM_SYSCOMMAND, SC_CLOSE, 0);
            closedAt_ = GetTickCount64();
            return;
        }
        if (appNameOf(event.button.name).empty()) return;
        const HWND before = GetForegroundWindow();
        send({moveTo(event.point), mouseInput(secondaryDown()), mouseInput(secondaryUp()), moveTo(cursor)});
        const ULONGLONG deadline = GetTickCount64() + kJumpListWaitMs;
        HWND jumpList = nullptr;
        while (GetTickCount64() < deadline) {
            Sleep(50);
            const HWND foreground = GetForegroundWindow();
            if (foreground == before || !foreground || !isJumpListHost(foreground)) continue;
            jumpList = foreground;
            if (inspector.closeFromJumpList(jumpList, event.button, event.point, event.bar)) {
                closedAt_ = GetTickCount64();
                return;
            }
        }
        closedAt_ = GetTickCount64();
        if (jumpList && GetForegroundWindow() == jumpList) send({keyInput(VK_ESCAPE, true), keyInput(VK_ESCAPE, false)});
    }

    void groupClick(const Event& event, const Hit& hit) const {
        POINT cursor{};
        GetCursorPos(&cursor);
        std::vector<INPUT> inputs{moveTo(event.point), mouseInput(primaryDown()), mouseInput(primaryUp()), moveTo(cursor)};
        if (hit.target == TaskbarTarget::appButton && hit.windows > 1) {
            inputs.insert(inputs.begin(), keyInput(VK_CONTROL, true));
            inputs.push_back(keyInput(VK_CONTROL, false));
        }
        SendInput(static_cast<UINT>(inputs.size()), inputs.data(), sizeof(INPUT));
    }

    void emptyDoubleClick() const {
        if (shortcuts_.doubleClick == DoubleClickAction::showDesktop) {
            send({keyInput(VK_LWIN, true), keyInput('D', true), keyInput('D', false), keyInput(VK_LWIN, false)});
        } else if (shortcuts_.doubleClick == DoubleClickAction::taskManager) {
            ShellExecuteW(nullptr, L"open", L"taskmgr.exe", nullptr, nullptr, SW_SHOWNORMAL);
        }
    }

private:
    void switchWindow(HWND bar, int step) {
        std::vector<AppWindow> shown;
        for (const auto& window : order_.update(appWindows())) {
            if (isShownOn(window.window, bar)) shown.push_back(window);
        }
        HWND current = GetForegroundWindow();
        if (!isAppWindow(current)) current = switched_;
        const HWND next = nextWindow(shown, current, step);
        if (!next) return;
        switched_ = next;
        send({mouseInput(MOUSEEVENTF_MOVE)});
        if (IsIconic(next)) ShowWindowAsync(next, SW_RESTORE);
        const HWND popup = GetLastActivePopup(next);
        SetForegroundWindow(IsWindowVisible(popup) ? popup : next);
    }

    MouseShortcuts shortcuts_;
    WindowOrder order_;
    WheelSteps volumeWheel_;
    WheelSteps switchWheel_;
    HWND switched_{};
    std::optional<ULONGLONG> closedAt_;
};

}

class MouseInput::Session {
public:
    explicit Session(const MouseShortcuts& shortcuts) : shortcuts_(shortcuts) {
        current = this;
        worker_ = std::thread([this] { work(); });
        const winrt::handle ready{CreateEventW(nullptr, TRUE, FALSE, nullptr)};
        hookThread_ = std::thread([this, event = ready.get()] {
            MSG message;
            PeekMessageW(&message, nullptr, 0, 0, PM_NOREMOVE);
            hookThreadId_ = GetCurrentThreadId();
            const HHOOK hook = SetWindowsHookExW(WH_MOUSE_LL, &Session::hookProc, GetModuleHandleW(nullptr), 0);
            SetEvent(event);
            while (GetMessageW(&message, nullptr, 0, 0) > 0) {
                if (!message.hwnd && message.message == kReplayDown) replayPress();
                else DispatchMessageW(&message);
            }
            if (hook) UnhookWindowsHookEx(hook);
        });
        WaitForSingleObject(ready.get(), INFINITE);
    }

    ~Session() {
        PostThreadMessageW(hookThreadId_, WM_QUIT, 0, 0);
        hookThread_.join();
        {
            const std::lock_guard lock(mutex_);
            stopping_ = true;
        }
        wake_.notify_one();
        worker_.join();
        current = nullptr;
    }

    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

private:
    static inline Session* current = nullptr;

    static LRESULT CALLBACK hookProc(int code, WPARAM wParam, LPARAM lParam) {
        const auto& info = *reinterpret_cast<const MSLLHOOKSTRUCT*>(lParam);
        if (code == HC_ACTION && current && info.dwExtraInfo != kOwnInput &&
            (info.dwExtraInfo & kTouchSignatureMask) != kTouchSignature &&
            current->handle(static_cast<UINT>(wParam), info)) {
            return 1;
        }
        return CallNextHookEx(nullptr, code, wParam, lParam);
    }

    void post(const Event& event) {
        {
            const std::lock_guard lock(mutex_);
            queue_.push_back(event);
        }
        wake_.notify_one();
    }

    bool fresh(POINT point) const { return PtInRect(&hit_.area, point) && GetTickCount64() - hitAt_ <= kHitLifetimeMs; }

    Hit cached(const Event& event, bool clicking) {
        std::unique_lock lock(mutex_);
        const bool covered = PtInRect(&hit_.area, event.point);
        if (fresh(event.point)) {
            hover_.reset();
            return hit_;
        }
        const Hit known = covered ? hit_ : Hit{};
        hover_ = event;
        movedAt_ = GetTickCount64();
        urgent_ = clicking;
        wake_.notify_one();
        const auto before = lookups_;
        const auto found = [&] { return lookups_ != before && PtInRect(&hit_.area, event.point); };
        if (clicking && unansweredAt_ != lookups_) {
            if (answered_.wait_for(lock, kClickLookupLimit, found)) return hit_;
            unansweredAt_ = lookups_;
        }
        return known;
    }

    void replayPress() {
        if (!std::exchange(replaying_, false)) return;
        POINT cursor{};
        GetCursorPos(&cursor);
        std::vector<INPUT> inputs{moveTo(leftAt_), mouseInput(primaryDown()), moveTo(cursor)};
        if (std::exchange(releasedEarly_, false)) inputs.push_back(mouseInput(primaryUp()));
        SendInput(static_cast<UINT>(inputs.size()), inputs.data(), sizeof(INPUT));
    }

    bool handle(UINT message, const MSLLHOOKSTRUCT& info) {
        const bool swapped = buttonsSwapped();
        const UINT down = swapped ? WM_RBUTTONDOWN : WM_LBUTTONDOWN;
        const UINT up = swapped ? WM_RBUTTONUP : WM_LBUTTONUP;
        Event event{Kind::hover, info.pt, nullptr, 0, info.time};

        if (message == up && replaying_) {
            releasedEarly_ = true;
            return true;
        }
        if (message == up && leftHeld_) {
            leftHeld_ = false;
            event.kind = Kind::groupClick;
            event.point = leftAt_;
            event.bar = leftBar_;
            post(event);
            return true;
        }
        if (message == WM_MBUTTONUP && middleBar_) {
            event.kind = Kind::middleClick;
            event.bar = std::exchange(middleBar_, nullptr);
            event.point = middleAt_;
            event.button = std::exchange(middleButton_, {});
            post(event);
            return true;
        }
        if (message == WM_MOUSEMOVE && leftHeld_) {
            if (std::abs(info.pt.x - leftAt_.x) >= GetSystemMetrics(SM_CXDRAG) ||
                std::abs(info.pt.y - leftAt_.y) >= GetSystemMetrics(SM_CYDRAG)) {
                leftHeld_ = false;
                if (info.time - leftTime_ <= kDragStartLimitMs) {
                    replaying_ = true;
                    PostThreadMessageW(hookThreadId_, kReplayDown, 0, 0);
                }
            }
            return false;
        }
        if (message != WM_MOUSEMOVE && message != WM_MOUSEWHEEL && message != down && message != WM_MBUTTONDOWN) return false;

        if (message == down) leftHeld_ = false;
        event.bar = barAt(info.pt);
        if (!event.bar) return false;
        const bool needsButtons = shortcuts_.middleClickClose || shortcuts_.cycleGroup || shortcuts_.scrollSwitch;
        const bool clicking = (message == down && shortcuts_.cycleGroup) ||
                              (message == WM_MBUTTONDOWN && shortcuts_.middleClickClose) ||
                              (message == WM_MOUSEWHEEL && shortcuts_.scrollSwitch);
        const Hit hit = needsButtons ? cached(event, clicking) : Hit{};

        if (message == WM_MOUSEWHEEL) {
            if (wheelAction(shortcuts_, hit.target) == WheelAction::passThrough) return false;
            event.kind = Kind::wheel;
            event.delta = GET_WHEEL_DELTA_WPARAM(info.mouseData);
            post(event);
            return true;
        }
        if (message == WM_MBUTTONDOWN && shortcuts_.middleClickClose && hit.target == TaskbarTarget::appButton &&
            hit.windows) {
            middleBar_ = event.bar;
            middleAt_ = info.pt;
            middleButton_ = hit.button;
            event.kind = Kind::middlePress;
            event.button = hit.button;
            post(event);
            return true;
        }
        if (message == down) {
            const bool modified = GetAsyncKeyState(VK_CONTROL) < 0 || GetAsyncKeyState(VK_SHIFT) < 0 ||
                                  GetAsyncKeyState(VK_MENU) < 0;
            if (shortcuts_.cycleGroup && !modified && hit.target == TaskbarTarget::appButton && hit.windows > 1) {
                leftHeld_ = true;
                leftAt_ = info.pt;
                leftBar_ = event.bar;
                leftTime_ = info.time;
                return true;
            }
            if (shortcuts_.doubleClick != DoubleClickAction::none) {
                event.kind = Kind::emptyClick;
                post(event);
            }
        }
        return false;
    }

    void work() try {
        winrt::init_apartment();
        const Inspector inspector;
        Actions actions(shortcuts_);
        DoubleClick clicks;
        while (const auto event = next()) run(*event, inspector, actions, clicks);
    } catch (...) {
    }

    std::optional<Event> next() {
        std::unique_lock lock(mutex_);
        while (!stopping_) {
            if (!queue_.empty()) {
                Event event = std::move(queue_.front());
                queue_.pop_front();
                return event;
            }
            if (!hover_) {
                wake_.wait(lock);
                continue;
            }
            const ULONGLONG now = GetTickCount64();
            if (urgent_ || now >= movedAt_ + kRestMs) {
                urgent_ = false;
                return std::exchange(hover_, std::nullopt);
            }
            wake_.wait_for(lock, std::chrono::milliseconds(movedAt_ + kRestMs - now));
        }
        return std::nullopt;
    }

    Hit inspect(const Event& event, const Inspector& inspector) {
        if (event.kind == Kind::wheel) {
            const std::lock_guard lock(mutex_);
            const bool onElement = hit_.target == TaskbarTarget::appButton || hit_.target == TaskbarTarget::other;
            const bool unmoved = event.point.x == hitPoint_.x && event.point.y == hitPoint_.y;
            if (fresh(event.point) && (onElement || unmoved)) return hit_;
        }
        const Hit hit = inspector.hit(event.point, event.bar ? event.bar : barAt(event.point));
        {
            const std::lock_guard lock(mutex_);
            hit_ = hit;
            hitPoint_ = event.point;
            hitAt_ = GetTickCount64();
            ++lookups_;
        }
        answered_.notify_all();
        return hit;
    }

    void run(const Event& event, const Inspector& inspector, Actions& actions, DoubleClick& clicks) {
        if (event.kind == Kind::emptyClick &&
            !clicks.click(event.point, event.time, GetDoubleClickTime(),
                          {GetSystemMetrics(SM_CXDOUBLECLK), GetSystemMetrics(SM_CYDOUBLECLK)})) {
            return;
        }
        if (event.kind == Kind::wheel && !shortcuts_.scrollSwitch) {
            actions.wheel(event, TaskbarTarget::unknown);
            return;
        }
        if (event.kind == Kind::hover && barAt(event.point) != event.bar) return;
        const Hit hit = inspect(event, inspector);
        if (event.kind == Kind::wheel) actions.wheel(event, hit.target);
        if (event.kind == Kind::middlePress) {
            pressed_ = GetTickCount() - event.time <= kStaleClickMs ? hit.button : Button{};
        }
        if (event.kind == Kind::middleClick) {
            if (std::exchange(pressed_, {}).is(event.button)) actions.close(event, hit, inspector);
            const std::lock_guard lock(mutex_);
            hitAt_ = 0;
        }
        if (event.kind == Kind::groupClick) actions.groupClick(event, hit);
        if (event.kind == Kind::emptyClick && hit.target == TaskbarTarget::empty) actions.emptyDoubleClick();
    }

    const MouseShortcuts shortcuts_;
    bool leftHeld_ = false;
    POINT leftAt_{};
    HWND leftBar_{};
    DWORD leftTime_ = 0;
    bool replaying_ = false;
    bool releasedEarly_ = false;
    HWND middleBar_{};
    POINT middleAt_{};
    Button middleButton_;
    Button pressed_;

    std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<Event> queue_;
    std::optional<Event> hover_;
    ULONGLONG movedAt_ = 0;
    bool urgent_ = false;
    std::condition_variable answered_;
    unsigned lookups_ = 0;
    std::optional<unsigned> unansweredAt_;
    bool stopping_ = false;
    Hit hit_;
    POINT hitPoint_{};
    ULONGLONG hitAt_ = 0;

    DWORD hookThreadId_ = 0;
    std::thread hookThread_;
    std::thread worker_;
};

MouseInput::MouseInput() = default;
MouseInput::~MouseInput() = default;

void MouseInput::set(const MouseShortcuts& shortcuts) {
    if (shortcuts == shortcuts_) return;
    shortcuts_ = shortcuts;
    session_.reset();
    if (shortcuts.any()) session_ = std::make_unique<Session>(shortcuts);
}

void printTaskbarElements() {
    setlocale(LC_CTYPE, ".UTF-8");
    const Inspector inspector;
    for (const wchar_t* name : {L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd"}) {
        HWND bar = nullptr;
        while ((bar = FindWindowExW(nullptr, bar, name, nullptr)) != nullptr) inspector.printBar(bar);
    }
}
