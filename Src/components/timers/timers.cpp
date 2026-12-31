#include "timers.hpp"

#include "island/components/render_chip.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace island::components {
namespace {

constexpr int64_t kTimerMs = 5 * 60 * 1000;
constexpr int64_t kDefaultPomodoroMs = 25 * 60 * 1000;

} // namespace

int64_t TimersComponent::total_ms() const {
    switch (mode_) {
    case Mode::Timer: {
        // Settings > Components option "minutes" (default 5, range 1 to 180).
        const auto it = services_.options.find("minutes");
        if (it != services_.options.end()) {
            const int minutes = std::clamp(std::atoi(it->second.c_str()), 1, 180);
            return static_cast<int64_t>(minutes) * 60 * 1000;
        }
        return kTimerMs;
    }
    case Mode::Stopwatch:
        return 0;
    case Mode::Pomodoro: {
        // Settings > Components option "pomodoro" (minutes presets, default 25).
        const auto it = services_.options.find("pomodoro");
        if (it != services_.options.end()) {
            const int minutes = std::clamp(std::atoi(it->second.c_str()), 1, 180);
            return static_cast<int64_t>(minutes) * 60 * 1000;
        }
        return kDefaultPomodoroMs;
    }
    }
    return 0;
}

int64_t TimersComponent::elapsed_ms() const {
    int64_t elapsed = accumulated_ms_;
    if (running_) {
        const auto now = std::chrono::steady_clock::now();
        elapsed += std::chrono::duration_cast<std::chrono::milliseconds>(now - started_).count();
    }
    return std::max<int64_t>(0, elapsed);
}

std::wstring TimersComponent::format(int64_t ms) const {
    if (mode_ == Mode::Stopwatch) {
        const int64_t total_seconds = ms / 1000;
        wchar_t buffer[32]{};
        if (total_seconds >= 3600) {
            swprintf_s(buffer, L"%lld:%02lld:%02lld", total_seconds / 3600,
                       (total_seconds / 60) % 60, total_seconds % 60);
        } else {
            swprintf_s(buffer, L"%02lld:%02lld", total_seconds / 60, total_seconds % 60);
        }
        return buffer;
    }
    const int64_t remaining = std::max<int64_t>(0, total_ms() - ms);
    const int64_t seconds = (remaining + 999) / 1000;
    wchar_t buffer[32]{};
    if (seconds >= 3600) {
        swprintf_s(buffer, L"%lld:%02lld:%02lld", seconds / 3600, (seconds / 60) % 60,
                   seconds % 60);
    } else {
        swprintf_s(buffer, L"%02lld:%02lld", seconds / 60, seconds % 60);
    }
    return buffer;
}

std::wstring TimersComponent::mode_name() const {
    switch (mode_) {
    case Mode::Timer:
        return L"Timer";
    case Mode::Stopwatch:
        return L"Stopwatch";
    case Mode::Pomodoro:
        return L"Pomodoro";
    }
    return L"Timer";
}

void TimersComponent::select_mode(Mode mode) {
    mode_ = mode;
    reset();
}

void TimersComponent::reset() {
    running_ = false;
    accumulated_ms_ = 0;
}

bool TimersComponent::live_activity() const {
    return running_ || elapsed_ms() > 0;
}

int TimersComponent::next_tick_ms() const {
    if (!running_) {
        return 0;
    }
    const int64_t elapsed = elapsed_ms();
    const int64_t into_second = elapsed % 1000;
    return static_cast<int>(1000 - into_second + 20);
}

void TimersComponent::tick() {
    if (running_ && mode_ != Mode::Stopwatch && elapsed_ms() >= total_ms()) {
        // End at once when the countdown reaches zero: no lingering done state.
        reset();
    }
    if (services_.request_redraw) {
        services_.request_redraw();
    }
}

Snapshot TimersComponent::snapshot() const {
    Snapshot s;
    s.symbol = L"\uE916"; // stopwatch
    s.state = L"default";
    s.value = format(elapsed_ms());
    s.detail = mode_name();
    s.compact = s.value;
    if (mode_ != Mode::Stopwatch && live_activity()) {
        s.progress = std::clamp(static_cast<float>(elapsed_ms()) / static_cast<float>(total_ms()),
                                0.0f, 1.0f);
    }
    return s;
}

bool TimersComponent::handle_key(wchar_t ch) {
    switch (ch) {
    case L'1':
        select_mode(Mode::Timer);
        break;
    case L'2':
        select_mode(Mode::Stopwatch);
        break;
    case L'3':
        select_mode(Mode::Pomodoro);
        break;
    case L'r':
    case L'R':
        reset();
        break;
    case L' ':
        return activate();
    default:
        return false;
    }
    if (services_.request_redraw) {
        services_.request_redraw();
    }
    return true;
}

bool TimersComponent::activate() {
    if (running_) {
        accumulated_ms_ = elapsed_ms();
        running_ = false;
    } else {
        if (mode_ != Mode::Stopwatch && accumulated_ms_ >= total_ms()) {
            accumulated_ms_ = 0;
        }
        started_ = std::chrono::steady_clock::now();
        running_ = true;
    }
    if (services_.request_redraw) {
        services_.request_redraw();
    }
    return true;
}

bool TimersComponent::secondary() {
    reset();
    if (services_.request_redraw) {
        services_.request_redraw();
    }
    return true;
}

void TimersComponent::render(ui::Renderer& renderer, const ui::RectF& rect,
                             const ViewStyle& style) {
    const Snapshot s = snapshot();
    render_chip(renderer, rect, style, s, is_compact(rect));
}

} // namespace island::components
