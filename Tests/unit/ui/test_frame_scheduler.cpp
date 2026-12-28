#include "island/ui/frame_scheduler.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace island::ui;

TEST_CASE("idle surface schedules no timer and no redraws", "[ui][perf-gate]") {
    FrameScheduler scheduler;
    REQUIRE(scheduler.idle());
    REQUIRE_FALSE(scheduler.needs_frame());
    REQUIRE_FALSE(scheduler.needs_timer());

    // A content change draws one frame without starting the frame timer.
    scheduler.invalidate();
    REQUIRE_FALSE(scheduler.idle());
    REQUIRE(scheduler.needs_frame());
    REQUIRE_FALSE(scheduler.needs_timer());
    scheduler.begin_frame();
    REQUIRE(scheduler.idle());
    REQUIRE_FALSE(scheduler.needs_frame());

    // Animation runs the timer and keeps requesting frames.
    scheduler.set_animating(true);
    REQUIRE(scheduler.needs_timer());
    REQUIRE(scheduler.needs_frame());
    REQUIRE_FALSE(scheduler.idle());
    scheduler.begin_frame();
    REQUIRE(scheduler.needs_frame());

    // Stopping the animation returns to a fully idle surface.
    scheduler.set_animating(false);
    REQUIRE_FALSE(scheduler.needs_timer());
    REQUIRE(scheduler.idle());
    REQUIRE_FALSE(scheduler.needs_frame());
}
