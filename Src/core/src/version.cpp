#include "island/core/version.hpp"

#include "island/core/version_generated.hpp"

namespace island::core {

std::string_view version() {
    return ISLAND_VERSION;
}

} // namespace island::core
