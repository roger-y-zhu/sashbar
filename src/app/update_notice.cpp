#include "app/update_notice.h"

#include <shellapi.h>
#include <winrt/base.h>

#include <atomic>
#include <thread>

#include "app/releases.h"
#include "app/resource.h"
#include "app/settings_window.h"

namespace {

constexpr UINT kDailyMs = 24 * 60 * 60 * 1000;
constexpr UINT kRetryMs = 15 * 60 * 1000;

}

struct UpdateNotice::Download {
    std::atomic<bool> finished = false;
    std::optional<std::string> releases;
};

void UpdateNotice::supported(const std::string& build) {
    notNeeded();
    const NoticeHistory next{build, {}, {}};
    if (build.empty() || next == history_) return;
    history_ = next;
    writeNoticeHistory(history_);
}

void UpdateNotice::blocked(const std::string& build) {
    if (build != build_) {
        notNeeded();
        build_ = build;
        if (!build_.empty()) SetTimer(window_, kUpdateTimer, 0, nullptr);
    }
    describe();
    if (!build_.empty()) announce();
}

void UpdateNotice::notNeeded() {
    KillTimer(window_, kUpdateTimer);
    build_.clear();
    fix_.reset();
    download_.reset();
}

bool UpdateNotice::handle(UINT message, WPARAM wParam) {
    if (message == WM_TIMER && wParam == kUpdateTimer) check();
    return message == kReleasesMessage && checked();
}

void UpdateNotice::openFix() const {
    if (fix_) ShellExecuteW(nullptr, L"open", fix_->page.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

void UpdateNotice::check() {
    SetTimer(window_, kUpdateTimer, kDailyMs, nullptr);
    download_ = std::make_shared<Download>();
    std::thread([download = download_, window = window_] {
        try {
            download->releases = downloadReleases();
        } catch (const std::exception&) {
        }
        download->finished = true;
        PostMessageW(window, kReleasesMessage, 0, 0);
    }).detach();
}

bool UpdateNotice::checked() {
    if (!download_ || !download_->finished) return false;
    const auto download = std::move(download_);
    if (!download->releases) {
        SetTimer(window_, kUpdateTimer, kRetryMs, nullptr);
        return false;
    }
    fix_ = findFix(*download->releases, kAppVersion, build_);
    describe();
    announce();
    return true;
}

void UpdateNotice::announce() {
    NoticeHistory next = history_;
    if (fix_ && fix_->version != history_.announcedVersion) {
        if (!notify(L"Sashbar update available",
                    L"Sashbar " + fix_->version + L" supports your taskbar again. Select to download it.")) {
            return;
        }
        next.announcedVersion = fix_->version;
        next.blockedBuild = build_;
    } else if (!fix_ && build_ != history_.blockedBuild) {
        if (!notify(L"Your custom taskbar layout is not in use", status_)) return;
        next.blockedBuild = build_;
        next.announcedVersion.clear();
    } else {
        return;
    }
    history_ = next;
    writeNoticeHistory(history_);
}

bool UpdateNotice::notify(const wchar_t* title, const std::wstring& text) const {
    if (settingsOpen()) return true;
    NOTIFYICONDATAW icon{sizeof(icon)};
    icon.hWnd = window_;
    icon.uID = kTrayIconId;
    icon.uFlags = NIF_INFO | NIF_SHOWTIP;
    icon.dwInfoFlags = NIIF_INFO;
    wcsncpy_s(icon.szInfoTitle, title, _TRUNCATE);
    wcsncpy_s(icon.szInfo, text.c_str(), _TRUNCATE);
    return Shell_NotifyIconW(NIM_MODIFY, &icon);
}

void UpdateNotice::describe() {
    const bool updated = !history_.workingBuild.empty() && history_.workingBuild != build_;
    if (fix_) {
        status_ = L"Unavailable. Sashbar " + fix_->version +
                  L" supports your taskbar. To get it, right-click the Sashbar icon near the clock.";
    } else if (updated) {
        status_ = L"Unavailable. A Windows update switched off custom widths and separate positions. The other settings "
                  L"still work. Sashbar will tell you when a new version fixes this.";
    } else {
        status_ = L"Unavailable. Sashbar does not support this version of Windows yet, so custom widths and separate "
                  L"positions are off. The other settings still work.";
    }
}
