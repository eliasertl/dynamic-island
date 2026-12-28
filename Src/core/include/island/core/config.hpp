#pragma once

#include <filesystem>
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
    Island,
    Bar,
};

/// App settings stored in %APPDATA%\dynamic-island\settings.json.
struct Settings {
    int version = 1;
    AppMode mode = AppMode::Island;
    GlassMode glass_mode = GlassMode::Off;
    std::string theme = "default";
    bool autostart = true;
    bool performance_overlay = false;
};

std::string_view to_string(GlassMode mode);
std::string_view to_string(AppMode mode);
std::optional<GlassMode> glass_mode_from_string(std::string_view text);
std::optional<AppMode> app_mode_from_string(std::string_view text);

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
