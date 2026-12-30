#include "island/shell/surface.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace island::shell;
using island::core::AppMode;
using island::core::BarNotificationPosition;

TEST_CASE("island and pill are the same one-line pill sized to content", "[shell][surface]") {
    for (const AppMode mode : {AppMode::Island, AppMode::Pill}) {
        SurfaceInput input;
        input.mode = mode;
        SurfaceLayout bare = compute_surface(input);
        REQUIRE(bare.width == Catch::Approx(kIslandCompactWidth));
        REQUIRE(bare.height == Catch::Approx(kIslandCompactHeight));
        REQUIRE(bare.main_radius == Catch::Approx(16.0f));
        REQUIRE_FALSE(bare.show_notification);
        REQUIRE(bare.main.left == Catch::Approx(0.0f));

        input.content_width = 956.0f;
        SurfaceLayout row = compute_surface(input);
        REQUIRE(row.width == Catch::Approx(956.0f));
        REQUIRE(row.main.width() == Catch::Approx(956.0f));
        REQUIRE(row.height == Catch::Approx(kIslandCompactHeight));

        // Closed: the card rect sits at the card position with zero height, so opening and
        // closing animate as the card growing out of and back into the line.
        REQUIRE_FALSE(row.show_notification);
        REQUIRE(row.notification.height() == Catch::Approx(0.0f));
        REQUIRE(row.notification.top == Catch::Approx(kIslandCompactHeight + kBarNotificationGap));

        // A notification drops below the pill as a card; the window widens to fit the card.
        input.notification = true;
        input.card_radius = 10.0f;
        SurfaceLayout notification = compute_surface(input);
        REQUIRE(notification.show_notification);
        REQUIRE(notification.width >= kBarNotificationWidth);
        REQUIRE(notification.main.width() == Catch::Approx(956.0f));
        REQUIRE(notification.notification.width() == Catch::Approx(kBarNotificationWidth));
        REQUIRE(notification.notification.top ==
                Catch::Approx(kIslandCompactHeight + kBarNotificationGap));
        REQUIRE(notification.notification_radius == Catch::Approx(10.0f));
        REQUIRE(notification.height ==
                Catch::Approx(notification.notification.bottom + kBarNotificationGap));

        // A narrow pill widens the window around the notes flyout, and the pill stays centered.
        input.content_width = 300.0f;
        input.notification = false;
        input.panel_radius = 20.0f;
        input.notes = true;
        SurfaceLayout notes = compute_surface(input);
        REQUIRE(notes.show_notification);
        REQUIRE(notes.notification.height() == Catch::Approx(kBarNotesHeight));
        REQUIRE(notes.notification_radius == Catch::Approx(20.0f));
        REQUIRE(notes.height == Catch::Approx(notes.notification.bottom + kBarNotificationGap));
    }
}

TEST_CASE("flyout cards anchor under their widget and stay on the monitor", "[shell][surface]") {
    // Pill centered on a 1920 DIP monitor, 956 wide, so the pill starts at 482 DIP.
    SurfaceInput input;
    input.mode = AppMode::Pill;
    input.content_width = 956.0f;
    input.monitor_width = 1920.0f;
    input.notes = true;
    input.use_anchor = true;

    // Widget near the right end of the pill: card is centered under it, window grows right.
    input.anchor_x = 900.0f;
    SurfaceLayout right = compute_surface(input);
    // Pill center on the monitor is 482 + 478 = 960; the widget center is 482 + 900 = 1382.
    REQUIRE(right.main.left == Catch::Approx(0.0f));
    REQUIRE(right.notification.left == Catch::Approx(900.0f - 180.0f));
    REQUIRE(right.notification.width() == Catch::Approx(kBarNotificationWidth));
    REQUIRE(right.width == Catch::Approx(900.0f - 180.0f + 360.0f + kBarNotificationGap));
    // Pill keeps its centered monitor position inside the wider window.
    REQUIRE(right.main.width() == Catch::Approx(956.0f));

    // Widget at the left edge of the monitor: the card clamps to the left gap and the window
    // grows around it on the left, so the card stays 8 DIP from the screen edge.
    input.content_width = 300.0f;
    input.anchor_x = 0.0f; // pill left edge, which sits at 810 DIP on the monitor
    SurfaceLayout left = compute_surface(input);
    REQUIRE(left.notification.left == Catch::Approx(kBarNotificationGap));
    REQUIRE(left.main.left > 0.0f);
    REQUIRE(left.width > 300.0f);

    // Bar: anchor under the widget, clamped to both monitor edges.
    input.mode = AppMode::Bar;
    input.monitor_width = 1920.0f;
    input.notes = true;
    input.anchor_x = 1900.0f;
    SurfaceLayout bar_right = compute_surface(input);
    REQUIRE(bar_right.notification.right == Catch::Approx(1920.0f - kBarNotificationGap));
    input.anchor_x = 0.0f;
    SurfaceLayout bar_left = compute_surface(input);
    REQUIRE(bar_left.notification.left == Catch::Approx(kBarNotificationGap));
    input.anchor_x = 300.0f;
    SurfaceLayout bar_mid = compute_surface(input);
    REQUIRE(bar_mid.notification.left == Catch::Approx(120.0f));
}

