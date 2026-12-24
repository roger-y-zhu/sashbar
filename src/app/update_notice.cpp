#include "app/update_notice.h"

#include <shellapi.h>
#include <winrt/base.h>

#include <algorithm>
#include <atomic>
#include <thread>

#include "app/releases.h"
#include "app/resource.h"

namespace {

constexpr ULONGLONG kDayMs = 24 * 60 * 60 * 1000;
constexpr ULONGLONG kFirstRetryMs = 15 * 60 * 1000;
constexpr ULONGLONG kWakeMs = 60 * 60 * 1000;
constexpr int kMaxDoublings = 7;

}

struct UpdateNotice::Download {
    std::atomic<bool> finished = false;
    std::optional<std::string> releases;
};

void UpdateNotice::supported(const std::string& build) {
    notNeeded();
    if (!build.empty()) save({build, {}, {}, {}});
}

void UpdateNotice::blocked(const std::string& build) {
    if (build != build_) {
        build_ = build;
        fix_ = rememberedFix();
        download_.reset();
        due_ = 0;
        failures_ = 0;
    }
    active_ = true;
    describe();
    if (build_.empty()) return;
    announce();
    schedule();
}

void UpdateNotice::notNeeded() {
    active_ = false;
    KillTimer(window_, kUpdateTimer);
}

bool UpdateNotice::handle(UINT message, WPARAM wParam) {
    if (message == WM_TIMER && wParam == kUpdateTimer && active_) {
        if (GetTickCount64() >= due_) check();
        else schedule();
    }
    return message == kReleasesMessage && checked();
}

void UpdateNotice::openFix() const {
    if (const auto release = fix()) {
        ShellExecuteW(nullptr, L"open", release->page.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
}

std::optional<Release> UpdateNotice::rememberedFix() const {
    const auto version = parseVersion(history_.announcedVersion);
    if (history_.blockedBuild != build_ || !version || *version <= kAppVersion || !isReleasePage(history_.announcedPage)) {
        return std::nullopt;
    }
    return Release{history_.announcedVersion, history_.announcedPage};
}

void UpdateNotice::schedule() {
    if (download_) return;
    const ULONGLONG now = GetTickCount64();
    const ULONGLONG wait = due_ > now ? std::min(due_ - now, kWakeMs) : 0;
    SetTimer(window_, kUpdateTimer, static_cast<UINT>(wait), nullptr);
}

void UpdateNotice::check() {
    KillTimer(window_, kUpdateTimer);
    if (download_) return;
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
    if (download->releases) {
        failures_ = 0;
        due_ = GetTickCount64() + kDayMs;
        fix_ = findFix(*download->releases, kAppVersion, build_);
        if (!fix_) {
            NoticeHistory next = history_;
            next.announcedVersion.clear();
            next.announcedPage.clear();
            save(next);
        }
    } else {
        due_ = GetTickCount64() + std::min(kFirstRetryMs << std::min(failures_, kMaxDoublings), kDayMs);
        ++failures_;
    }
    if (!active_) return false;
    describe();
    announce();
    schedule();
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
        next.announcedPage = fix_->page;
    } else if (!fix_ && build_ != history_.blockedBuild) {
        if (!notify(L"Your custom taskbar layout is not in use", status_)) return;
        next.announcedVersion.clear();
        next.announcedPage.clear();
    } else {
        return;
    }
    next.blockedBuild = build_;
    save(next);
}

void UpdateNotice::save(const NoticeHistory& next) {
    if (next == history_) return;
    history_ = next;
    writeNoticeHistory(history_);
}

bool UpdateNotice::notify(const wchar_t* title, const std::wstring& text) const {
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
        status_ = L"Unavailable. A Windows update switched off custom widths, separate positions, separate combining, "
                  L"mouse shortcuts, hiding on the sides or top and some extras. The other settings still work. Sashbar will tell you when a new version fixes this.";
    } else {
        status_ = L"Unavailable. Sashbar does not support this version of Windows yet, so custom widths, separate "
                  L"positions, separate combining, mouse shortcuts, hiding on the sides or top and some extras are off. The other settings still work.";
    }
}
