#include "island/core/version.hpp"

#include <catch2/catch_test_macros.hpp>

#include <fstream>
#include <sstream>
#include <string>

namespace {

std::string read_text(const std::string& path) {
    std::ifstream stream(path, std::ios::binary);
    std::ostringstream buffer;
    buffer << stream.rdbuf();
    std::string text = buffer.str();
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r' || text.back() == ' ')) {
        text.pop_back();
    }
    return text;
}

} // namespace

TEST_CASE("version comes from the VERSION file", "[core][version]") {
    const std::string file_version = read_text(std::string(ISLAND_SOURCE_DIR) + "/VERSION");
    REQUIRE(island::core::version() == file_version);
    const std::string text(island::core::version());
    int dots = 0;
    for (const char c : text) {
        REQUIRE((c == '.' || (c >= '0' && c <= '9')));
        if (c == '.') {
            ++dots;
        }
    }
    REQUIRE(dots == 2);
}
