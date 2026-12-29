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

SurfaceLayout compute_surface(const SurfaceInput& input) {
    SurfaceLayout layout;
    const bool card = input.notification || input.launcher || input.notes;
    // Panel-style cards (launcher, notes) use the panel radius; a notification uses the card
    // radius.
    const bool panel_card = (input.launcher || input.notes) && !input.notification;
    const float card_height = input.launcher
                                  ? kBarLauncherHeight
                                  : (input.notes ? kBarNotesHeight : kBarNotificationHeight);
    if (input.mode == core::AppMode::Bar) {
        const float width =
            std::max(kBarNotificationWidth + 2.0f * kBarSideMargin, input.monitor_width);
        layout.width = width;
        layout.main = ui::RectF{0.0f, 0.0f, width, kBarHeight};
        layout.main_radius = 0.0f; // solid full-width bar, no corners
        layout.show_notification = card;
        // Without a card the notification rect is the card position collapsed to zero height,
        // so opening and closing animate as the card growing out of and back into the line.
        layout.notification_radius = panel_card ? input.panel_radius : input.card_radius;
        layout.notification = bar_notification_rect(width, input.bar_position);
        layout.notification.bottom =
            card ? layout.notification.top + card_height : layout.notification.top;
        layout.height = card ? layout.notification.bottom + kBarNotificationGap : kBarHeight;
        return layout;
    }

    // Island and pill show the same one line: a pill sized to its content, flush with the top.
    // A card (notification or launcher) drops below the pill; the window widens to fit it.
    const float pill_width = std::max(kIslandCompactWidth, input.content_width);
    const float width =
        card ? std::max(pill_width, kBarNotificationWidth + 2.0f * kBarSideMargin) : pill_width;
    layout.width = width;
    const float main_left = (width - pill_width) * 0.5f;
    layout.main = ui::RectF{main_left, 0.0f, main_left + pill_width, kIslandCompactHeight};
    layout.main_radius = input.island_radius;
    layout.show_notification = card;
    // Without a card the notification rect is the card position collapsed to zero height.
    const float left = (width - kBarNotificationWidth) * 0.5f;
    const float top = kIslandCompactHeight + kBarNotificationGap;
    layout.notification_radius = panel_card ? input.panel_radius : input.card_radius;
    layout.notification =
        ui::RectF{left, top, left + kBarNotificationWidth, card ? top + card_height : top};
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
