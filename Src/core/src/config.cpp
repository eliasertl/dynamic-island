#include "island/core/config.hpp"

#include "island/core/paths.hpp"

#include <nlohmann/json.hpp>

#include <fstream>
#include <sstream>

namespace island::core {
namespace {

constexpr int kSettingsVersion = 1;
using json = nlohmann::json;

bool read_bool(const json& obj, const char* key, bool& out, std::string& error) {
    const auto it = obj.find(key);
    if (it == obj.end()) {
        return true;
    }
    if (!it->is_boolean()) {
        error = std::string("'") + key + "' must be a boolean";
        return false;
    }
    out = it->get<bool>();
    return true;
}

bool read_string(const json& obj, const char* key, std::string& out, std::string& error) {
    const auto it = obj.find(key);
    if (it == obj.end()) {
        return true;
    }
    if (!it->is_string()) {
        error = std::string("'") + key + "' must be a string";
        return false;
    }
    out = it->get<std::string>();
    return true;
}

} // namespace

std::string_view to_string(GlassMode mode) {
    switch (mode) {
    case GlassMode::Off:
        return "off";
    case GlassMode::Blur:
        return "blur";
    case GlassMode::Liquid:
        return "liquid";
    }
    return "off";
}

std::string_view to_string(AppMode mode) {
    switch (mode) {
    case AppMode::Island:
        return "island";
    case AppMode::Pill:
        return "pill";
    case AppMode::Bar:
        return "bar";
    }
    return "island";
}

std::optional<GlassMode> glass_mode_from_string(std::string_view text) {
    if (text == "off") {
        return GlassMode::Off;
    }
    if (text == "blur") {
        return GlassMode::Blur;
    }
    if (text == "liquid") {
        return GlassMode::Liquid;
    }
    return std::nullopt;
}

std::string_view to_string(BarNotificationPosition position) {
    switch (position) {
    case BarNotificationPosition::Center:
        return "center";
    case BarNotificationPosition::Left:
        return "left";
    case BarNotificationPosition::Right:
        return "right";
    }
    return "center";
}

std::optional<AppMode> app_mode_from_string(std::string_view text) {
    if (text == "island") {
        return AppMode::Island;
    }
    if (text == "pill") {
        return AppMode::Pill;
    }
    if (text == "bar") {
        return AppMode::Bar;
    }
    return std::nullopt;
}

std::optional<BarNotificationPosition> bar_position_from_string(std::string_view text) {
    if (text == "center") {
        return BarNotificationPosition::Center;
    }
    if (text == "left") {
        return BarNotificationPosition::Left;
    }
    if (text == "right") {
        return BarNotificationPosition::Right;
    }
    return std::nullopt;
}

SettingsResult parse_settings(std::string_view text) {
    SettingsResult result;
    const json root = json::parse(text.begin(), text.end(), nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        result.error = "settings are not valid JSON";
        return result;
    }

    Settings settings;

    const auto version_it = root.find("version");
    if (version_it != root.end()) {
        if (!version_it->is_number_integer()) {
            result.error = "'version' must be an integer";
            return result;
        }
        settings.version = version_it->get<int>();
        if (settings.version != kSettingsVersion) {
            result.error = "unsupported settings version " + std::to_string(settings.version);
            return result;
        }
    }

    std::string mode;
    if (!read_string(root, "mode", mode, result.error)) {
        return result;
    }
    if (!mode.empty()) {
        const auto parsed = app_mode_from_string(mode);
        if (!parsed) {
            result.error = "unknown app mode '" + mode + "'";
            return result;
        }
        settings.mode = *parsed;
    }

    std::string glass;
    if (!read_string(root, "glassMode", glass, result.error)) {
        return result;
    }
    if (!glass.empty()) {
        const auto parsed = glass_mode_from_string(glass);
        if (!parsed) {
            result.error = "unknown glass mode '" + glass + "'";
            return result;
        }
        settings.glass_mode = *parsed;
    }

    if (!read_string(root, "theme", settings.theme, result.error)) {
        return result;
    }
    if (settings.theme.empty()) {
        result.error = "'theme' must not be empty";
        return result;
    }

    if (!read_bool(root, "autostart", settings.autostart, result.error)) {
        return result;
    }
    if (!read_bool(root, "performanceOverlay", settings.performance_overlay, result.error)) {
        return result;
    }

    std::string bar_position;
    if (!read_string(root, "barNotificationPosition", bar_position, result.error)) {
        return result;
    }
    if (!bar_position.empty()) {
        const auto parsed = bar_position_from_string(bar_position);
        if (!parsed) {
            result.error = "unknown bar notification position '" + bar_position + "'";
            return result;
        }
        settings.bar_notification_position = *parsed;
    }

    if (!read_string(root, "launcherTrigger", settings.launcher_trigger, result.error)) {
        return result;
    }
    if (settings.launcher_trigger.empty()) {
        result.error = "'launcherTrigger' must not be empty";
        return result;
    }

    const auto components_it = root.find("components");
    if (components_it != root.end()) {
        if (!components_it->is_object()) {
            result.error = "'components' must be an object";
            return result;
        }
        for (const auto& [id, value] : components_it->items()) {
            if (id.empty() || !value.is_boolean()) {
                result.error = "component entries must be booleans with a name";
                return result;
            }
            settings.components[id] = value.get<bool>();
        }
    }

    result.settings = std::move(settings);
    result.ok = true;
    return result;
}

bool load_settings(const std::filesystem::path& file, Settings& out, std::string& error) {
    std::ifstream stream(file, std::ios::binary);
    if (!stream) {
        error = "cannot open '" + to_utf8(file) + "'";
        return false;
    }
    std::ostringstream buffer;
    buffer << stream.rdbuf();
    SettingsResult result = parse_settings(buffer.str());
    if (!result.ok) {
        error = result.error;
        return false;
    }
    out = std::move(result.settings);
    return true;
}

bool save_settings(const std::filesystem::path& file, const Settings& settings,
                   std::string& error) {
    if (!ensure_directory(file.parent_path(), error)) {
        return false;
    }
    json components = json::object();
    for (const auto& [id, enabled] : settings.components) {
        if (!enabled) {
            components[id] = false;
        }
    }
    const json root = {
        {"version", kSettingsVersion},
        {"mode", std::string(to_string(settings.mode))},
        {"glassMode", std::string(to_string(settings.glass_mode))},
        {"theme", settings.theme},
        {"autostart", settings.autostart},
        {"performanceOverlay", settings.performance_overlay},
        {"barNotificationPosition", std::string(to_string(settings.bar_notification_position))},
        {"launcherTrigger", settings.launcher_trigger},
        {"components", components},
    };
    std::ofstream stream(file, std::ios::binary | std::ios::trunc);
    if (!stream) {
        error = "cannot write '" + to_utf8(file) + "'";
        return false;
    }
    stream << root.dump(2) << '\n';
    if (!stream) {
        error = "failed to write '" + to_utf8(file) + "'";
        return false;
    }
    return true;
}

} // namespace island::core
