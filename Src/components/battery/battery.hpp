#pragma once

#include "island/components/component.hpp"

#include <atomic>
#include <mutex>
#include <thread>

namespace island::components {

/// Battery level, charging state and time left from GetSystemPowerStatus.
/// Updates on power events (plug/unplug, battery saver) through a message-only window and
/// keeps a 30 s tick as a fallback.
class BatteryComponent final : public Component {
public:
    ~BatteryComponent() override;
    std::string_view id() const override {
        return "battery";
    }
    void start(ComponentServices services) override;
    void stop() override;
    Snapshot snapshot() const override;
    int next_tick_ms() const override;
    void render(ui::Renderer& renderer, const ui::RectF& rect, const ViewStyle& style) override;

private:
    void update();
    void run_power_listener();

public:
    // Worker thread uses tick() to refresh and request a redraw; it is thread-safe.
    void tick() override;

private:
    bool option_on(const char* key, bool fallback) const;
    mutable std::mutex mutex_;
    Snapshot cached_;
    bool valid_ = false;
    std::thread worker_;
    std::atomic<void*> notify_hwnd_{nullptr};
    std::atomic<bool> stopping_{false};
};

} // namespace island::components
