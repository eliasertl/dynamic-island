#pragma once

#include <string>

namespace island::platform {

/// Blocking HTTP GET over WinHTTP (TLS enabled, 10 s connect and receive timeouts).
/// Only for use on worker threads. Returns false and fills error on failure.
bool http_get(const std::wstring& url, std::string& body, std::string& error);

} // namespace island::platform
