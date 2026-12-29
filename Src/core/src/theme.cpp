#include "island/core/theme.hpp"

#include "island/core/paths.hpp"

#include <nlohmann/json.hpp>

#include <array>
#include <cmath>
#include <fstream>
#include <sstream>

namespace island::core {
namespace {

using json = nlohmann::json;

constexpr int kThemeConfigVersion = 2;

Color rgb(float r, float g, float b, float a = 1.0f) {
    return Color{r, g, b, a};
}

Color hex(float r, float g, float b) {
    return Color{r / 255.0f, g / 255.0f, b / 255.0f, 1.0f};
}

bool parse_hex_color(std::string_view text, Color& out) {
    if (text.size() != 7 && text.size() != 9) {
        return false;
    }
    if (text[0] != '#') {
        return false;
    }
    auto hex_value = [](char c) -> int {
        if (c >= '0' && c <= '9') {
            return c - '0';
        }
        if (c >= 'a' && c <= 'f') {
            return c - 'a' + 10;
        }
        if (c >= 'A' && c <= 'F') {
            return c - 'A' + 10;
        }
        return -1;
    };
    auto byte_at = [&](std::size_t offset) -> int {
        const int hi = hex_value(text[offset]);
        const int lo = hex_value(text[offset + 1]);
        if (hi < 0 || lo < 0) {
            return -1;
        }
        return hi * 16 + lo;
    };
    const int r = byte_at(1);
    const int g = byte_at(3);
    const int b = byte_at(5);
    int a = 255;
    if (text.size() == 9) {
        a = byte_at(7);
    }
    if (r < 0 || g < 0 || b < 0 || a < 0) {
        return false;
    }
    out = Color{static_cast<float>(r) / 255.0f, static_cast<float>(g) / 255.0f,
                static_cast<float>(b) / 255.0f, static_cast<float>(a) / 255.0f};
    return true;
}

bool read_color(const json& obj, const char* key, Color& out, std::string& error) {
    const auto it = obj.find(key);
    if (it == obj.end() || !it->is_string()) {
        error = std::string("missing or invalid color token '") + key + "'";
        return false;
    }
    if (!parse_hex_color(it->get<std::string>(), out)) {
        error = std::string("bad color for token '") + key + "'";
        return false;
    }
    return true;
}

bool read_color_set(const json& obj, ColorSet& out, std::string& error) {
    if (!obj.is_object()) {
        error = "color variant must be an object";
        return false;
    }
    return read_color(obj, "surface", out.surface, error) &&
           read_color(obj, "surfaceRaised", out.surface_raised, error) &&
           read_color(obj, "text", out.text, error) &&
           read_color(obj, "textMuted", out.text_muted, error) &&
           read_color(obj, "accent", out.accent, error) &&
           read_color(obj, "danger", out.danger, error) &&
           read_color(obj, "onTint", out.on_tint, error) &&
           read_color(obj, "separator", out.separator, error);
}

bool read_number(const json& obj, const char* key, float& out, std::string& error) {
    const auto it = obj.find(key);
    if (it == obj.end() || !it->is_number()) {
        error = std::string("missing or invalid number token '") + key + "'";
        return false;
    }
    out = it->get<float>();
    return true;
}

bool read_int(const json& obj, const char* key, int& out, std::string& error) {
    const auto it = obj.find(key);
    if (it == obj.end() || !it->is_number_integer()) {
        error = std::string("missing or invalid integer token '") + key + "'";
        return false;
    }
    out = it->get<int>();
    return true;
}

bool read_string(const json& obj, const char* key, std::string& out, std::string& error) {
    const auto it = obj.find(key);
    if (it == obj.end() || !it->is_string()) {
        error = std::string("missing or invalid text token '") + key + "'";
        return false;
    }
    out = it->get<std::string>();
    return true;
}

const json* group(const json& root, const char* key, std::string& error) {
    const auto it = root.find(key);
    if (it == root.end() || !it->is_object()) {
        error = std::string("missing theme group '") + key + "'";
        return nullptr;
    }
    return &*it;
}

bool near(float a, float b) {
    return std::fabs(a - b) < 1e-4f;
}

bool color_equal(const Color& a, const Color& b) {
    return near(a.r, b.r) && near(a.g, b.g) && near(a.b, b.b) && near(a.a, b.a);
}

bool color_set_equal(const ColorSet& a, const ColorSet& b) {
    return color_equal(a.surface, b.surface) && color_equal(a.surface_raised, b.surface_raised) &&
           color_equal(a.text, b.text) && color_equal(a.text_muted, b.text_muted) &&
           color_equal(a.accent, b.accent) && color_equal(a.danger, b.danger) &&
           color_equal(a.on_tint, b.on_tint) && color_equal(a.separator, b.separator);
}

} // namespace

bool is_harmonic_value(float value) {
    constexpr std::array<float, 6> kScale = {4.0f, 8.0f, 12.0f, 16.0f, 24.0f, 32.0f};
    for (const float step : kScale) {
        if (near(value, step)) {
            return true;
        }
    }
    return false;
}

const Theme& default_theme() {
    static const Theme theme = [] {
        Theme t;
        t.name = "Default";
        t.dark_colors = ColorSet{
            hex(0x1C, 0x1C, 0x1E), hex(0x2C, 0x2C, 0x2E), hex(0xFF, 0xFF, 0xFF),
            hex(0xA1, 0xA1, 0xA6), hex(0x0A, 0x84, 0xFF), hex(0xFF, 0x45, 0x3A),
            hex(0xFF, 0xFF, 0xFF), hex(0x38, 0x38, 0x3A),
        };
        t.light_colors = ColorSet{
            hex(0xF5, 0xF5, 0xF7), hex(0xFF, 0xFF, 0xFF), hex(0x1C, 0x1C, 0x1E),
            hex(0x6E, 0x6E, 0x73), hex(0x00, 0x7A, 0xFF), hex(0xFF, 0x3B, 0x30),
            hex(0xFF, 0xFF, 0xFF), hex(0xD1, 0xD1, 0xD6),
        };
        t.radius = RadiusTokens{16.0f, 0.0f, 16.0f, 16.0f, 12.0f, 8.0f, 6.0f};
        t.squircle_exponent = 4.0f;
        t.spacing = SpacingTokens{4.0f, 8.0f, 12.0f, 16.0f, 24.0f, 32.0f};
        t.typography = TypographyTokens{"Segoe UI Variable Text", 13.0f, 12.0f, 14.0f, 400, 600};
        t.glass = GlassTokens{rgb(1.0f, 1.0f, 1.0f, 1.0f), 0.35f, 20.0f, 0.6f,
                              rgb(1.0f, 1.0f, 1.0f, 1.0f), 1.0f};
        t.motion = MotionTokens{120, 200, 320, "easeOut"};
        t.elevation = ElevationTokens{24.0f, 8.0f, hex(0x00, 0x00, 0x00), 0.25f};
        return t;
    }();
    return theme;
}

ThemeResult parse_theme(std::string_view text) {
    ThemeResult result;
    const json root = json::parse(text.begin(), text.end(), nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        result.error = "theme is not valid JSON";
        return result;
    }

    Theme theme;
    if (!read_string(root, "name", theme.name, result.error)) {
        return result;
    }

    const json* color = group(root, "color", result.error);
    if (color == nullptr) {
        return result;
    }
    const auto dark_it = color->find("dark");
    const auto light_it = color->find("light");
    if (dark_it == color->end() || light_it == color->end()) {
        result.error = "theme color group needs 'dark' and 'light'";
        return result;
    }
    if (!read_color_set(*dark_it, theme.dark_colors, result.error) ||
        !read_color_set(*light_it, theme.light_colors, result.error)) {
        return result;
    }

    const json* radius = group(root, "radius", result.error);
    if (radius == nullptr) {
        return result;
    }
    if (!read_number(*radius, "radiusIsland", theme.radius.island, result.error) ||
        !read_number(*radius, "radiusBar", theme.radius.bar, result.error) ||
        !read_number(*radius, "radiusDock", theme.radius.dock, result.error) ||
        !read_number(*radius, "radiusPanel", theme.radius.panel, result.error) ||
        !read_number(*radius, "radiusCard", theme.radius.card, result.error) ||
        !read_number(*radius, "radiusControl", theme.radius.control, result.error) ||
        !read_number(*radius, "radiusBadge", theme.radius.badge, result.error)) {
        return result;
    }
    for (const float r :
         {theme.radius.island, theme.radius.bar, theme.radius.dock, theme.radius.panel,
          theme.radius.card, theme.radius.control, theme.radius.badge}) {
        if (r < 0.0f) {
            result.error = "radius tokens must not be negative";
            return result;
        }
    }

    const json* squircle = group(root, "squircle", result.error);
    if (squircle == nullptr) {
        return result;
    }
    if (!read_number(*squircle, "squircleExponent", theme.squircle_exponent, result.error)) {
        return result;
    }
    if (theme.squircle_exponent <= 1.0f) {
        result.error = "'squircleExponent' must be greater than 1";
        return result;
    }

    const json* spacing = group(root, "spacing", result.error);
    if (spacing == nullptr) {
        return result;
    }
    if (!read_number(*spacing, "xs", theme.spacing.xs, result.error) ||
        !read_number(*spacing, "sm", theme.spacing.sm, result.error) ||
        !read_number(*spacing, "md", theme.spacing.md, result.error) ||
        !read_number(*spacing, "lg", theme.spacing.lg, result.error) ||
        !read_number(*spacing, "xl", theme.spacing.xl, result.error) ||
        !read_number(*spacing, "xxl", theme.spacing.xxl, result.error)) {
        return result;
    }
    for (const float step : {theme.spacing.xs, theme.spacing.sm, theme.spacing.md, theme.spacing.lg,
                             theme.spacing.xl, theme.spacing.xxl}) {
        if (!is_harmonic_value(step)) {
            result.error =
                "spacing values must come from the harmonic scale (4, 8, 12, 16, 24, 32)";
            return result;
        }
    }

    const json* typography = group(root, "typography", result.error);
    if (typography == nullptr) {
        return result;
    }
    if (!read_string(*typography, "family", theme.typography.family, result.error) ||
        !read_number(*typography, "bodySize", theme.typography.body_size, result.error) ||
        !read_number(*typography, "captionSize", theme.typography.caption_size, result.error) ||
        !read_number(*typography, "titleSize", theme.typography.title_size, result.error) ||
        !read_int(*typography, "weight", theme.typography.weight, result.error) ||
        !read_int(*typography, "titleWeight", theme.typography.title_weight, result.error)) {
        return result;
    }
    if (theme.typography.caption_size < 11.0f || theme.typography.body_size < 11.0f ||
        theme.typography.title_size < 11.0f) {
        result.error = "text sizes must be at least 11 px";
        return result;
    }
    if (theme.typography.weight < 100 || theme.typography.weight > 900 ||
        theme.typography.title_weight < 100 || theme.typography.title_weight > 900) {
        result.error = "typography weights must be 100 to 900";
        return result;
    }

    const json* glass = group(root, "glass", result.error);
    if (glass == nullptr) {
        return result;
    }
    if (!read_color(*glass, "glassTint", theme.glass.tint, result.error) ||
        !read_number(*glass, "glassStrength", theme.glass.strength, result.error) ||
        !read_number(*glass, "glassBlurRadius", theme.glass.blur_radius, result.error) ||
        !read_number(*glass, "glassRefraction", theme.glass.refraction, result.error) ||
        !read_color(*glass, "glassEdgeHighlight", theme.glass.edge_highlight, result.error) ||
        !read_number(*glass, "glassEdgeWidth", theme.glass.edge_width, result.error)) {
        return result;
    }
    if (theme.glass.strength < 0.0f || theme.glass.strength > 1.0f) {
        result.error = "'glassStrength' must be between 0 and 1";
        return result;
    }
    if (theme.glass.blur_radius < 0.0f || theme.glass.refraction < 0.0f ||
        theme.glass.edge_width < 0.0f) {
        result.error = "glass size tokens must not be negative";
        return result;
    }

    const json* motion = group(root, "motion", result.error);
    if (motion == nullptr) {
        return result;
    }
    if (!read_int(*motion, "shortMs", theme.motion.short_ms, result.error) ||
        !read_int(*motion, "mediumMs", theme.motion.medium_ms, result.error) ||
        !read_int(*motion, "longMs", theme.motion.long_ms, result.error) ||
        !read_string(*motion, "easing", theme.motion.easing, result.error)) {
        return result;
    }
    if (theme.motion.short_ms <= 0 || theme.motion.medium_ms <= 0 || theme.motion.long_ms <= 0) {
        result.error = "motion durations must be positive";
        return result;
    }

    const json* elevation = group(root, "elevation", result.error);
    if (elevation == nullptr) {
        return result;
    }
    if (!read_number(*elevation, "shadowBlur", theme.elevation.shadow_blur, result.error) ||
        !read_number(*elevation, "shadowY", theme.elevation.shadow_y, result.error) ||
        !read_color(*elevation, "shadowColor", theme.elevation.shadow_color, result.error) ||
        !read_number(*elevation, "shadowOpacity", theme.elevation.shadow_opacity, result.error)) {
        return result;
    }
    if (theme.elevation.shadow_opacity < 0.0f || theme.elevation.shadow_opacity > 1.0f) {
        result.error = "'shadowOpacity' must be between 0 and 1";
        return result;
    }

    result.theme = std::move(theme);
    result.ok = true;
    return result;
}

bool load_theme_file(const std::filesystem::path& file, Theme& out, std::string& error) {
    std::ifstream stream(file, std::ios::binary);
    if (!stream) {
        error = "cannot open '" + to_utf8(file) + "'";
        return false;
    }
    std::ostringstream buffer;
    buffer << stream.rdbuf();
    ThemeResult result = parse_theme(buffer.str());
    if (!result.ok) {
        error = result.error;
        return false;
    }
    out = std::move(result.theme);
    return true;
}

bool themes_equal(const Theme& a, const Theme& b) {
    if (a.name != b.name || !color_set_equal(a.dark_colors, b.dark_colors) ||
        !color_set_equal(a.light_colors, b.light_colors)) {
        return false;
    }
    if (!near(a.radius.island, b.radius.island) || !near(a.radius.bar, b.radius.bar) ||
        !near(a.radius.dock, b.radius.dock) || !near(a.radius.panel, b.radius.panel) ||
        !near(a.radius.card, b.radius.card) || !near(a.radius.control, b.radius.control) ||
        !near(a.radius.badge, b.radius.badge)) {
        return false;
    }
    if (!near(a.squircle_exponent, b.squircle_exponent)) {
        return false;
    }
    if (!near(a.spacing.xs, b.spacing.xs) || !near(a.spacing.sm, b.spacing.sm) ||
        !near(a.spacing.md, b.spacing.md) || !near(a.spacing.lg, b.spacing.lg) ||
        !near(a.spacing.xl, b.spacing.xl) || !near(a.spacing.xxl, b.spacing.xxl)) {
        return false;
    }
    if (a.typography.family != b.typography.family ||
        !near(a.typography.body_size, b.typography.body_size) ||
        !near(a.typography.caption_size, b.typography.caption_size) ||
        !near(a.typography.title_size, b.typography.title_size) ||
        a.typography.weight != b.typography.weight ||
        a.typography.title_weight != b.typography.title_weight) {
        return false;
    }
    if (!color_equal(a.glass.tint, b.glass.tint) || !near(a.glass.strength, b.glass.strength) ||
        !near(a.glass.blur_radius, b.glass.blur_radius) ||
        !near(a.glass.refraction, b.glass.refraction) ||
        !color_equal(a.glass.edge_highlight, b.glass.edge_highlight) ||
        !near(a.glass.edge_width, b.glass.edge_width)) {
        return false;
    }
    if (a.motion.short_ms != b.motion.short_ms || a.motion.medium_ms != b.motion.medium_ms ||
        a.motion.long_ms != b.motion.long_ms || a.motion.easing != b.motion.easing) {
        return false;
    }
    if (!near(a.elevation.shadow_blur, b.elevation.shadow_blur) ||
        !near(a.elevation.shadow_y, b.elevation.shadow_y) ||
        !color_equal(a.elevation.shadow_color, b.elevation.shadow_color) ||
        !near(a.elevation.shadow_opacity, b.elevation.shadow_opacity)) {
        return false;
    }
    return true;
}

bool theme_needs_upgrade(const std::filesystem::path& file) {
    std::ifstream stream(file, std::ios::binary);
    if (!stream) {
        return true;
    }
    std::ostringstream buffer;
    buffer << stream.rdbuf();
    const json root = json::parse(buffer.str(), nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        return false; // let the normal load report the bad file
    }
    const auto it = root.find("version");
    if (it == root.end() || !it->is_number_integer()) {
        return true;
    }
    return it->get<int>() < kThemeConfigVersion;
}

} // namespace island::core
