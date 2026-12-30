#include "island/platform/http.hpp"

#include "island/core/paths.hpp"

#include <windows.h>
#include <winhttp.h>

#include <fstream>
#include <string>
#include <vector>

namespace island::platform {

bool http_get(const std::wstring& url, std::string& body, std::string& error) {
    body.clear();
    URL_COMPONENTS parts{};
    parts.dwStructSize = sizeof(parts);
    wchar_t host[256]{};
    wchar_t path[2048]{};
    parts.lpszHostName = host;
    parts.dwHostNameLength = static_cast<DWORD>(std::size(host));
    parts.lpszUrlPath = path;
    parts.dwUrlPathLength = static_cast<DWORD>(std::size(path));
    if (!WinHttpCrackUrl(url.c_str(), static_cast<DWORD>(url.size()), 0, &parts)) {
        error = "invalid URL";
        return false;
    }

    HINTERNET session = WinHttpOpen(L"dynamic-island/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (session == nullptr) {
        error = "WinHttpOpen failed";
        return false;
    }
    WinHttpSetTimeouts(session, 10000, 10000, 10000, 10000);

    bool ok = false;
    HINTERNET connect = WinHttpConnect(session, host, parts.nPort, 0);
    if (connect == nullptr) {
        error = "connection failed";
    } else {
        const DWORD flags = parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0;
        HINTERNET request = WinHttpOpenRequest(connect, L"GET", path, nullptr, WINHTTP_NO_REFERER,
                                               WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
        if (request == nullptr) {
            error = "request setup failed";
        } else {
            const wchar_t* headers = L"Accept: application/json\r\nUser-Agent: dynamic-island\r\n";
            if (!WinHttpSendRequest(request, headers, static_cast<DWORD>(-1L),
                                    WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
                !WinHttpReceiveResponse(request, nullptr)) {
                error = "request failed (error " + std::to_string(GetLastError()) + ")";
            } else {
                DWORD status = 0;
                DWORD status_size = sizeof(status);
                WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                    WINHTTP_HEADER_NAME_BY_INDEX, &status, &status_size,
                                    WINHTTP_NO_HEADER_INDEX);
                if (status < 200 || status >= 300) {
                    error = "HTTP status " + std::to_string(status);
                } else {
                    ok = true;
                    for (;;) {
                        DWORD available = 0;
                        if (!WinHttpQueryDataAvailable(request, &available) || available == 0) {
                            break;
                        }
                        std::string chunk(available, '\0');
                        DWORD read = 0;
                        if (!WinHttpReadData(request, chunk.data(), available, &read)) {
                            ok = false;
                            error = "read failed";
                            break;
                        }
                        chunk.resize(read);
                        body += chunk;
                    }
                }
            }
            WinHttpCloseHandle(request);
        }
        WinHttpCloseHandle(connect);
    }
    WinHttpCloseHandle(session);
    return ok;
}

bool http_download(const std::wstring& url, const std::filesystem::path& dest_file,
                   unsigned long long min_bytes, unsigned long long max_bytes, std::string& error) {
    error.clear();
    URL_COMPONENTS parts{};
    parts.dwStructSize = sizeof(parts);
    wchar_t host[256]{};
    wchar_t path[4096]{};
    parts.lpszHostName = host;
    parts.dwHostNameLength = static_cast<DWORD>(std::size(host));
    parts.lpszUrlPath = path;
    parts.dwUrlPathLength = static_cast<DWORD>(std::size(path));
    if (!WinHttpCrackUrl(url.c_str(), static_cast<DWORD>(url.size()), 0, &parts)) {
        error = "invalid URL";
        return false;
    }

    if (dest_file.has_parent_path()) {
        std::string dir_error;
        if (!core::ensure_directory(dest_file.parent_path(), dir_error)) {
            error = dir_error;
            return false;
        }
    }
    std::error_code ec;
    std::filesystem::remove(dest_file, ec);
    std::ofstream out(dest_file, std::ios::binary | std::ios::trunc);
    if (!out) {
        error = "cannot write '" + core::to_utf8(dest_file) + "'";
        return false;
    }

    HINTERNET session = WinHttpOpen(L"dynamic-island/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (session == nullptr) {
        error = "WinHttpOpen failed";
        return false;
    }
    WinHttpSetTimeouts(session, 20000, 20000, 20000, 20000);

    bool ok = false;
    unsigned long long total = 0;
    HINTERNET connect = WinHttpConnect(session, host, parts.nPort, 0);
    if (connect == nullptr) {
        error = "connection failed";
    } else {
        const DWORD flags = parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0;
        HINTERNET request = WinHttpOpenRequest(connect, L"GET", path, nullptr, WINHTTP_NO_REFERER,
                                               WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
        if (request == nullptr) {
            error = "request setup failed";
        } else {
            DWORD redirects = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
            WinHttpSetOption(request, WINHTTP_OPTION_REDIRECT_POLICY, &redirects,
                             sizeof(redirects));
            const wchar_t* headers =
                L"Accept: application/octet-stream\r\nUser-Agent: dynamic-island\r\n";
            if (!WinHttpSendRequest(request, headers, static_cast<DWORD>(-1L),
                                    WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
                !WinHttpReceiveResponse(request, nullptr)) {
                error = "download failed (error " + std::to_string(GetLastError()) + ")";
            } else {
                DWORD status = 0;
                DWORD status_size = sizeof(status);
                WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                    WINHTTP_HEADER_NAME_BY_INDEX, &status, &status_size,
                                    WINHTTP_NO_HEADER_INDEX);
                if (status != 200) {
                    error = "HTTP status " + std::to_string(status);
                } else {
                    ok = true;
                    for (;;) {
                        DWORD available = 0;
                        if (!WinHttpQueryDataAvailable(request, &available)) {
                            ok = false;
                            error = "download failed";
                            break;
                        }
                        if (available == 0) {
                            break;
                        }
                        std::string chunk(available, '\0');
                        DWORD read = 0;
                        if (!WinHttpReadData(request, chunk.data(), available, &read)) {
                            ok = false;
                            error = "download failed";
                            break;
                        }
                        if (read == 0) {
                            break;
                        }
                        total += read;
                        if (max_bytes > 0 && total > max_bytes) {
                            ok = false;
                            error = "file too large";
                            break;
                        }
                        out.write(chunk.data(), static_cast<std::streamsize>(read));
                        if (!out) {
                            ok = false;
                            error = "cannot write '" + core::to_utf8(dest_file) + "'";
                            break;
                        }
                    }
                }
            }
            WinHttpCloseHandle(request);
        }
        WinHttpCloseHandle(connect);
    }
    WinHttpCloseHandle(session);
    out.close();
    if (ok && total < min_bytes) {
        ok = false;
        error = "file too small";
    }
    if (!ok) {
        std::filesystem::remove(dest_file, ec);
    }
    return ok;
}

} // namespace island::platform
