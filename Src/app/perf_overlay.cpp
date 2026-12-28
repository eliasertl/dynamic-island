#include "perf_overlay.hpp"

#include <cstdio>

namespace island::app {

void PerfOverlay::prune_frames(double now_seconds) {
    while (!frame_times_.empty() && (now_seconds - frame_times_.front()) > 1.0) {
        frame_times_.pop_front();
    }
}

void PerfOverlay::update_frame_stats() {
    if (frame_times_.size() >= 2 && frame_times_.back() > frame_times_.front()) {
        fps_ = static_cast<double>(frame_times_.size() - 1) /
               (frame_times_.back() - frame_times_.front());
    } else {
        fps_ = 0.0;
        frame_ms_ = 0.0;
    }
}

void PerfOverlay::rebuild_text() {
    wchar_t line1[128]{};
    wchar_t line2[160]{};
    if (fps_ > 0.0) {
        swprintf_s(line1, L"%.0f FPS    %.1f ms", fps_, frame_ms_);
    } else {
        swprintf_s(line1, L"idle  \u2014  no redraws");
    }
    if (resources_valid_) {
        swprintf_s(line2, L"CPU %.2f %%    RAM %.0f MB    GPU %.2f %%", cpu_, ram_, gpu_);
    } else {
        swprintf_s(line2, L"CPU \u2014    RAM \u2014    GPU \u2014");
    }
    line1_ = line1;
    line2_ = line2;
}

void PerfOverlay::note_frame(double now_seconds) {
    if (last_frame_seconds_ > 0.0 && (now_seconds - last_frame_seconds_) < 0.5) {
        frame_ms_ = (now_seconds - last_frame_seconds_) * 1000.0;
    }
    last_frame_seconds_ = now_seconds;
    frame_times_.push_back(now_seconds);
    prune_frames(now_seconds);
    update_frame_stats();
}

void PerfOverlay::sample_resources(const island::platform::ResourceSample& sample,
                                   double now_seconds) {
    cpu_ = sample.cpu_percent;
    ram_ = sample.ram_mb;
    gpu_ = sample.gpu_percent;
    resources_valid_ = true;
    prune_frames(now_seconds);
    update_frame_stats();
    rebuild_text();
}

void PerfOverlay::reset_frames() {
    frame_times_.clear();
    last_frame_seconds_ = 0.0;
    fps_ = 0.0;
    frame_ms_ = 0.0;
    rebuild_text();
}

void PerfOverlay::reset() {
    frame_times_.clear();
    last_frame_seconds_ = 0.0;
    fps_ = 0.0;
    frame_ms_ = 0.0;
    cpu_ = 0.0;
    ram_ = 0.0;
    gpu_ = 0.0;
    resources_valid_ = false;
    rebuild_text();
}

} // namespace island::app
