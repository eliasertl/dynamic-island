#pragma once

#include "island/components/component.hpp"

#include <atomic>
#include <mutex>
#include <thread>

namespace island::components {

/// Wi-Fi line element: signal glyph, SSID and radio state. Clicking the slot opens the Wi-Fi
/// card (handled by the App). Polls the radio state on a worker thread every 5 s.
class WifiComponent final : public Component {
public:
    ~WifiComponent() override;
    std::string_view id() const override {
        return "wifi";
    }
    void start(ComponentServices services) override;
    void stop() override;
    Snapshot snapshot() const override;
    bool has_slot_card() const override {
        return true;
    }
    bool show_ssid() const;
    void render(ui::Renderer& renderer, const ui::RectF& rect, const ViewStyle& style) override;

private:
    void run_worker();
    mutable std::mutex mutex_;
    Snapshot cached_;
    bool ready_ = false;
    std::thread worker_;
    std::atomic<bool> stopping_{false};
    void* stop_event_ = nullptr;
};

} // namespace island::components
