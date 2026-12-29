#pragma once

#include "island/components/component.hpp"

#include <chrono>
#include <cstdint>

namespace island::components {

/// Timer, stopwatch and pomodoro. A running timer is a live activity.
class TimersComponent final : public Component {
public:
    std::string_view id() const override {
        return "timers";
    }
    Snapshot snapshot() const override;
    bool live_activity() const override;
    int next_tick_ms() const override;
    void tick() override;
    bool handle_key(wchar_t ch) override;
    bool activate() override;
    bool secondary() override;
    void render(ui::Renderer& renderer, const ui::RectF& rect, const ViewStyle& style) override;

private:
    enum class Mode {
        Timer,
        Stopwatch,
        Pomodoro,
    };
    int64_t elapsed_ms() const;
    int64_t total_ms() const;
    std::wstring format(int64_t ms) const;
    std::wstring mode_name() const;
    void select_mode(Mode mode);
    void reset();

    Mode mode_ = Mode::Timer;
    bool running_ = false;
    std::chrono::steady_clock::time_point started_{};
    int64_t accumulated_ms_ = 0;
};

} // namespace island::components
