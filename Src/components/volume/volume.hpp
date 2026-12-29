#pragma once

#include "island/components/component.hpp"

#include <atomic>
#include <memory>
#include <thread>

namespace island::components {

/// Volume and brightness: default playback volume/mute and built-in display brightness.
class VolumeComponent final : public Component {
public:
    ~VolumeComponent() override;
    std::string_view id() const override {
        return "volume";
    }
    void start(ComponentServices services) override;
    void stop() override;
    Snapshot snapshot() const override;
    int next_tick_ms() const override;
    void tick() override;
    bool activate() override;
    bool handle_key(wchar_t ch) override;
    std::vector<Action> actions() const override;
    void render(ui::Renderer& renderer, const ui::RectF& rect, const ViewStyle& style) override;

private:
    struct Shared;
    void refresh_brightness();
    void run_audio_listener(std::shared_ptr<Shared> shared, void* stop_event);
    std::shared_ptr<Shared> shared_;
    std::thread worker_;
    void* stop_event_ = nullptr;
    bool brightness_ok_ = false;
    int brightness_ = -1;
};

} // namespace island::components
