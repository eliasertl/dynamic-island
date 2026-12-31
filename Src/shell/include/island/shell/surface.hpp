#pragma once

#include "island/core/config.hpp"
#include "island/core/layout.hpp"
#include "island/ui/shapes.hpp"

namespace island::shell {

// Pill geometry in DIPs (one line of items, 30 high, flush with the top edge).
inline constexpr float kIslandCompactWidth = 128.0f; // minimum pill width
inline constexpr float kIslandCompactHeight = 30.0f;
inline constexpr float kIslandTopMargin = 0.0f;
inline constexpr float kIslandContentPad = 8.0f; // space after the last slot in the pill

// One-line row packing in DIPs, shared by every mode.
inline constexpr float kRowGap = 4.0f;
inline constexpr float kRowSidePad = 8.0f;
inline constexpr float kRowHeight = 24.0f;

// Bar geometry in DIPs (full width, 28 high, flush with the top edge).
inline constexpr float kBarHeight = 28.0f;
inline constexpr float kBarNotificationWidth = 360.0f;
inline constexpr float kBarNotificationHeight = 74.0f;
inline constexpr float kBarNotificationGap = 8.0f;
inline constexpr float kBarSideMargin = 12.0f;
inline constexpr float kBarNotesHeight = 148.0f;

struct SurfaceInput {
    core::AppMode mode = core::AppMode::Island;
    bool notification = false;
    core::BarNotificationPosition bar_position = core::BarNotificationPosition::Center;
    float monitor_width = 1920.0f; // DIPs, for bar mode
    float content_width = 0.0f;    // width of the one-line pill row from the layout, DIPs
    bool notes = false;            // notes flyout open
    // Flyout card horizontal anchor (notes): center under the widget in line-local
    // DIPs (pill: from the pill left edge; bar: from the monitor left edge).
    bool use_anchor = false;
    float anchor_x = 0.0f;
    float island_radius = 16.0f;
    float card_radius = 12.0f;
    float panel_radius = 16.0f;
    // Element card overrides (Wi-Fi, Bluetooth): width and height in DIPs; 0 uses the default
    // notification/notes card sizes. card_panel uses the panel corner radius.
    float card_width = 0.0f;
    float card_height = 0.0f;
    bool card_panel = false;
    // Bar thickness in DIPs (Settings > Menu bar). Defaults to kBarHeight.
    float bar_height = kBarHeight;
    // Top and bottom padding around the bar in DIPs (Settings > Menu bar). Defaults to 0.
    float bar_padding = 0.0f;
};

/// Window size and shape rectangles for the top surface in DIPs, relative to the window.
struct SurfaceLayout {
    float width = 0.0f;
    float height = 0.0f;
    ui::RectF main; // pill (island, pill) or top bar (bar)
    float main_radius = 0.0f;
    bool show_notification = false;
    ui::RectF notification; // card below the line (notification or notes flyout)
    float notification_radius = 0.0f;
};

/// Compute the top surface layout for the current state.
SurfaceLayout compute_surface(const SurfaceInput& input);

/// Rect of a layout slot inside the surface, in DIPs relative to the window origin.
ui::RectF slot_rect(const core::LayoutSlot& slot, float surface_width, bool in_pill,
                    const ui::RectF& main);

/// Bar notification card rect for a position. Shared by rendering and tests.
ui::RectF bar_notification_rect(float monitor_width, core::BarNotificationPosition position);

/// Left edge of an anchored card, clamped to the monitor with one gap on each side.
float anchored_card_left(float anchor_x, float monitor_width);

/// Collapsed start layout for a card opening from the closed state: same window, pill and card
/// position as the target, with the card at zero height, so a new flyout grows straight down
/// from under its widget instead of sliding in from where the last card or the pill center was.
SurfaceLayout collapsed_card_start(const SurfaceLayout& target);

/// Smoothly animates between two surface layouts (card drop, mode change).
class SurfaceAnimator {
public:
    void begin(const SurfaceLayout& from, const SurfaceLayout& to, double now_seconds,
               double duration_seconds);
    void snap(const SurfaceLayout& layout);
    bool active() const {
        return active_;
    }
    /// Interpolated layout at now_seconds; returns the target when the animation finished.
    SurfaceLayout sample(double now_seconds);
    const SurfaceLayout& current() const {
        return current_;
    }
    const SurfaceLayout& target() const {
        return target_;
    }

private:
    SurfaceLayout from_;
    SurfaceLayout target_;
    SurfaceLayout current_;
    double start_seconds_ = 0.0;
    double duration_seconds_ = 0.0;
    bool active_ = false;
};

} // namespace island::shell
