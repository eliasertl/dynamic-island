#include "island/ui/shapes.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace island::ui;

TEST_CASE("grid snaps coordinates and whole cells", "[ui][layout]") {
    const GridSpec grid{48.0f, 8.0f}; // pitch 56
    REQUIRE(snap_to_grid(0.0f, grid) == Catch::Approx(0.0f));
    REQUIRE(snap_to_grid(50.0f, grid) == Catch::Approx(56.0f));
    REQUIRE(snap_to_grid(-30.0f, grid) == Catch::Approx(-56.0f));

    const RectF two_by_one{2.0f, 2.0f, 100.0f, 50.0f};
    const RectF snapped = snap_rect_to_grid(two_by_one, grid);
    REQUIRE(snapped.left == Catch::Approx(0.0f));
    REQUIRE(snapped.top == Catch::Approx(0.0f));
    REQUIRE(snapped.width() == Catch::Approx(104.0f)); // 2 cells + 1 gap
    REQUIRE(snapped.height() == Catch::Approx(48.0f)); // 1 cell

    // A tiny rect still snaps to at least one cell.
    const RectF tiny{4.0f, 4.0f, 8.0f, 8.0f};
    const RectF snapped_tiny = snap_rect_to_grid(tiny, grid);
    REQUIRE(snapped_tiny.width() == Catch::Approx(48.0f));
    REQUIRE(snapped_tiny.height() == Catch::Approx(48.0f));
}