TEST_CASE("a card opening from closed starts collapsed at its own position", "[shell][surface]") {
    SurfaceInput input;
    input.mode = AppMode::Pill;
    input.content_width = 956.0f;
    input.monitor_width = 1920.0f;
    input.notes = true;
    input.use_anchor = true;
    input.anchor_x = 900.0f;
    const SurfaceLayout target = compute_surface(input);
    const SurfaceLayout start = collapsed_card_start(target);
    // Same window, pill and anchored card position as the target; card at zero height.
    REQUIRE_FALSE(start.show_notification);
    REQUIRE(start.width == Catch::Approx(target.width));
    REQUIRE(start.main.left == Catch::Approx(target.main.left));
    REQUIRE(start.main.width() == Catch::Approx(target.main.width()));
    REQUIRE(start.notification.left == Catch::Approx(target.notification.left));
    REQUIRE(start.notification.top == Catch::Approx(target.notification.top));
    REQUIRE(start.notification.height() == Catch::Approx(0.0f));
    REQUIRE(start.height == Catch::Approx(kIslandCompactHeight));

    // Animating from that start grows the card straight down; it never crosses the pill center.
    SurfaceAnimator animator;
    animator.begin(start, target, 30.0, 0.2);
    const SurfaceLayout mid = animator.sample(30.05);
    REQUIRE(mid.show_notification);
    REQUIRE(mid.notification.left == Catch::Approx(target.notification.left));
    REQUIRE(mid.notification.top == Catch::Approx(target.notification.top));
    REQUIRE(mid.notification.height() > 0.0f);
    REQUIRE(mid.notification.height() < target.notification.height());

    // The same holds for a bar flyout near the edge.
    input.mode = AppMode::Bar;
    input.notes = true;
    input.anchor_x = 1900.0f;
    const SurfaceLayout bar_target = compute_surface(input);
    const SurfaceLayout bar_start = collapsed_card_start(bar_target);
    REQUIRE(bar_start.notification.left == Catch::Approx(bar_target.notification.left));
    REQUIRE(bar_start.notification.height() == Catch::Approx(0.0f));
    REQUIRE(bar_start.height == Catch::Approx(kBarHeight));
}

