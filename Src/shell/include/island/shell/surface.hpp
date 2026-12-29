#pragma once

#include "island/core/config.hpp"
#include "island/core/layout.hpp"
#include "island/ui/shapes.hpp"

#include <vector>

namespace island::shell {

// Island and pill geometry in DIPs (compact pill 30 high, flush with the top edge).
inline constexpr float kIslandCompactWidth = 128.0f;
inline constexpr float kIslandCompactHeight = 30.0f;
inline constexpr float kIslandTopMargin = 0.0f;
inline constexpr float kIslandExpandedWidth = 440.0f;
inline constexpr float kIslandActivityHeight = 64.0f;
inline constexpr float kIslandNotificationHeight = 76.0f;
inline constexpr float kIslandEditMinHeight = 232.0f;
inline constexpr float kActivityShapeSize = 24.0f;
inline constexpr float kActivityShapeGap = 6.0f;
inline constexpr float kIslandContentInset = 8.0f;

// Bar geometry in DIPs (full width, 28 high, flush with the top edge).
inline constexpr float kBarHeight = 28.0f;
inline constexpr float kBarNotificationWidth = 360.0f;
inline constexpr float kBarNotificationHeight = 74.0f;
inline constexpr float kBarNotificationGap = 8.0f;
inline constexpr float kBarSideMargin = 12.0f;
inline constexpr float kBarLauncherHeight = 220.0f;
inline constexpr float kIslandLauncherHeight = 220.0f;

struct SurfaceInput {
    core::AppMode mode = core::AppMode::Island;
    bool edit_mode = false;
    bool notification = false;
    core::BarNotificationPosition bar_position = core::BarNotificationPosition::Center;
    int live_activities = 0;       // 0..3
    float monitor_width = 1920.0f; // DIPs, for bar mode
    float island_edit_height = kIslandEditMinHeight;
    bool launcher = false; // basic launcher panel open
    bool panel = false;    // island component panel open outside edit mode
    float island_radius = 16.0f;
    float bar_radius = 0.0f;
    float card_radius = 12.0f;
    float panel_radius = 16.0f;
};

/// Window size and shape rectangles for the top surface in DIPs, relative to the window.
struct SurfaceLayout {
    float width = 0.0f;
    float height = 0.0f;
    ui::RectF main; // island pill or top bar
    float main_radius = 0.0f;
    bool expanded = false; // island changed shape (activity, notification or edit)
    bool show_notification = false;
    ui::RectF notification; // notification card (bar) or content rect (island)
    float notification_radius = 0.0f;
    std::vector<ui::RectF> detached; // detached live activity shapes beside the island
};

/// Compute the top surface layout for the current state.
SurfaceLayout compute_surface(const SurfaceInput& input);

/// Height the island needs in edit mode to fit every slot of the layout.
float island_edit_height(const core::Layout& layout);

/// Rect of a layout slot inside the surface, in DIPs relative to the window origin.
ui::RectF slot_rect(const core::LayoutSlot& slot, float surface_width, bool in_island,
                    const ui::RectF& main);

/// Bar notification card rect for a position. Shared by rendering and tests.
ui::RectF bar_notification_rect(float monitor_width, core::BarNotificationPosition position);

/// Smoothly animates between two surface layouts (expand, collapse, notification drop).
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
