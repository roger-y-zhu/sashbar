#include "core/update_notice.h"

#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>

#include <cwchar>

using namespace winrt::Windows::Data::Json;

namespace {

constexpr std::wstring_view kReleasePages = L"https://github.com/roger-y-zhu/sashbar/releases/";
constexpr wchar_t kNoticesKey[] = L"Software\\Sashbar\\Notices";
constexpr wchar_t kWorkingBuild[] = L"WorkingBuild";
constexpr wchar_t kBlockedBuild[] = L"BlockedBuild";
constexpr wchar_t kAnnouncedVersion[] = L"AnnouncedVersion";
constexpr wchar_t kAnnouncedPage[] = L"AnnouncedPage";
bool listsBuild(std::string_view notes, std::string_view identity) {
    const std::string line = supportedBuildLine(identity);
    for (size_t at = notes.find(line); at != std::string_view::npos; at = notes.find(line, at + 1)) {
        const size_t newline = notes.rfind('\n', at);
        const size_t start = newline == std::string_view::npos ? 0 : newline + 1;
        const std::string_view marker = notes.substr(start, at - start);
        const size_t end = notes.find_first_not_of(" \t\r", at + line.size());
        if ((marker.empty() || marker == "- " || marker == "* ") && (end == std::string_view::npos || notes[end] == '\n')) {
            return true;
        }
    }
    return false;
}

std::wstring readText(HKEY user, const wchar_t* name) {
    wchar_t text[128]{};
    DWORD size = sizeof(text);
    return RegGetValueW(user, kNoticesKey, name, RRF_RT_REG_SZ, nullptr, text, &size) == ERROR_SUCCESS ? text : L"";
}

void writeText(HKEY user, const wchar_t* name, const std::wstring& text) {
    RegSetKeyValueW(user, kNoticesKey, name, REG_SZ, text.c_str(), static_cast<DWORD>((text.size() + 1) * sizeof(wchar_t)));
}

}

std::optional<Version> parseVersion(std::wstring_view text) {
    if (text.starts_with(L'v')) text.remove_prefix(1);
    const std::wstring copy(text);
    Version version{};
    int length = 0;
    if (swscanf_s(copy.c_str(), L"%d.%d.%d%n", &version[0], &version[1], &version[2], &length) != 3 ||
        static_cast<size_t>(length) != copy.size()) {
        return std::nullopt;
    }
    return version;
}

bool isReleasePage(std::wstring_view page) {
    return page.starts_with(kReleasePages);
}

std::string supportedBuildLine(std::string_view identity) {
    return "Taskbar build: " + std::string(identity);
}

std::optional<Release> findFix(std::string_view releasesJson, const Version& current, std::string_view identity) try {
    std::optional<Release> fix;
    if (identity.empty()) return fix;
    Version newest = current;
    for (const auto& value : JsonArray::Parse(winrt::to_hstring(releasesJson))) {
        const auto release = value.GetObject();
        if (release.GetNamedBoolean(L"draft", false)) continue;
        const std::wstring tag{release.GetNamedString(L"tag_name", L"")};
        const std::wstring page{release.GetNamedString(L"html_url", L"")};
        const auto version = parseVersion(tag);
        if (!version || *version <= newest || !isReleasePage(page)) continue;
        const auto body = release.GetNamedValue(L"body", JsonValue::CreateNullValue());
        if (body.ValueType() != JsonValueType::String || !listsBuild(winrt::to_string(body.GetString()), identity)) continue;
        newest = *version;
        fix = Release{tag.substr(tag.starts_with(L'v') ? 1 : 0), page};
    }
    return fix;
} catch (const winrt::hresult_error&) {
    return std::nullopt;
}

NoticeHistory readNoticeHistory(HKEY user) {
    return {winrt::to_string(readText(user, kWorkingBuild)), winrt::to_string(readText(user, kBlockedBuild)),
            readText(user, kAnnouncedVersion), readText(user, kAnnouncedPage)};
}

void writeNoticeHistory(const NoticeHistory& history, HKEY user) {
    writeText(user, kWorkingBuild, std::wstring(winrt::to_hstring(history.workingBuild)));
    writeText(user, kBlockedBuild, std::wstring(winrt::to_hstring(history.blockedBuild)));
    writeText(user, kAnnouncedVersion, history.announcedVersion);
    writeText(user, kAnnouncedPage, history.announcedPage);
}
