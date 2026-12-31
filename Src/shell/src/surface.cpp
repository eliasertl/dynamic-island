#include "island/shell/surface.hpp"

#include <algorithm>

namespace island::shell {

ui::RectF bar_notification_rect(float monitor_width, core::BarNotificationPosition position) {
    const float left = [&] {
        switch (position) {
        case core::BarNotificationPosition::Left:
            return kBarSideMargin;
        case core::BarNotificationPosition::Right:
            return std::max(kBarSideMargin, monitor_width - kBarNotificationWidth - kBarSideMargin);
        case core::BarNotificationPosition::Center:
        default:
            return std::max(kBarSideMargin, (monitor_width - kBarNotificationWidth) * 0.5f);
        }
    }();
    return ui::RectF{left, kBarHeight + kBarNotificationGap, left + kBarNotificationWidth,
                     kBarHeight + kBarNotificationGap + kBarNotificationHeight};
}

float anchored_card_left(float anchor_x, float monitor_width) {
    const float max_left =
        std::max(kBarNotificationGap, monitor_width - kBarNotificationWidth - kBarNotificationGap);
    return std::clamp(anchor_x - kBarNotificationWidth * 0.5f, kBarNotificationGap, max_left);
}

SurfaceLayout collapsed_card_start(const SurfaceLayout& target) {
    SurfaceLayout start = target;
    start.show_notification = false;
    start.notification.bottom = start.notification.top;
    // Bar padding sits above and below main, so the closed height is the full line height.
    start.height = start.main.bottom + start.main.top;
    return start;
}

SurfaceLayout compute_surface(const SurfaceInput& input) {
    SurfaceLayout layout;
    const bool card = input.notification || input.notes;
    // Panel-style cards (notes, Wi-Fi, Bluetooth) use the panel radius; a notification uses the
    // card radius.
    const bool panel_card = (input.notes && !input.notification) || input.card_panel;
    const float card_width = input.card_width > 0.0f ? input.card_width : kBarNotificationWidth;
    float card_height = input.notes ? kBarNotesHeight : kBarNotificationHeight;
    if (input.card_height > 0.0f) {
        card_height = input.card_height;
    }
    auto anchored_left = [&](float anchor_x, float surface_width) {
        const float max_left =
            std::max(kBarNotificationGap, surface_width - card_width - kBarNotificationGap);
        return std::clamp(anchor_x - card_width * 0.5f, kBarNotificationGap, max_left);
    };
    if (input.mode == core::AppMode::Bar) {
        const float bar_height = std::clamp(input.bar_height, 16.0f, 64.0f);
        const float bar_padding = std::clamp(input.bar_padding, 0.0f, 16.0f);
        const float bar_bottom = bar_padding * 2.0f + bar_height;
        const float width = std::max(card_width + 2.0f * kBarSideMargin, input.monitor_width);
        layout.width = width;
        layout.main = ui::RectF{0.0f, bar_padding, width, bar_padding + bar_height};
        layout.main_radius = 0.0f; // solid full-width bar, no corners
        layout.show_notification = card;
        // Flyout cards open under their widget (clamped to the monitor with one gap on each
        // side); notifications follow the barNotificationPosition setting. Without a card
        // the rect is the card position collapsed to zero height, so opening and closing
        // animate as the card growing out of and back into the line.
        const float left = input.use_anchor ? anchored_left(input.anchor_x, width)
                                            : bar_notification_rect(width, input.bar_position).left;
        const float top = bar_bottom + kBarNotificationGap;
        layout.notification_radius = panel_card ? input.panel_radius : input.card_radius;
        layout.notification =
            ui::RectF{left, top, left + card_width, card ? top + card_height : top};
        layout.height = card ? top + card_height + kBarNotificationGap : bar_bottom;
        return layout;
    }

    // Island and pill show the same one line: a pill sized to its content, flush with the top.
    // A card drops below the line. Flyouts anchor under their widget; notifications center
    // under the pill. The window grows around pill and card, so the pill stays centered on
    // the monitor and the card stays inside the monitor with one gap on each side.
    const float pill_width = std::max(kIslandCompactWidth, input.content_width);
    const float monitor = std::max(input.monitor_width, pill_width);
    const float pill_monitor_left = (monitor - pill_width) * 0.5f;
    const float anchor_monitor =
        pill_monitor_left + (input.use_anchor ? input.anchor_x : pill_width * 0.5f);
    const float card_monitor_left =
        anchored_card_left(anchor_monitor - (card_width - kBarNotificationWidth) * 0.5f, monitor);
    const float card_left_base = card_monitor_left - pill_monitor_left;
    const bool reserve_card = card || input.use_anchor;
    const float base_left =
        reserve_card ? std::min(0.0f, card_left_base - kBarNotificationGap) : 0.0f;
    const float base_right =
        reserve_card ? std::max(pill_width, card_left_base + card_width + kBarNotificationGap)
                     : pill_width;
    layout.width = base_right - base_left;
    layout.main = ui::RectF{-base_left, 0.0f, -base_left + pill_width, kIslandCompactHeight};
    layout.main_radius = input.island_radius;
    layout.show_notification = card;
    const float card_left = card_left_base - base_left;
    const float top = kIslandCompactHeight + kBarNotificationGap;
    layout.notification_radius = panel_card ? input.panel_radius : input.card_radius;
    layout.notification =
        ui::RectF{card_left, top, card_left + card_width, card ? top + card_height : top};
    layout.height = card ? top + card_height + kBarNotificationGap : kIslandCompactHeight;
    return layout;
}

ui::RectF slot_rect(const core::LayoutSlot& slot, float surface_width, bool in_pill,
                    const ui::RectF& main) {
    if (in_pill) {
        return ui::RectF{main.left + slot.x, main.top + slot.y, main.left + slot.right(),
                         main.top + slot.bottom()};
    }
    if (slot.anchor_right) {
        const float right = surface_width - slot.x;
        return ui::RectF{right - slot.width, slot.y, right, slot.y + slot.height};
    }
    return ui::RectF{slot.x, slot.y, slot.right(), slot.bottom()};
}

namespace {

float lerp(float a, float b, float t) {
    return a + (b - a) * t;
}

ui::RectF lerp_rect(const ui::RectF& a, const ui::RectF& b, float t) {
    return ui::RectF{lerp(a.left, b.left, t), lerp(a.top, b.top, t), lerp(a.right, b.right, t),
                     lerp(a.bottom, b.bottom, t)};
}

float ease_out_cubic(float t) {
    const float clamped = std::clamp(t, 0.0f, 1.0f);
    const float inverse = 1.0f - clamped;
    return 1.0f - inverse * inverse * inverse;
}

} // namespace

void SurfaceAnimator::begin(const SurfaceLayout& from, const SurfaceLayout& to, double now_seconds,
                            double duration_seconds) {
    from_ = from;
    target_ = to;
    start_seconds_ = now_seconds;
    duration_seconds_ = duration_seconds;
    active_ = duration_seconds > 0.0;
    if (!active_) {
        active_ = false;
        current_ = to;
    }
}

void SurfaceAnimator::snap(const SurfaceLayout& layout) {
    current_ = layout;
    target_ = layout;
    from_ = layout;
    active_ = false;
}

SurfaceLayout SurfaceAnimator::sample(double now_seconds) {
    if (!active_) {
        return target_;
    }
    const float progress =
        duration_seconds_ > 0.0
            ? static_cast<float>((now_seconds - start_seconds_) / duration_seconds_)
            : 1.0f;
    if (progress >= 1.0f) {
        active_ = false;
        current_ = target_;
        return current_;
    }
    const float t = ease_out_cubic(progress);
    SurfaceLayout layout = target_;
    layout.width = lerp(from_.width, target_.width, t);
    layout.height = lerp(from_.height, target_.height, t);
    layout.main = lerp_rect(from_.main, target_.main, t);
    layout.main_radius = lerp(from_.main_radius, target_.main_radius, t);
    layout.notification = lerp_rect(from_.notification, target_.notification, t);
    layout.notification_radius = lerp(from_.notification_radius, target_.notification_radius, t);
    // Keep the card drawn for the whole open and close transition; the rect shrinks to zero
    // height when closed.
    layout.show_notification = from_.show_notification || target_.show_notification;
    current_ = layout;
    return current_;
}

} // namespace island::shell
