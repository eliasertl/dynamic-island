#pragma once

namespace island::ui {

struct PointF {
    float x = 0.0f;
    float y = 0.0f;
};

struct RectF {
    float left = 0.0f;
    float top = 0.0f;
    float right = 0.0f;
    float bottom = 0.0f;

    float width() const {
        return right - left;
    }
    float height() const {
        return bottom - top;
    }
    PointF center() const {
        return PointF{(left + right) * 0.5f, (top + bottom) * 0.5f};
    }
    RectF inset(float padding) const {
        return RectF{left + padding, top + padding, right - padding, bottom - padding};
    }
};

/// Harmonic scale at 100 %: 4, 8, 12, 16, 24, 32 px.
inline constexpr float kHarmonicScale[6] = {4.0f, 8.0f, 12.0f, 16.0f, 24.0f, 32.0f};

/// Snap a value to the nearest harmonic scale step.
float snap_to_harmonic(float value);

/// Scale a harmonic step by a DPI scale (dpi / 96).
float harmonic_scaled(float step, float dpi_scale);

/// Concentric inner radius: inner = outer - padding, never below zero.
float concentric_radius(float outer_radius, float padding);

/// Signed distance to a squircle with superellipse corners. Negative inside.
float squircle_sdf(const RectF& rect, float radius, float exponent, float x, float y);

bool squircle_contains(const RectF& rect, float radius, float exponent, float x, float y);

/// Normalized outward gradient of the squircle distance field at a point.
PointF squircle_gradient(const RectF& rect, float radius, float exponent, float x, float y);

/// Cell grid (desktop shortcut grid and widget grids).
struct GridSpec {
    float cell_size = 48.0f;
    float gap = 8.0f;
};

/// Snap one coordinate to the nearest grid line.
float snap_to_grid(float value, const GridSpec& grid, float origin = 0.0f);

/// Snap a rectangle to whole grid cells (position and size).
RectF snap_rect_to_grid(const RectF& rect, const GridSpec& grid, float origin_x = 0.0f,
                        float origin_y = 0.0f);

} // namespace island::ui
