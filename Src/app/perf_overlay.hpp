#pragma once

#include "island/platform/perf.hpp"

#include <deque>
#include <string>

namespace island::app {

/// Performance overlay state: one owner for frame timing, resource samples and overlay text.
class PerfOverlay {
public:
    /// Record one painted frame.
    void note_frame(double now_seconds);

    /// Sample CPU, RAM and GPU and refresh the overlay text (called on the sampler timer).
    void sample_resources(const island::platform::ResourceSample& sample, double now_seconds);

    /// Drop frame history (for example when the animation stops) and refresh the text.
    void reset_frames();

    /// Clear all state (used when the overlay opens or closes).
    void reset();

    double fps() const { return fps_; }
    double frame_ms() const { return frame_ms_; }
    const std::wstring& line1() const { return line1_; }
    const std::wstring& line2() const { return line2_; }

private:
    void prune_frames(double now_seconds);
    void update_frame_stats();
    void rebuild_text();

    std::deque<double> frame_times_;
    double last_frame_seconds_ = 0.0;
    double fps_ = 0.0;
    double frame_ms_ = 0.0;
    double cpu_ = 0.0;
    double ram_ = 0.0;
    double gpu_ = 0.0;
    bool resources_valid_ = false;
    std::wstring line1_;
    std::wstring line2_;
};

} // namespace island::app
