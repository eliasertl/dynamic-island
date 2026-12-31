#include "island/core/config.hpp"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <string>

using namespace island::core;

TEST_CASE("valid settings parse", "[core][config]") {
    const SettingsResult result = parse_settings(R"({
        "version": 1,
        "mode": "bar",
        "glassMode": "liquid",
        "theme": "midnight",
        "autostart": false,
        "performanceOverlay": true
    })");
    REQUIRE(result.ok);
    REQUIRE(result.settings.version == 3);
    REQUIRE(result.settings.mode == AppMode::Bar);
    REQUIRE(result.settings.glass_mode == GlassMode::Liquid);
    REQUIRE(result.settings.theme == "midnight");
    REQUIRE_FALSE(result.settings.autostart);
    REQUIRE(result.settings.performance_overlay);
}

TEST_CASE("missing settings fields fall back to defaults", "[core][config]") {
    const SettingsResult result = parse_settings(R"({"version": 1, "glassMode": "blur"})");
    REQUIRE(result.ok);
    const Settings defaults;
    REQUIRE(result.settings.mode == defaults.mode);
    REQUIRE(result.settings.glass_mode == GlassMode::Blur);
    REQUIRE(result.settings.theme == defaults.theme);
    REQUIRE(result.settings.autostart == defaults.autostart);
    REQUIRE(result.settings.performance_overlay == defaults.performance_overlay);
}

TEST_CASE("bad settings are rejected", "[core][config]") {
    REQUIRE_FALSE(parse_settings("not json").ok);
    REQUIRE_FALSE(parse_settings("[]").ok);
    REQUIRE_FALSE(parse_settings(R"({"version": 99})").ok);
    REQUIRE_FALSE(parse_settings(R"({"version": "1"})").ok);
    REQUIRE_FALSE(parse_settings(R"({"glassMode": "sparkle"})").ok);
    REQUIRE_FALSE(parse_settings(R"({"mode": "sidebar"})").ok);
    REQUIRE_FALSE(parse_settings(R"({"autostart": "yes"})").ok);
    REQUIRE_FALSE(parse_settings(R"({"theme": ""})").ok);
}

TEST_CASE("settings load and save round trip", "[core][config]") {
    const std::filesystem::path fixture =
        std::filesystem::path(ISLAND_SOURCE_DIR) / "Tests" / "fixtures" / "settings.json";
    Settings loaded;
    std::string error;
    REQUIRE(load_settings(fixture, loaded, error));
    REQUIRE(loaded.glass_mode == GlassMode::Blur);
    REQUIRE(loaded.mode == AppMode::Island);
    REQUIRE(loaded.autostart);
    REQUIRE(loaded.bar_notification_position == BarNotificationPosition::Center);

    const std::filesystem::path temp =
        std::filesystem::temp_directory_path() / "island_test_settings.json";
    Settings changed = loaded;
    changed.glass_mode = GlassMode::Liquid;
    changed.performance_overlay = true;
    changed.theme = "night";
    REQUIRE(save_settings(temp, changed, error));
    Settings reloaded;
    REQUIRE(load_settings(temp, reloaded, error));
    REQUIRE(reloaded.glass_mode == GlassMode::Liquid);
    REQUIRE(reloaded.performance_overlay);
    REQUIRE(reloaded.theme == "night");
    std::error_code ec;
    std::filesystem::remove(temp, ec);

    REQUIRE_FALSE(load_settings(fixture.parent_path() / "missing.json", loaded, error));
}

