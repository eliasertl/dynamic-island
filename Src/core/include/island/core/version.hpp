#pragma once

#include <string_view>

namespace island::core {

/// App version from the root VERSION file (generated at configure time).
std::string_view version();

} // namespace island::core
