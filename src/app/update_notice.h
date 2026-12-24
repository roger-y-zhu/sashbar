#pragma once
#include <windows.h>

#include <memory>
#include <optional>
#include <string>

#include "core/update_notice.h"

inline constexpr Version kAppVersion{VERSION_MAJOR, VERSION_MINOR, VERSION_PATCH};

class UpdateNotice {
public:
    void setWindow(HWND window) { window_ = window; }
    void supported(const std::string& build);
    void blocked(const std::string& build);
    void notNeeded();
    bool handle(UINT message, WPARAM wParam);
    const wchar_t* status() const { return status_.c_str(); }
    const std::optional<Release>& fix() const { return fix_; }
    void openFix() const;

private:
    struct Download;

    void check();
    bool checked();
    void announce();
    bool notify(const wchar_t* title, const std::wstring& text) const;
    void describe();

    HWND window_{};
    NoticeHistory history_ = readNoticeHistory();
    std::string build_;
    std::optional<Release> fix_;
    std::shared_ptr<Download> download_;
    std::wstring status_;
};