TEST_CASE("bar notification position and component toggles parse and save", "[core][config]") {
    const SettingsResult result = parse_settings(R"({
        "version": 1,
        "barNotificationPosition": "right",
        "components": {"weather": false, "clock": true}
    })");
    REQUIRE(result.ok);
    REQUIRE(result.settings.bar_notification_position == BarNotificationPosition::Right);
    REQUIRE_FALSE(result.settings.component_enabled("weather"));
    REQUIRE(result.settings.component_enabled("clock"));
    REQUIRE(result.settings.component_enabled("media"));

    REQUIRE_FALSE(parse_settings(R"({"barNotificationPosition": "top"})").ok);
    REQUIRE_FALSE(parse_settings(R"({"components": []})").ok);
    REQUIRE_FALSE(parse_settings(R"({"components": {"clock": "off"}})").ok);

    const std::filesystem::path temp =
        std::filesystem::temp_directory_path() / "island_test_settings_components.json";
    Settings settings;
    settings.bar_notification_position = BarNotificationPosition::Left;
    settings.components["weather"] = false;
    std::string error;
    REQUIRE(save_settings(temp, settings, error));
    Settings reloaded;
    REQUIRE(load_settings(temp, reloaded, error));
    REQUIRE(reloaded.bar_notification_position == BarNotificationPosition::Left);
    REQUIRE_FALSE(reloaded.component_enabled("weather"));
    REQUIRE(reloaded.component_enabled("clock"));
    std::error_code ec;
    std::filesystem::remove(temp, ec);

    REQUIRE(to_string(BarNotificationPosition::Center) == "center");
}

TEST_CASE("launcher trigger setting parses, validates and saves", "[core][config]") {
    const Settings defaults;
    REQUIRE(defaults.launcher_trigger == "Win");
    const SettingsResult result =
        parse_settings(R"({"version": 1, "launcherTrigger": "Ctrl+Space"})");
    REQUIRE(result.ok);
    REQUIRE(result.settings.launcher_trigger == "Ctrl+Space");
    REQUIRE_FALSE(parse_settings(R"({"launcherTrigger": ""})").ok);
    REQUIRE_FALSE(parse_settings(R"({"launcherTrigger": 7})").ok);

    const std::filesystem::path temp =
        std::filesystem::temp_directory_path() / "island_test_settings_trigger.json";
    Settings settings;
    settings.launcher_trigger = "Alt+Space";
    std::string error;
    REQUIRE(save_settings(temp, settings, error));
    Settings reloaded;
    REQUIRE(load_settings(temp, reloaded, error));
    REQUIRE(reloaded.launcher_trigger == "Alt+Space");
    std::error_code ec;
    std::filesystem::remove(temp, ec);

    REQUIRE(to_string(BarNotificationPosition::Center) == "center");
    REQUIRE(to_string(BarNotificationPosition::Left) == "left");
    REQUIRE(to_string(BarNotificationPosition::Right) == "right");
    REQUIRE(bar_position_from_string("left") == BarNotificationPosition::Left);
    REQUIRE_FALSE(bar_position_from_string("middle").has_value());
}

TEST_CASE("glass mode strings round trip", "[core][config]") {
    REQUIRE(to_string(GlassMode::Off) == "off");
    REQUIRE(to_string(GlassMode::Blur) == "blur");
    REQUIRE(to_string(GlassMode::Liquid) == "liquid");
    REQUIRE(glass_mode_from_string("off") == GlassMode::Off);
    REQUIRE(glass_mode_from_string("blur") == GlassMode::Blur);
    REQUIRE(glass_mode_from_string("liquid") == GlassMode::Liquid);
    REQUIRE_FALSE(glass_mode_from_string("glass").has_value());
    REQUIRE(to_string(AppMode::Island) == "island");
    REQUIRE(to_string(AppMode::Pill) == "pill");
    REQUIRE(to_string(AppMode::Bar) == "bar");
    REQUIRE(app_mode_from_string("pill") == AppMode::Pill);
    REQUIRE(app_mode_from_string("island") == AppMode::Island);
    REQUIRE(app_mode_from_string("bar") == AppMode::Bar);
    REQUIRE_FALSE(app_mode_from_string("dock").has_value());
}

