#include "island/ui/shapes.hpp"

#include <algorithm>
#include <cmath>

namespace island::ui {
namespace {

float superellipse_radius(float qx, float qy, float r, float exponent) {
    const float nx = qx / r;
    const float ny = qy / r;
    return r * std::pow(std::pow(nx, exponent) + std::pow(ny, exponent), 1.0f / exponent);
}

} // namespace

float snap_to_harmonic(float value) {
    float best = kHarmonicScale[0];
    float best_distance = std::fabs(value - best);
    for (const float step : kHarmonicScale) {
        const float distance = std::fabs(value - step);
        if (distance < best_distance) {
            best = step;
            best_distance = distance;
        }
    }
    return best;
}

float harmonic_scaled(float step, float dpi_scale) {
    return step * dpi_scale;
}

float concentric_radius(float outer_radius, float padding) {
    return std::max(0.0f, outer_radius - padding);
}

float squircle_sdf(const RectF& rect, float radius, float exponent, float x, float y) {
    const float width = rect.width();
    const float height = rect.height();
    if (width <= 0.0f || height <= 0.0f) {
        return 1.0e9f;
    }
    const float half_width = width * 0.5f;
    const float half_height = height * 0.5f;
    const float r = std::clamp(radius, 0.0f, std::min(half_width, half_height));
    const PointF c = rect.center();
    const float qx = std::fabs(x - c.x) - (half_width - r);
    const float qy = std::fabs(y - c.y) - (half_height - r);

    if (r <= 0.0f) {
        const float outside_x = std::max(qx, 0.0f);
        const float outside_y = std::max(qy, 0.0f);
        return std::sqrt(outside_x * outside_x + outside_y * outside_y) +
               std::min(std::max(qx, qy), 0.0f);
    }
    if (qx > 0.0f && qy > 0.0f) {
        const float n = exponent <= 1.0f ? 2.0f : exponent;
        return superellipse_radius(qx, qy, r, n) - r;
    }
    return std::max(qx, qy) - r;
}

bool squircle_contains(const RectF& rect, float radius, float exponent, float x, float y) {
    return squircle_sdf(rect, radius, exponent, x, y) <= 0.0f;
}

PointF squircle_gradient(const RectF& rect, float radius, float exponent, float x, float y) {
    constexpr float epsilon = 0.5f;
    const float dx = squircle_sdf(rect, radius, exponent, x + epsilon, y) -
                     squircle_sdf(rect, radius, exponent, x - epsilon, y);
    const float dy = squircle_sdf(rect, radius, exponent, x, y + epsilon) -
                     squircle_sdf(rect, radius, exponent, x, y - epsilon);
    const float length = std::sqrt(dx * dx + dy * dy);
    if (length <= 1.0e-6f) {
        return PointF{0.0f, 0.0f};
    }
    return PointF{dx / length, dy / length};
}

float snap_to_grid(float value, const GridSpec& grid, float origin) {
    const float pitch = grid.cell_size + grid.gap;
    if (pitch <= 0.0f) {
        return value;
    }
    const float cells = std::round((value - origin) / pitch);
    return origin + cells * pitch;
}

RectF snap_rect_to_grid(const RectF& rect, const GridSpec& grid, float origin_x, float origin_y) {
    const float pitch = grid.cell_size + grid.gap;
    if (pitch <= 0.0f) {
        return rect;
    }
    const float left = snap_to_grid(rect.left, grid, origin_x);
    const float top = snap_to_grid(rect.top, grid, origin_y);
    const float columns = std::max(1.0f, std::round((rect.width() + grid.gap) / pitch));
    const float rows = std::max(1.0f, std::round((rect.height() + grid.gap) / pitch));
    const float width = columns * grid.cell_size + (columns - 1.0f) * grid.gap;
    const float height = rows * grid.cell_size + (rows - 1.0f) * grid.gap;
    return RectF{left, top, left + width, top + height};
}

} // namespace island::ui
