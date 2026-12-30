#pragma once

#include <filesystem>
#include <string>

namespace island::platform {

/// Blocking HTTP GET over WinHTTP (TLS enabled, 10 s connect and receive timeouts).
/// Only for use on worker threads. Returns false and fills error on failure.
bool http_get(const std::wstring& url, std::string& body, std::string& error);

/// Stream an HTTP(S) GET body into dest_file (parent folders are created, a partial file is
/// removed on failure). Fails when the response is not 200, when the body is smaller than
/// min_bytes or larger than max_bytes, or on any network error. Blocking; worker threads only.
bool http_download(const std::wstring& url, const std::filesystem::path& dest_file,
                   unsigned long long min_bytes, unsigned long long max_bytes, std::string& error);

} // namespace island::platform
