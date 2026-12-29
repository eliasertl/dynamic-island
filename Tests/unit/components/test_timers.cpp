#include "timers/timers.hpp"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <thread>

using namespace island::components;

TEST_CASE("timer is a live activity only while running or paused mid-run", "[components][timers]") {
    TimersComponent timers;
    REQUIRE_FALSE(timers.live_activity());
    REQUIRE(timers.next_tick_ms() == 0);
    REQUIRE(timers.snapshot().value == L"05:00");

    REQUIRE(timers.activate());
    REQUIRE(timers.live_activity());
    REQUIRE(timers.next_tick_ms() > 0);
    REQUIRE(timers.next_tick_ms() <= 1020);
    REQUIRE(timers.snapshot().progress >= 0.0f);
    REQUIRE(timers.snapshot().progress < 0.05f);

    // Pausing keeps the live activity while time is on the clock.
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    REQUIRE(timers.activate());
    REQUIRE(timers.live_activity());
    REQUIRE(timers.next_tick_ms() == 0);

    // Reset ends the activity.
    REQUIRE(timers.secondary());
    REQUIRE_FALSE(timers.live_activity());
    REQUIRE(timers.next_tick_ms() == 0);
}

TEST_CASE("timer keys switch mode and start or pause", "[components][timers]") {
    TimersComponent timers;
    REQUIRE(timers.handle_key(L'2'));
    REQUIRE(timers.snapshot().detail == L"Stopwatch");
    REQUIRE(timers.snapshot().value == L"00:00");
    REQUIRE(timers.handle_key(L' '));
    REQUIRE(timers.live_activity());
    REQUIRE(timers.snapshot().progress < 0.0f); // stopwatch has no progress bar
    REQUIRE(timers.handle_key(L' '));
    REQUIRE_FALSE(timers.live_activity());

    REQUIRE(timers.handle_key(L'3'));
    REQUIRE(timers.snapshot().detail == L"Pomodoro");
    REQUIRE(timers.snapshot().value == L"25:00");
    REQUIRE_FALSE(timers.handle_key(L'x'));
}
