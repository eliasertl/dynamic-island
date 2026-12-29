#include "island/shell/surface.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace island::shell;
using island::core::AppMode;
using island::core::BarNotificationPosition;

TEST_CASE("island surface expands for activity and keeps detached shapes", "[shell][surface]") {
    SurfaceInput input;
    input.mode = AppMode::Island;
    SurfaceLayout compact = compute_surface(input);
    REQUIRE_FALSE(compact.expanded);
    REQUIRE(compact.width == Catch::Approx(kIslandCompactWidth));
    REQUIRE(compact.height == Catch::Approx(kIslandCompactHeight));
    REQUIRE(compact.main_radius == Catch::Approx(16.0f));
    REQUIRE(compact.detached.empty());

    input.live_activities = 1;
    SurfaceLayout one = compute_surface(input);
    REQUIRE(one.expanded);
    REQUIRE(one.width == Catch::Approx(kIslandExpandedWidth));
    REQUIRE(one.height == Catch::Approx(kIslandActivityHeight));
    REQUIRE(one.detached.empty());

    input.live_activities = 3;
    SurfaceLayout three = compute_surface(input);
    REQUIRE(three.detached.size() == 2);
    REQUIRE(three.width > kIslandExpandedWidth);
    // Detached shapes sit beside the island body, not on top of it.
    REQUIRE(three.detached[0].left >= three.main.right);
    REQUIRE(three.detached[1].left > three.detached[0].right);

    input.live_activities = 0;
    input.notification = true;
    SurfaceLayout notification = compute_surface(input);
    REQUIRE(notification.show_notification);
    REQUIRE(notification.height == Catch::Approx(kIslandNotificationHeight));

    input.notification = false;
    input.edit_mode = true;
    input.island_edit_height = 220.0f;
    SurfaceLayout edit = compute_surface(input);
    REQUIRE(edit.expanded);
    REQUIRE(edit.height >= 220.0f);

    input.edit_mode = false;
    input.panel = true;
    input.island_edit_height = 220.0f;
    SurfaceLayout panel = compute_surface(input);
    REQUIRE(panel.expanded);
    REQUIRE(panel.height >= 220.0f);
}

TEST_CASE("surface radii come from theme tokens", "[shell][surface]") {
    SurfaceInput input;
    input.mode = AppMode::Island;
    input.island_radius = 18.0f;
    input.notification = true;
    SurfaceLayout island = compute_surface(input);
    REQUIRE(island.main_radius == Catch::Approx(18.0f));
    // Concentric inner radius: outer radius minus the content inset.
    REQUIRE(island.notification_radius == Catch::Approx(10.0f));

    input.mode = AppMode::Bar;
    input.bar_radius = 8.0f;
    input.card_radius = 10.0f;
    input.notification = false;
    input.launcher = true;
    input.panel_radius = 20.0f;
    SurfaceLayout bar_launcher = compute_surface(input);
    REQUIRE(bar_launcher.main_radius == Catch::Approx(0.0f));
    REQUIRE(bar_launcher.notification_radius == Catch::Approx(20.0f));
    input.launcher = false;
    input.notification = true;
    SurfaceLayout bar_notification = compute_surface(input);
    REQUIRE(bar_notification.notification_radius == Catch::Approx(10.0f));
}