TEST_CASE("surface radii come from theme tokens", "[shell][surface]") {
    SurfaceInput input;
    input.mode = AppMode::Island;
    input.island_radius = 18.0f;
    input.content_width = 500.0f;
    SurfaceLayout island = compute_surface(input);
    REQUIRE(island.main_radius == Catch::Approx(18.0f));

    input.mode = AppMode::Bar;
    input.card_radius = 10.0f;
    input.notification = false;
    input.panel_radius = 20.0f;
    input.notes = true;
    SurfaceLayout bar_notes = compute_surface(input);
    REQUIRE(bar_notes.main_radius == Catch::Approx(0.0f));
    REQUIRE(bar_notes.notification_radius == Catch::Approx(20.0f));
    input.notes = false;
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

TEST_CASE("bar height and padding follow the layout options", "[shell][surface]") {
    SurfaceInput input;
    input.mode = AppMode::Bar;
    input.monitor_width = 1000.0f;
    input.bar_height = 40.0f;
    input.bar_padding = 6.0f;
    const SurfaceLayout layout = compute_surface(input);
    REQUIRE(layout.width == Catch::Approx(1000.0f));
    REQUIRE(layout.main.top == Catch::Approx(6.0f));
    REQUIRE(layout.main.height() == Catch::Approx(40.0f));
    REQUIRE(layout.main.bottom == Catch::Approx(46.0f));
    REQUIRE(layout.height == Catch::Approx(52.0f)); // 6 + 40 + 6

    // A card drops below the padded bar; values clamp to their sane ranges.
    input.notification = true;
    const SurfaceLayout card = compute_surface(input);
    REQUIRE(card.notification.top == Catch::Approx(52.0f + kBarNotificationGap));
    REQUIRE(card.height == Catch::Approx(card.notification.bottom + kBarNotificationGap));
    input.bar_height = 999.0f;
    input.bar_padding = 999.0f;
    input.notification = false;
    const SurfaceLayout clamped = compute_surface(input);
    REQUIRE(clamped.main.height() == Catch::Approx(64.0f));
    REQUIRE(clamped.main.top == Catch::Approx(16.0f));
    REQUIRE(clamped.height == Catch::Approx(64.0f + 32.0f));

    // Defaults keep the old look: no padding, kBarHeight thickness.
    SurfaceInput plain;
    plain.mode = AppMode::Bar;
    plain.monitor_width = 1000.0f;
    const SurfaceLayout defaults = compute_surface(plain);
    REQUIRE(defaults.main.top == Catch::Approx(0.0f));
    REQUIRE(defaults.main.height() == Catch::Approx(kBarHeight));
    REQUIRE(defaults.height == Catch::Approx(kBarHeight));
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

    const island::ui::RectF pill_main{46.0f, 0.0f, 446.0f, 30.0f};
    island::core::LayoutSlot pill_slot{"clock", 8.0f, 4.0f, 60.0f, 22.0f, false};
    const island::ui::RectF rect = slot_rect(pill_slot, 500.0f, true, pill_main);
    REQUIRE(rect.left == Catch::Approx(54.0f));
    REQUIRE(rect.top == Catch::Approx(4.0f));
    REQUIRE(rect.width() == Catch::Approx(60.0f));
}

TEST_CASE("surface animator interpolates and ends on the target", "[shell][surface]") {
    SurfaceInput compact_input;
    compact_input.content_width = 956.0f;
    SurfaceLayout compact = compute_surface(compact_input);
    SurfaceInput expanded_input = compact_input;
    expanded_input.notification = true;
    SurfaceLayout expanded = compute_surface(expanded_input);

    SurfaceAnimator animator;
    animator.snap(compact);
    REQUIRE_FALSE(animator.active());

    animator.begin(compact, expanded, 10.0, 0.2);
    REQUIRE(animator.active());
    const SurfaceLayout mid = animator.sample(10.1);
    REQUIRE(mid.height > compact.height);
    REQUIRE(mid.height < expanded.height);

    const SurfaceLayout done = animator.sample(10.3);
    REQUIRE_FALSE(animator.active());
    REQUIRE(done.width == Catch::Approx(expanded.width));
    REQUIRE(done.height == Catch::Approx(expanded.height));

    // While a card closes, the card stays drawn for the whole transition and the rect shrinks
    // back into the line.
    SurfaceAnimator closing;
    closing.begin(expanded, compact, 20.0, 0.2);
    const SurfaceLayout half = closing.sample(20.1);
    REQUIRE(half.show_notification);
    REQUIRE(half.notification.height() > 0.0f);
    REQUIRE(half.notification.height() < expanded.notification.height());
    const SurfaceLayout closed = closing.sample(20.3);
    REQUIRE_FALSE(closed.show_notification);
    REQUIRE(closed.notification.height() == Catch::Approx(0.0f));
    REQUIRE(closed.height == Catch::Approx(compact.height));
}
