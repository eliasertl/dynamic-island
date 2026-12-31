#pragma once

#include "island/core/config.hpp"
#include "island/core/theme.hpp"
#include "island/ui/renderer.hpp"
#include "island/ui/shapes.hpp"

#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace island::components {

/// A launcher action exposed by a component.
struct Action {
    std::wstring title;
    std::wstring subtitle;
    std::function<void()> run;
    std::wstring id;     // optional stable id; defaults to the title
    std::wstring symbol; // optional icon glyph for the launcher
};

/// Services the app gives to every component.
struct ComponentServices {
    std::function<void()> request_redraw; // thread-safe
    std::filesystem::path data_dir;
    std::filesystem::path cache_dir;
    /// Options from Settings > Components for this component (for example format, units).
    std::map<std::string, std::string> options;
};

/// What a component shows in its slot and in a live activity.
struct Snapshot {
    std::wstring symbol;    // Segoe Fluent Icons glyph
    std::wstring value;     // primary value
    std::wstring detail;    // secondary line
    std::wstring compact;   // short text for compact bar items; empty uses value
    float progress = -1.0f; // 0..1, negative hides the progress bar
    // Icon state key for overrides ("default", "full", "mute", "play", "rain", ...).
    std::wstring state;
    // Draw the glyph in the muted colour (for example Bluetooth when off or not connected).
    bool dim = false;
};

struct ViewStyle {
    const core::Theme& theme;
    bool dark_variant = false;
    float dpi = 96.0f;
    // Per-element row options (Settings > Menu bar). 0 means the theme default.
    float icon_size = 0.0f;
    float text_size = 0.0f;
    bool icon_only = false;
    // Show only the text (no glyph), for example the Clock text-only option.
    bool text_only = false;
    // Per-state glyph overrides (state key -> Segoe Fluent glyph). May be null.
    const std::map<std::string, std::string>* icon_overrides = nullptr;
};

/// Built-in component interface. One component owns one folder in Src/components/.
class Component {
public:
    virtual ~Component() = default;
    virtual std::string_view id() const = 0;

    /// Called once at startup with app services. Start background work here.
    virtual void start(ComponentServices services) {
        services_ = std::move(services);
    }
    /// Stop background work before destruction.
    virtual void stop() {}

    virtual Snapshot snapshot() const = 0;

    /// True while this component owns a live activity (running timer, stopwatch, media).
    virtual bool live_activity() const {
        return false;
    }
    /// Snapshot shown in the island activity body or a detached activity shape.
    virtual Snapshot activity() const {
        return snapshot();
    }

    /// Delay in ms until the next timed update; 0 means no timer is needed.
    virtual int next_tick_ms() const {
        return 0;
    }
    /// Called when the app timer fires for this component.
    virtual void tick() {}

    /// Keyboard input when this component has focus. Return true when it consumed the key.
    virtual bool handle_key(wchar_t ch) {
        (void)ch;
        return false;
    }
    /// Primary click / Enter action. Return true when state changed.
    virtual bool activate() {
        return false;
    }
    /// Secondary action (Shift+Enter). Return true when state changed.
    virtual bool secondary() {
        return false;
    }

    /// Launcher and quick actions exposed by this component.
    virtual std::vector<Action> actions() const {
        return {};
    }

    /// Draw the component inside rect using theme tokens and the renderer.
    virtual void render(ui::Renderer& renderer, const ui::RectF& rect, const ViewStyle& style) = 0;

    /// True when the component opens its own anchored card when its line slot is clicked
    /// (Wi-Fi and Bluetooth). The App handles the click and card.
    virtual bool has_slot_card() const {
        return false;
    }

protected:
    ComponentServices services_;
};

} // namespace island::components
