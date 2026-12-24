#include "app/releases.h"

#include <windows.h>
#include <winhttp.h>

#include <memory>

namespace {

constexpr wchar_t kHost[] = L"api.github.com";
constexpr wchar_t kPath[] = L"/repos/roger-y-zhu/sashbar/releases?per_page=20";
constexpr int kTimeoutMs = 10000;
constexpr size_t kMaxBytes = 1 << 20;

struct Close {
    void operator()(HINTERNET handle) const { WinHttpCloseHandle(handle); }
};
using Handle = std::unique_ptr<void, Close>;

}

std::optional<std::string> downloadReleases() {
    const Handle session{WinHttpOpen(L"Sashbar", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
                                     WINHTTP_NO_PROXY_BYPASS, 0)};
    if (!session) return std::nullopt;
    WinHttpSetTimeouts(session.get(), kTimeoutMs, kTimeoutMs, kTimeoutMs, kTimeoutMs);
    const Handle connection{WinHttpConnect(session.get(), kHost, INTERNET_DEFAULT_HTTPS_PORT, 0)};
    if (!connection) return std::nullopt;
    const Handle request{WinHttpOpenRequest(connection.get(), L"GET", kPath, nullptr, WINHTTP_NO_REFERER,
                                            WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE)};
    if (!request || !WinHttpSendRequest(request.get(), L"Accept: application/vnd.github+json", static_cast<DWORD>(-1),
                                        WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(request.get(), nullptr)) {
        return std::nullopt;
    }
    DWORD status = 0;
    DWORD size = sizeof(status);
    if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX) ||
        status != HTTP_STATUS_OK) {
        return std::nullopt;
    }
    std::string body;
    char buffer[8192];
    for (DWORD read = 0;; body.append(buffer, read)) {
        if (!WinHttpReadData(request.get(), buffer, sizeof(buffer), &read) || body.size() > kMaxBytes) return std::nullopt;
        if (read == 0) return body;
    }
}