TEST_CASE("M4 settings fields parse, validate and save", "[core][config]") {
    const Settings defaults;
    REQUIRE(defaults.flyout_trigger == "Ctrl+Alt+C");
    REQUIRE(defaults.last_pane == "Appearance");
    REQUIRE(defaults.active_profile == "default");
    REQUIRE(defaults.glass_strength < 0.0f);
    REQUIRE_FALSE(defaults.extension_enabled("com.example.one"));

    const SettingsResult result = parse_settings(R"({
        "version": 1,
        "flyoutTrigger": "Ctrl+Shift+F",
        "componentOptions": {"clock": {"format": "12h"}, "timers": {"minutes": "10"}},
        "extensions": {"com.example.one": true},
        "extensionPermissions": {"com.example.one": {"files.extension": false}},
        "lastPane": "Updates",
        "activeProfile": "Work",
        "glassStrength": 0.4
    })");
    REQUIRE(result.ok);
    REQUIRE(result.settings.flyout_trigger == "Ctrl+Shift+F");
    REQUIRE(result.settings.option("clock", "format") == "12h");
    REQUIRE(result.settings.option("clock", "units", "c") == "c");
    REQUIRE(result.settings.option("timers", "minutes") == "10");
    REQUIRE(result.settings.extension_enabled("com.example.one"));
    REQUIRE_FALSE(
        result.settings.extension_permission_granted("com.example.one", "files.extension"));
    REQUIRE(result.settings.extension_permission_granted("com.example.one", "network.http"));
    REQUIRE(result.settings.last_pane == "Updates");
    REQUIRE(result.settings.active_profile == "Work");
    REQUIRE(result.settings.glass_strength == 0.4f);

    REQUIRE_FALSE(parse_settings(R"({"flyoutTrigger": ""})").ok);
    REQUIRE_FALSE(parse_settings(R"({"componentOptions": []})").ok);
    REQUIRE_FALSE(parse_settings(R"({"componentOptions": {"clock": []}})").ok);
    REQUIRE_FALSE(parse_settings(R"({"componentOptions": {"clock": {"format": 24}}})").ok);
    REQUIRE_FALSE(parse_settings(R"({"extensions": []})").ok);
    REQUIRE_FALSE(parse_settings(R"({"extensions": {"com.example.one": "on"}})").ok);
    REQUIRE_FALSE(parse_settings(R"({"activeProfile": "a/b"})").ok);
    REQUIRE_FALSE(parse_settings(R"({"glassStrength": 1.5})").ok);
    REQUIRE_FALSE(parse_settings(R"({"glassStrength": -0.5})").ok);
    REQUIRE(parse_settings(R"({"glassStrength": -1})").ok);

    const std::filesystem::path temp =
        std::filesystem::temp_directory_path() / "island_test_settings_m4.json";
    Settings settings;
    settings.flyout_trigger = "Ctrl+Alt+F";
    settings.component_options["weather"]["units"] = "f";
    settings.extensions["com.example.two"] = true;
    settings.extensions["com.example.off"] = false;
    settings.extension_permissions["com.example.two"]["network.http"] = false;
    settings.last_pane = "Shortcuts";
    settings.active_profile = "Office";
    settings.glass_strength = 0.7f;
    std::string error;
    REQUIRE(save_settings(temp, settings, error));
    Settings reloaded;
    REQUIRE(load_settings(temp, reloaded, error));
    REQUIRE(reloaded.flyout_trigger == "Ctrl+Alt+F");
    REQUIRE(reloaded.option("weather", "units") == "f");
    REQUIRE(reloaded.extension_enabled("com.example.two"));
    REQUIRE_FALSE(reloaded.extension_enabled("com.example.off"));
    REQUIRE_FALSE(reloaded.extension_permission_granted("com.example.two", "network.http"));
    REQUIRE(reloaded.extension_permission_granted("com.example.two", "files.extension"));
    REQUIRE(reloaded.last_pane == "Shortcuts");
    REQUIRE(reloaded.active_profile == "Office");
    REQUIRE(reloaded.glass_strength == 0.7f);
    std::error_code ec;
    std::filesystem::remove(temp, ec);

    // The default glass strength (-1 = use the theme value) round trips too.
    REQUIRE(save_settings(temp, Settings{}, error));
    REQUIRE(load_settings(temp, reloaded, error));
    REQUIRE(reloaded.glass_strength < 0.0f);
    std::filesystem::remove(temp, ec);
}

