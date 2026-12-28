#pragma once

#include <memory>

namespace island::platform {

struct ResourceSample {
    double cpu_percent = 0.0;
    double ram_mb = 0.0;
    double gpu_percent = 0.0;
};

/// Samples this process CPU use, working set RAM and GPU engine use (PDH counters).
/// Start it only while the performance overlay is visible; stop it when the overlay hides.
class ResourceSampler {
public:
    ResourceSampler();
    ~ResourceSampler();
    ResourceSampler(const ResourceSampler&) = delete;
    ResourceSampler& operator=(const ResourceSampler&) = delete;

    bool start();
    void stop();
    ResourceSample sample();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    bool running_ = false;
};

} // namespace island::platform
