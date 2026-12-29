#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace island::launcher {

/// Key or combo that opens the launcher. The default is a tap of the Windows key alone.
struct TriggerCombo {
    bool ctrl = false;
    bool alt = false;
    bool shift = false;
    bool win = true;
    // Virtual key for a combo with a non-modifier key; 0 means the Win key itself.
    std::uint32_t key = 0;
};

/// Default trigger: tap the Windows key alone.
inline TriggerCombo default_trigger() {
    return TriggerCombo{};
}

/// Parse a rebind text such as "Win", "Ctrl+Space" or "Alt+Shift+K".
std::optional<TriggerCombo> parse_trigger(std::wstring_view text);

/// Canonical text for a trigger ("Win", "Ctrl+Space").
std::wstring format_trigger(const TriggerCombo& combo);

/// Result of a key event from the tap state machine.
struct TapDecision {
    bool open = false;
    bool suppress = false; // swallow this key-up so the Start menu does not open
};

/// Detects a tap of the trigger key/combo. Win+key combinations never trigger and are never
/// swallowed; only the key-up of a pure Win tap is suppressed.
class TapDetector {
public:
    explicit TapDetector(TriggerCombo combo = default_trigger());
    void set_combo(const TriggerCombo& combo);
    const TriggerCombo& combo() const {
        return combo_;
    }

    void on_key_down(std::uint32_t vk, std::uint64_t time_ms);
    TapDecision on_key_up(std::uint32_t vk, std::uint64_t time_ms);

    std::uint64_t tap_window_ms = 400;

private:
    bool modifiers_match() const;
    void update_modifier(std::uint32_t vk, bool down);

    TriggerCombo combo_;
    bool ctrl_held_ = false;
    bool alt_held_ = false;
    bool shift_held_ = false;
    bool win_held_ = false;
    bool candidate_ = false;
    bool interrupted_ = false;
    bool trigger_down_ = false;
    std::uint64_t start_ms_ = 0;
    std::uint32_t trigger_vk_ = 0;
};

} // namespace island::launcher
