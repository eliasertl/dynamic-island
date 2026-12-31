#include "island/core/config.hpp"

#include "island/core/paths.hpp"

#include <nlohmann/json.hpp>

#include <cmath>
#include <fstream>
#include <sstream>

namespace island::core {
namespace {

constexpr int kSettingsVersion = 3;
// Version 1 files have no themeVariant; it defaults to "auto" (today's look).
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
        const int version = version_it->get<int>();
        if (version < 1 || version > kSettingsVersion) {
            result.error = "unsupported settings version " + std::to_string(version);
            return result;
        }
    }
    // The in-memory settings always use the current version; older files migrate by defaults.
    settings.version = kSettingsVersion;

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

    if (!read_string(root, "flyoutTrigger", settings.flyout_trigger, result.error)) {
        return result;
    }
    if (settings.flyout_trigger.empty()) {
        result.error = "'flyoutTrigger' must not be empty";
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

    const auto options_it = root.find("componentOptions");
    if (options_it != root.end()) {
        if (!options_it->is_object()) {
            result.error = "'componentOptions' must be an object";
            return result;
        }
        for (const auto& [id, values] : options_it->items()) {
            if (id.empty() || !values.is_object()) {
                result.error = "component option groups must be objects with a component name";
                return result;
            }
            for (const auto& [key, value] : values.items()) {
                if (key.empty() || !value.is_string()) {
                    result.error = "component option values must be strings";
                    return result;
                }
                settings.component_options[id][key] = value.get<std::string>();
            }
        }
    }

    const auto overrides_it = root.find("iconOverrides");
    if (overrides_it != root.end()) {
        if (!overrides_it->is_object()) {
            result.error = "'iconOverrides' must be an object";
            return result;
        }
        auto hex_valid = [](const std::string& glyph) {
            if (glyph.size() < 4 || glyph.size() > 5) {
                return false;
            }
            for (const char ch : glyph) {
                const bool hex = (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f') ||
                                 (ch >= 'A' && ch <= 'F');
                if (!hex) {
                    return false;
                }
            }
            return true;
        };
        for (const auto& [id, values] : overrides_it->items()) {
            if (id.empty() || !values.is_object()) {
                result.error = "icon override groups must be objects with a component name";
                return result;
            }
            for (const auto& [state, glyph] : values.items()) {
                if (state.empty() || !glyph.is_string() || !hex_valid(glyph.get<std::string>())) {
                    result.error = "icon overrides must be 4 or 5 hex digit codepoints";
                    return result;
                }
                settings.icon_overrides[id][state] = glyph.get<std::string>();
            }
        }
    }

    const auto extensions_it = root.find("extensions");
    if (extensions_it != root.end()) {
        if (!extensions_it->is_object()) {
            result.error = "'extensions' must be an object";
            return result;
        }
        for (const auto& [id, value] : extensions_it->items()) {
            if (id.empty() || !value.is_boolean()) {
                result.error = "extension entries must be booleans with an id";
                return result;
            }
            settings.extensions[id] = value.get<bool>();
        }
    }

    const auto permissions_it = root.find("extensionPermissions");
    if (permissions_it != root.end()) {
        if (!permissions_it->is_object()) {
            result.error = "'extensionPermissions' must be an object";
            return result;
        }
        for (const auto& [id, values] : permissions_it->items()) {
            if (id.empty() || !values.is_object()) {
                result.error = "extension permission groups must be objects with an id";
                return result;
            }
            for (const auto& [name, granted] : values.items()) {
                if (name.empty() || !granted.is_boolean()) {
                    result.error = "extension permission values must be booleans";
                    return result;
                }
                settings.extension_permissions[id][name] = granted.get<bool>();
            }
        }
    }

    if (!read_string(root, "lastPane", settings.last_pane, result.error)) {
        return result;
    }
    if (settings.last_pane.empty()) {
        settings.last_pane = "Appearance";
    }

    if (!read_string(root, "activeProfile", settings.active_profile, result.error)) {
        return result;
    }
    if (settings.active_profile.empty() || settings.active_profile.find('/') != std::string::npos ||
        settings.active_profile.find('\\') != std::string::npos ||
        settings.active_profile == ".." || settings.active_profile == ".") {
        result.error = "'activeProfile' must be a plain profile name";
        return result;
    }

    const auto strength_it = root.find("glassStrength");
    if (strength_it != root.end()) {
        if (!strength_it->is_number() || !std::isfinite(strength_it->get<float>())) {
            result.error = "'glassStrength' must be a number";
            return result;
        }
        settings.glass_strength = strength_it->get<float>();
        // -1 means "use the theme token"; otherwise the slider value is 0 to 1.
        if ((settings.glass_strength < 0.0f && settings.glass_strength != -1.0f) ||
            settings.glass_strength > 1.0f) {
            result.error = "'glassStrength' must be -1 (theme value) or between 0 and 1";
            return result;
        }
    }

    if (!read_string(root, "themeVariant", settings.theme_variant, result.error)) {
        return result;
    }
    if (!theme_variant_valid(settings.theme_variant)) {
        result.error = "'themeVariant' must be auto, light or dark";
        return result;
    }

    result.settings = std::move(settings);
    result.ok = true;
    return result;
}

bool theme_variant_valid(std::string_view text) {
    return text == "auto" || text == "light" || text == "dark";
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
    json options = json::object();
    for (const auto& [id, values] : settings.component_options) {
        json group = json::object();
        for (const auto& [key, value] : values) {
            group[key] = value;
        }
        options[id] = std::move(group);
    }
    json extensions = json::object();
    for (const auto& [id, enabled] : settings.extensions) {
        if (enabled) {
            extensions[id] = true;
        }
    }
    json extension_permissions = json::object();
    for (const auto& [id, values] : settings.extension_permissions) {
        json group = json::object();
        for (const auto& [name, granted] : values) {
            if (!granted) {
                group[name] = false;
            }
        }
        if (!group.empty()) {
            extension_permissions[id] = std::move(group);
        }
    }
    json icon_overrides = json::object();
    for (const auto& [id, values] : settings.icon_overrides) {
        json group = json::object();
        for (const auto& [state, glyph] : values) {
            if (!glyph.empty()) {
                group[state] = glyph;
            }
        }
        if (!group.empty()) {
            icon_overrides[id] = std::move(group);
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
        {"flyoutTrigger", settings.flyout_trigger},
        {"components", components},
        {"componentOptions", options},
        {"iconOverrides", icon_overrides},
        {"extensions", extensions},
        {"extensionPermissions", extension_permissions},
        {"lastPane", settings.last_pane},
        {"activeProfile", settings.active_profile},
        {"glassStrength", settings.glass_strength},
        {"themeVariant", settings.theme_variant},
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
