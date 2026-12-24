#pragma once
#include <windows.h>

#include <array>
#include <optional>
#include <string>
#include <string_view>

using Version = std::array<int, 3>;

struct Release {
    std::wstring version;
    std::wstring page;
};

struct NoticeHistory {
    std::string workingBuild;
    std::string blockedBuild;
    std::wstring announcedVersion;

    bool operator==(const NoticeHistory&) const = default;
};

std::optional<Version> parseVersion(std::wstring_view text);
std::string supportedBuildLine(std::string_view identity);
std::optional<Release> findFix(std::string_view releasesJson, const Version& current, std::string_view identity);
NoticeHistory readNoticeHistory(HKEY user = HKEY_CURRENT_USER);
void writeNoticeHistory(const NoticeHistory& history, HKEY user = HKEY_CURRENT_USER);
