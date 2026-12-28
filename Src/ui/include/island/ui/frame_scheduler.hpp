#pragma once

namespace island::ui {

/// Decides when a surface draws and when it runs a frame timer.
/// Idle means no dirty content and no animation: no timer and no redraws.
class FrameScheduler {
public:
    /// Content changed. The surface needs one redraw.
    void invalidate() {
        dirty_ = true;
    }

    void set_animating(bool animating) {
        animating_ = animating;
    }
    bool animating() const {
        return animating_;
    }
    bool dirty() const {
        return dirty_;
    }

    /// No redraws and no timer while idle.
    bool idle() const {
        return !dirty_ && !animating_;
    }

    /// True when a frame should be drawn now.
    bool needs_frame() const {
        return dirty_ || animating_;
    }

    /// True when the host must run the frame timer (only while a visible animation runs).
    bool needs_timer() const {
        return animating_;
    }

    /// Called right before the host draws a frame. Clears the dirty flag.
    void begin_frame() {
        dirty_ = false;
    }

private:
    bool dirty_ = false;
    bool animating_ = false;
};

} // namespace island::ui
