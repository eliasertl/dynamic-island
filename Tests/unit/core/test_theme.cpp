#include "island/core/theme.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <fstream>
#include <sstream>
#include <string>

namespace {

std::string read_text(const std::string& path) {
    std::ifstream stream(path, std::ios::binary);
    std::ostringstream buffer;
    buffer << stream.rdbuf();
    return buffer.str();
}

std::string replace_once(std::string text, const std::string& from, const std::string& to) {
    const std::size_t position = text.find(from);
    if (position != std::string::npos) {
        text.replace(position, from.size(), to);
    }
    return text;
}

} // namespace

TEST_CASE("shipped default theme matches the built-in fallback", "[core][theme]") {
    const std::string text =
        read_text(std::string(ISLAND_SOURCE_DIR) + "/Assets/themes/default.json");
    REQUIRE_FALSE(text.empty());
    const island::core::ThemeResult result = island::core::parse_theme(text);
    REQUIRE(result.ok);
    REQUIRE(island::core::themes_equal(result.theme, island::core::default_theme()));
    REQUIRE(result.theme.radius.island == Catch::Approx(16.0f));
    REQUIRE(result.theme.radius.bar == Catch::Approx(0.0f));
    REQUIRE(result.theme.typography.title_size == Catch::Approx(13.0f));
    REQUIRE(result.theme.squircle_exponent == Catch::Approx(4.0f));
    REQUIRE(result.theme.glass.strength == Catch::Approx(0.35f));
    REQUIRE(result.theme.spacing.xxl == Catch::Approx(32.0f));
}

TEST_CASE("theme fixture parses tokens", "[core][theme]") {
    const std::string text =
        read_text(std::string(ISLAND_SOURCE_DIR) + "/Tests/fixtures/theme.json");
    const island::core::ThemeResult result = island::core::parse_theme(text);
    REQUIRE(result.ok);
    REQUIRE(result.theme.name == "Fixture");
    REQUIRE(result.theme.radius.island == Catch::Approx(18.0f));
    REQUIRE(result.theme.typography.family == "Segoe UI");
    REQUIRE(result.theme.typography.caption_size == Catch::Approx(11.0f));
    REQUIRE(result.theme.glass.blur_radius == Catch::Approx(14.0f));
    REQUIRE(result.theme.colors(true).surface.r == Catch::Approx(0.0f));
    REQUIRE(result.theme.colors(false).surface.a == Catch::Approx(1.0f));
}

TEST_CASE("bad themes are rejected", "[core][theme]") {
    const std::string valid =
        read_text(std::string(ISLAND_SOURCE_DIR) + "/Assets/themes/default.json");

    SECTION("not JSON") {
        REQUIRE_FALSE(island::core::parse_theme("{ broken").ok);
    }
    SECTION("missing token") {
        const std::string broken = replace_once(valid, R"("radiusIsland": 16,)", "");
        const island::core::ThemeResult result = island::core::parse_theme(broken);
        REQUIRE_FALSE(result.ok);
        REQUIRE(result.error.find("radiusIsland") != std::string::npos);
    }
    SECTION("spacing outside the harmonic scale") {
        const std::string broken = replace_once(valid, R"("xs": 4)", R"("xs": 5)");
        REQUIRE_FALSE(island::core::parse_theme(broken).ok);
    }
    SECTION("bad color") {
        const std::string broken = replace_once(valid, R"("#1C1C1E")", R"("nope")");
        REQUIRE_FALSE(island::core::parse_theme(broken).ok);
    }
    SECTION("text below 11 px") {
        const std::string broken =
            replace_once(valid, R"("captionSize": 11)", R"("captionSize": 9)");
        REQUIRE_FALSE(island::core::parse_theme(broken).ok);
    }
}

TEST_CASE("harmonic scale membership", "[core][theme]") {
    for (const float step : {4.0f, 8.0f, 12.0f, 16.0f, 24.0f, 32.0f}) {
        REQUIRE(island::core::is_harmonic_value(step));
    }
    for (const float step : {0.0f, 5.0f, 6.0f, 10.0f, 20.0f, 30.0f, 40.0f}) {
        REQUIRE_FALSE(island::core::is_harmonic_value(step));
    }
}
