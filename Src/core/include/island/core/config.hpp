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
    int version = 3;
    AppMode mode = AppMode::Island;
    GlassMode glass_mode = GlassMode::Off;
    std::string theme = "default";
    bool autostart = true;
    bool performance_overlay = false;
    BarNotificationPosition bar_notification_position = BarNotificationPosition::Center;
    /// Key or combo that opens the launcher (for example "Win" or "Ctrl+Space").
    std::string launcher_trigger = "Win";
    /// Key or combo that opens the Control Panel flyout (default Ctrl+Alt+C).
    std::string flyout_trigger = "Ctrl+Alt+C";
    /// Explicit component on/off entries. A missing component is enabled.
    std::map<std::string, bool> components;
    /// Options per component (for example clock format); missing values use defaults.
    std::map<std::string, std::map<std::string, std::string>> component_options;
    /// Per-state glyph overrides: component id -> state key -> 4 or 5 hex digit codepoint.
    std::map<std::string, std::map<std::string, std::string>> icon_overrides;
    /// Installed extension id -> enabled. An extension is off unless enabled by the user.
    std::map<std::string, bool> extensions;
    /// Revoked extension permissions: extension id -> permission -> granted (only false is
    /// stored; a missing entry means granted).
    std::map<std::string, std::map<std::string, bool>> extension_permissions;
    /// Last Settings window pane ("Components", "Shortcuts", ...).
    std::string last_pane = "Appearance";
    /// Active profile name ("default" or a folder under profiles\).
    std::string active_profile = "default";
    /// Glass strength override from Settings > Appearance; negative uses the theme token.
    float glass_strength = -1.0f;
    /// App colour variant: "auto" follows Windows, "light" or "dark" overrides it.
    std::string theme_variant = "auto";

    bool component_enabled(const std::string& id) const {
        const auto it = components.find(id);
        return it == components.end() ? true : it->second;
    }
    bool extension_enabled(const std::string& id) const {
        const auto it = extensions.find(id);
        return it == extensions.end() ? false : it->second;
    }
    bool extension_permission_granted(const std::string& id, const std::string& permission) const {
        const auto ext_it = extension_permissions.find(id);
        if (ext_it == extension_permissions.end()) {
            return true;
        }
        const auto perm_it = ext_it->second.find(permission);
        return perm_it == ext_it->second.end() ? true : perm_it->second;
    }
    std::string option(const std::string& component, const std::string& key,
                       const std::string& fallback = {}) const {
        const auto component_it = component_options.find(component);
        if (component_it == component_options.end()) {
            return fallback;
        }
        const auto value_it = component_it->second.find(key);
        return value_it == component_it->second.end() ? fallback : value_it->second;
    }
};

std::string_view to_string(GlassMode mode);
std::string_view to_string(AppMode mode);
std::string_view to_string(BarNotificationPosition position);

/// True for the supported theme variant values: "auto", "light" and "dark".
bool theme_variant_valid(std::string_view text);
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
