#pragma once

#include "island/components/component.hpp"

#include <atomic>
#include <mutex>
#include <thread>

namespace island::components {

/// Bluetooth line element: one glyph, dimmed when the radio is off or nothing is connected.
/// Clicking the slot opens the Bluetooth card (handled by the App).
class BluetoothComponent final : public Component {
public:
    ~BluetoothComponent() override;
    std::string_view id() const override {
        return "bluetooth";
    }
    void start(ComponentServices services) override;
    void stop() override;
    Snapshot snapshot() const override;
    bool has_slot_card() const override {
        return true;
    }
    bool show_label() const;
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
