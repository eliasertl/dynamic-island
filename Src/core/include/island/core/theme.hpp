#pragma once

#include "island/core/config.hpp"

#include <filesystem>
#include <string>
#include <string_view>

namespace island::core {

/// sRGB color, components 0..1.
struct Color {
    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
    float a = 1.0f;
};

struct ColorSet {
    Color surface;
    Color surface_raised;
    Color text;
    Color text_muted;
    Color accent;
    Color danger;
    Color on_tint;
    Color separator;
};

struct RadiusTokens {
    float island = 16.0f;
    float bar = 0.0f;
    float dock = 16.0f;
    float panel = 16.0f;
    float card = 12.0f;
    float control = 8.0f;
    float badge = 6.0f;
};

/// Harmonic spacing scale at 100 %: 4, 8, 12, 16, 24, 32 px.
struct SpacingTokens {
    float xs = 4.0f;
    float sm = 8.0f;
    float md = 12.0f;
    float lg = 16.0f;
    float xl = 24.0f;
    float xxl = 32.0f;
};

struct TypographyTokens {
    std::string family = "Segoe UI Variable Text";
    float body_size = 13.0f;
    float caption_size = 12.0f;
    float title_size = 14.0f;
    int weight = 400;
    int title_weight = 600;
};

struct GlassTokens {
    Color tint;
    float strength = 0.35f;
    float blur_radius = 20.0f;
    float refraction = 0.6f;
    Color edge_highlight;
    float edge_width = 1.0f;
};

struct MotionTokens {
    int short_ms = 120;
    int medium_ms = 200;
    int long_ms = 320;
    std::string easing = "easeOut";
};

struct ElevationTokens {
    float shadow_blur = 24.0f;
    float shadow_y = 8.0f;
    Color shadow_color;
    float shadow_opacity = 0.25f;
};

/// Theme token set. A theme is JSON tokens only, no layout.
struct Theme {
    std::string name = "Default";
    ColorSet dark_colors;
    ColorSet light_colors;
    RadiusTokens radius;
    float squircle_exponent = 4.0f;
    SpacingTokens spacing;
    TypographyTokens typography;
    GlassTokens glass;
    MotionTokens motion;
    ElevationTokens elevation;

    /// Pick the light or dark color variant.
    const ColorSet& colors(bool dark_variant) const {
        return dark_variant ? dark_colors : light_colors;
    }
};

/// Built-in fallback theme. Matches Assets/themes/default.json.
const Theme& default_theme();

struct ThemeResult {
    bool ok = false;
    Theme theme;
    std::string error;
};

/// Parse and validate a theme from JSON. All tokens are required; an out-of-scale spacing
/// value, a missing token or a bad range is an error.
ThemeResult parse_theme(std::string_view json);

/// Load a theme file. Returns false and fills error on a bad file.
bool load_theme_file(const std::filesystem::path& file, Theme& out, std::string& error);

/// True when the spacing value is one of the harmonic scale steps (4, 8, 12, 16, 24, 32).
bool is_harmonic_value(float value);

/// Compare two themes token by token (with a small float tolerance).
bool themes_equal(const Theme& a, const Theme& b);

/// True when a shipped default theme file has no config version or an older one.
bool theme_needs_upgrade(const std::filesystem::path& file);

} // namespace island::core
