#include "island/shell/surface.hpp"

#include <algorithm>

namespace island::shell {

float island_edit_height(const core::Layout& layout) {
    float bottom = 0.0f;
    for (const core::LayoutSlot& placement : layout.slots) {
        bottom = std::max(bottom, placement.bottom());
    }
    return std::max(kIslandEditMinHeight, bottom + 8.0f);
}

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
    if (input.mode == core::AppMode::Bar) {
        const float width =
            std::max(kBarNotificationWidth + 2.0f * kBarSideMargin, input.monitor_width);
        layout.width = width;
        layout.main_radius = 0.0f; // solid full-width bar, no corners
        layout.show_notification = input.notification || input.launcher;
        if (layout.show_notification) {
            layout.notification_radius =
                (input.launcher && !input.notification) ? input.panel_radius : input.card_radius;
            layout.notification = bar_notification_rect(width, input.bar_position);
            if (input.launcher && !input.notification) {
                layout.notification.bottom =
                    layout.notification.top + (kBarLauncherHeight - kBarNotificationHeight);
            }
            layout.height = layout.notification.bottom + kBarNotificationGap;
        } else {
            layout.height = kBarHeight;
        }
        layout.main = ui::RectF{0.0f, 0.0f, width, kBarHeight};
        return layout;
    }

    const int activities = std::clamp(input.live_activities, 0, 3);
    const bool expanded =
        input.edit_mode || input.notification || activities > 0 || input.launcher || input.panel;
    layout.expanded = expanded;
    layout.show_notification = input.notification || input.launcher;
    const float main_width = expanded ? kIslandExpandedWidth : kIslandCompactWidth;
    float main_height = kIslandCompactHeight;
    if (input.edit_mode) {
        main_height = std::max(kIslandCompactHeight, input.island_edit_height);
    } else if (input.launcher) {
        main_height = kIslandLauncherHeight;
    } else if (input.notification) {
        main_height = kIslandNotificationHeight;
    } else if (activities > 0) {
        main_height = kIslandActivityHeight;
    } else if (input.panel) {
        main_height = std::max(kIslandCompactHeight, input.island_edit_height);
    }
    layout.main = ui::RectF{0.0f, 0.0f, main_width, main_height};
    layout.main_radius = input.island_radius;
    layout.notification = layout.main.inset(kIslandContentInset);
    // Concentric inner radius: outer radius minus the content padding.
    layout.notification_radius = std::max(0.0f, input.island_radius - kIslandContentInset);
    layout.height = main_height;
    layout.width = main_width;

    // One activity is attached to the island body; the others sit beside it as detached shapes.
    const int detached_count = std::max(0, activities - 1);
    float cursor = main_width + kActivityShapeGap;
    for (int i = 0; i < detached_count; ++i) {
        const float y = std::max(0.0f, (kIslandCompactHeight - kActivityShapeSize) * 0.5f);
        layout.detached.push_back(
            ui::RectF{cursor, y, cursor + kActivityShapeSize, y + kActivityShapeSize});
        cursor += kActivityShapeSize + kActivityShapeGap;
    }
    if (detached_count > 0) {
        layout.width = cursor - kActivityShapeGap;
    }
    return layout;
}

ui::RectF slot_rect(const core::LayoutSlot& slot, float surface_width, bool in_island,
                    const ui::RectF& main) {
    if (in_island) {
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
    layout.expanded = t > 0.5f ? target_.expanded : from_.expanded;
    layout.show_notification = t > 0.5f ? target_.show_notification : from_.show_notification;
    layout.detached = t > 0.5f ? target_.detached : from_.detached;
    current_ = layout;
    return current_;
}

} // namespace island::shell
