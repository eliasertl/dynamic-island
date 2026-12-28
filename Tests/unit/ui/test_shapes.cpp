#include "island/ui/shapes.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace island::ui;

TEST_CASE("squircle has continuous superellipse corners", "[ui][shapes]") {
    const RectF rect{0.0f, 0.0f, 100.0f, 100.0f};
    const float radius = 50.0f;

    REQUIRE(squircle_contains(rect, radius, 4.0f, 50.0f, 50.0f));
    // The point (90, 90) is outside a circle of radius 50, but inside a squircle.
    REQUIRE(squircle_contains(rect, radius, 4.0f, 90.0f, 90.0f));
    REQUIRE_FALSE(squircle_contains(rect, radius, 2.0f, 90.0f, 90.0f));
    REQUIRE_FALSE(squircle_contains(rect, radius, 4.0f, 99.0f, 99.0f));

    REQUIRE(squircle_sdf(rect, radius, 4.0f, 50.0f, 50.0f) < 0.0f);
    REQUIRE(squircle_sdf(rect, radius, 4.0f, 110.0f, 50.0f) == Catch::Approx(10.0f));

    const PointF gradient = squircle_gradient(rect, radius, 4.0f, 110.0f, 50.0f);
    REQUIRE(gradient.x == Catch::Approx(1.0f));
    REQUIRE(gradient.y == Catch::Approx(0.0f).margin(1.0e-3f));
}

TEST_CASE("concentric radii and harmonic snapping", "[ui][shapes]") {
    REQUIRE(concentric_radius(22.0f, 8.0f) == Catch::Approx(14.0f));
    REQUIRE(concentric_radius(8.0f, 12.0f) == Catch::Approx(0.0f));
    REQUIRE(snap_to_harmonic(5.0f) == Catch::Approx(4.0f));
    REQUIRE(snap_to_harmonic(11.0f) == Catch::Approx(12.0f));
    REQUIRE(snap_to_harmonic(21.0f) == Catch::Approx(24.0f));
    REQUIRE(harmonic_scaled(16.0f, 1.5f) == Catch::Approx(24.0f));
}