TEST_CASE("bar notification drops below the bar at the chosen position", "[shell][surface]") {
    const float width = 1000.0f;
    const island::ui::RectF center = bar_notification_rect(width, BarNotificationPosition::Center);
    const island::ui::RectF left = bar_notification_rect(width, BarNotificationPosition::Left);
    const island::ui::RectF right = bar_notification_rect(width, BarNotificationPosition::Right);
    REQUIRE(left.left == Catch::Approx(kBarSideMargin));
    REQUIRE(right.right == Catch::Approx(width - kBarSideMargin));
    REQUIRE(center.left == Catch::Approx((width - kBarNotificationWidth) * 0.5f));
    for (const island::ui::RectF& rect : {center, left, right}) {
        REQUIRE(rect.top == Catch::Approx(kBarHeight + kBarNotificationGap));
        REQUIRE(rect.width() == Catch::Approx(kBarNotificationWidth));
        REQUIRE(rect.height() == Catch::Approx(kBarNotificationHeight));
    }

    SurfaceInput input;
    input.mode = AppMode::Bar;
    input.monitor_width = width;
    input.notification = true;
    input.bar_position = BarNotificationPosition::Right;
    const SurfaceLayout layout = compute_surface(input);
    REQUIRE(layout.main.width() == Catch::Approx(width));
    REQUIRE(layout.main.height() == Catch::Approx(kBarHeight));
    REQUIRE(layout.notification.right == Catch::Approx(width - kBarSideMargin));
    REQUIRE(layout.height > layout.main.bottom);
    REQUIRE(layout.height == Catch::Approx(layout.notification.bottom + kBarNotificationGap));
}

TEST_CASE("pill mode uses the island geometry", "[shell][surface]") {
    SurfaceInput input;
    input.mode = AppMode::Pill;
    SurfaceLayout compact = compute_surface(input);
    REQUIRE_FALSE(compact.expanded);
    REQUIRE(compact.width == Catch::Approx(kIslandCompactWidth));
    REQUIRE(compact.height == Catch::Approx(kIslandCompactHeight));
    input.live_activities = 1;
    SurfaceLayout activity = compute_surface(input);
    REQUIRE(activity.expanded);
    REQUIRE(activity.width == Catch::Approx(kIslandExpandedWidth));
    REQUIRE(activity.height == Catch::Approx(kIslandActivityHeight));
}

TEST_CASE("slots follow left and right anchors", "[shell][surface]") {
    const island::ui::RectF main{0.0f, 0.0f, 1920.0f, 32.0f};
    island::core::LayoutSlot left_slot{"clock", 8.0f, 4.0f, 72.0f, 24.0f, false};
    const island::ui::RectF left = slot_rect(left_slot, 1920.0f, false, main);
    REQUIRE(left.left == Catch::Approx(8.0f));
    REQUIRE(left.width() == Catch::Approx(72.0f));

    island::core::LayoutSlot right_slot{"volume", 12.0f, 4.0f, 96.0f, 24.0f, true};
    const island::ui::RectF right = slot_rect(right_slot, 1920.0f, false, main);
    REQUIRE(right.right == Catch::Approx(1908.0f));
    REQUIRE(right.left == Catch::Approx(1812.0f));

    const island::ui::RectF island_main{0.0f, 0.0f, 440.0f, 220.0f};
    island::core::LayoutSlot island_slot{"clock", 8.0f, 8.0f, 120.0f, 36.0f, false};
    const island::ui::RectF rect = slot_rect(island_slot, 440.0f, true, island_main);
    REQUIRE(rect.left == Catch::Approx(8.0f));
    REQUIRE(rect.top == Catch::Approx(8.0f));
    REQUIRE(rect.width() == Catch::Approx(120.0f));
}

TEST_CASE("surface animator interpolates and ends on the target", "[shell][surface]") {
    SurfaceInput compact_input;
    SurfaceLayout compact = compute_surface(compact_input);
    SurfaceInput expanded_input;
    expanded_input.live_activities = 1;
    SurfaceLayout expanded = compute_surface(expanded_input);

    SurfaceAnimator animator;
    animator.snap(compact);
    REQUIRE_FALSE(animator.active());

    animator.begin(compact, expanded, 10.0, 0.2);
    REQUIRE(animator.active());
    const SurfaceLayout mid = animator.sample(10.1);
    REQUIRE(mid.width > compact.width);
    REQUIRE(mid.width < expanded.width);
    REQUIRE(mid.height > compact.height);
    REQUIRE(mid.height < expanded.height);

    const SurfaceLayout done = animator.sample(10.3);
    REQUIRE_FALSE(animator.active());
    REQUIRE(done.width == Catch::Approx(expanded.width));
    REQUIRE(done.height == Catch::Approx(expanded.height));
}
