#pragma once

#include <string>
#include <string_view>

namespace island::core {

/// Convert UTF-8 text to UTF-16. Returns an empty string on invalid input.
std::wstring utf8_to_wide(std::string_view text);

/// Convert UTF-16 text to UTF-8.
std::string wide_to_utf8(std::wstring_view text);

} // namespace island::core