TEST_CASE("settings version 3 migrates older files and validates the theme variant",
          "[core][config]") {
    REQUIRE(theme_variant_valid("auto"));
    REQUIRE(theme_variant_valid("light"));
    REQUIRE(theme_variant_valid("dark"));
    REQUIRE_FALSE(theme_variant_valid("blue"));
    REQUIRE_FALSE(theme_variant_valid(""));

    // A version 1 file has no themeVariant: it migrates to version 3 with the default "auto".
    const SettingsResult migrated = parse_settings(R"({"version": 1, "mode": "pill"})");
    REQUIRE(migrated.ok);
    REQUIRE(migrated.settings.version == 3);
    REQUIRE(migrated.settings.theme_variant == "auto");
    REQUIRE(migrated.settings.mode == AppMode::Pill);

    const SettingsResult dark = parse_settings(R"({"version": 2, "themeVariant": "dark"})");
    REQUIRE(dark.ok);
    REQUIRE(dark.settings.version == 3);
    REQUIRE(dark.settings.theme_variant == "dark");
    REQUIRE(parse_settings(R"({"themeVariant": "light"})").settings.theme_variant == "light");

    REQUIRE(parse_settings(R"({"version": 3})").ok);
    REQUIRE_FALSE(parse_settings(R"({"version": 4})").ok);
    REQUIRE_FALSE(parse_settings(R"({"version": 0})").ok);
    REQUIRE_FALSE(parse_settings(R"({"themeVariant": "blue"})").ok);
    REQUIRE_FALSE(parse_settings(R"({"themeVariant": 1})").ok);

    const std::filesystem::path temp =
        std::filesystem::temp_directory_path() / "island_test_settings_variant.json";
    Settings settings;
    settings.theme_variant = "light";
    std::string error;
    REQUIRE(save_settings(temp, settings, error));
    Settings reloaded;
    REQUIRE(load_settings(temp, reloaded, error));
    REQUIRE(reloaded.version == 3);
    REQUIRE(reloaded.theme_variant == "light");
    std::error_code ec;
    std::filesystem::remove(temp, ec);

    // Icon overrides: component -> state -> 4-5 hex digit codepoint.
    const SettingsResult overrides = parse_settings(R"({
        "version": 3,
        "iconOverrides": {"battery": {"charging": "E85B", "full": "E859"}, "wifi": {"off": "E871"}}
    })");
    REQUIRE(overrides.ok);
    REQUIRE(overrides.settings.icon_overrides.at("battery").at("charging") == "E85B");
    REQUIRE(overrides.settings.icon_overrides.at("wifi").at("off") == "E871");
    REQUIRE_FALSE(parse_settings(R"({"iconOverrides": []})").ok);
    REQUIRE_FALSE(parse_settings(R"({"iconOverrides": {"clock": []}})").ok);
    REQUIRE_FALSE(parse_settings(R"({"iconOverrides": {"battery": {"full": 123}}})").ok);
    REQUIRE_FALSE(parse_settings(R"({"iconOverrides": {"battery": {"full": "XYZ"}}})").ok);
    REQUIRE_FALSE(parse_settings(R"({"iconOverrides": {"battery": {"full": "123"}}})").ok);
    Settings with_override;
    with_override.icon_overrides["battery"]["charging"] = "E85B";
    REQUIRE(save_settings(temp, with_override, error));
    REQUIRE(load_settings(temp, reloaded, error));
    REQUIRE(reloaded.icon_overrides == with_override.icon_overrides);
    std::error_code override_ec;
    std::filesystem::remove(temp, override_ec);
}
