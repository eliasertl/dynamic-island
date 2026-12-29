#include "island/platform/screen_capture.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace island::platform;

TEST_CASE("expand_screen_capture repeats edge pixels in the pad ring", "[platform][capture]") {
    // 2x2 source: columns A/B, rows 1/2, one distinct byte per pixel.
    ScreenCapture source;
    source.width = 2;
    source.height = 2;
    source.bgra = {1, 0, 0, 255, 2, 0, 0, 255, 3, 0, 0, 255, 4, 0, 0, 255};

    const ScreenCapture out = expand_screen_capture(source, 1, 2, 1, 0);
    REQUIRE(out.valid());
    REQUIRE(out.width == 4);
    REQUIRE(out.height == 4);
    const auto red = [&](int x, int y) {
        return out.bgra[(static_cast<std::size_t>(y) * static_cast<std::size_t>(out.width) +
                         static_cast<std::size_t>(x)) *
                        4];
    };
    // Rows 0 and 1 repeat the first source row (top pad 2).
    REQUIRE(red(0, 0) == 1);
    REQUIRE(red(1, 0) == 1);
    REQUIRE(red(2, 0) == 2);
    REQUIRE(red(3, 0) == 2);
    REQUIRE(red(0, 1) == 1);
    REQUIRE(red(1, 2) == 1);
    REQUIRE(red(2, 2) == 2);
    REQUIRE(red(3, 2) == 2);
    // Bottom row repeats the last source row (bottom pad 0).
    REQUIRE(red(0, 3) == 3);
    REQUIRE(red(1, 3) == 3);
    REQUIRE(red(2, 3) == 4);
    REQUIRE(red(3, 3) == 4);
}

TEST_CASE("expand_screen_capture fills right and bottom pads", "[platform][capture]") {
    ScreenCapture source;
    source.width = 1;
    source.height = 1;
    source.bgra = {7, 8, 9, 255};

    const ScreenCapture out = expand_screen_capture(source, 0, 0, 2, 1);
    REQUIRE(out.valid());
    REQUIRE(out.width == 3);
    REQUIRE(out.height == 2);
    for (int i = 0; i < 6; ++i) {
        REQUIRE(out.bgra[static_cast<std::size_t>(i) * 4] == 7);
        REQUIRE(out.bgra[static_cast<std::size_t>(i) * 4 + 1] == 8);
        REQUIRE(out.bgra[static_cast<std::size_t>(i) * 4 + 2] == 9);
    }
}
