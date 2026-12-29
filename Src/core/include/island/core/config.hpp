#pragma once

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace island::core {

/// Glass mode setting. One switch for every surface.
enum class GlassMode {
    Off,
    Blur,
    Liquid,
};

/// Top surface mode.
enum class AppMode {
    Island, // one-line pill that reserves its strip at the top edge
    Pill,   // the same one-line pill, floats over windows without reserved space
    Bar,    // full-width top bar that reserves its strip
};

/// Where a notification drops below the bar in bar mode.
enum class BarNotificationPosition {
    Center,
    Left,
    Right,
};

/// App settings stored in %APPDATA%\dynamic-island\settings.json.
struct Settings {
    int version = 1;
    AppMode mode = AppMode::Island;
    GlassMode glass_mode = GlassMode::Off;
    std::string theme = "default";
    bool autostart = true;
    bool performance_overlay = false;
    BarNotificationPosition bar_notification_position = BarNotificationPosition::Center;
    /// Key or combo that opens the launcher (for example "Win" or "Ctrl+Space").
    std::string launcher_trigger = "Win";
    /// Explicit component on/off entries. A missing component is enabled.
    std::map<std::string, bool> components;

    bool component_enabled(const std::string& id) const {
        const auto it = components.find(id);
        return it == components.end() ? true : it->second;
    }
};

std::string_view to_string(GlassMode mode);
std::string_view to_string(AppMode mode);
std::string_view to_string(BarNotificationPosition position);
std::optional<GlassMode> glass_mode_from_string(std::string_view text);
std::optional<AppMode> app_mode_from_string(std::string_view text);
std::optional<BarNotificationPosition> bar_position_from_string(std::string_view text);

struct SettingsResult {
    bool ok = false;
    Settings settings;
    std::string error;
};

/// Parse settings from JSON. Missing fields fall back to defaults. A bad file returns ok = false.
SettingsResult parse_settings(std::string_view json);

/// Load settings from a file. Returns false on a bad file (out is then left unchanged).
bool load_settings(const std::filesystem::path& file, Settings& out, std::string& error);

/// Save settings to a file, creating parent folders.
bool save_settings(const std::filesystem::path& file, const Settings& settings, std::string& error);

} // namespace island::core
