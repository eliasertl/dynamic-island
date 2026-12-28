#include "island/ui/geometry.hpp"

#include <algorithm>
#include <cmath>

namespace island::ui {
namespace {
constexpr float kPi = 3.14159265358979323846f;
}

Microsoft::WRL::ComPtr<ID2D1PathGeometry>
create_squircle_geometry(ID2D1Factory* factory, const RectF& rect, float radius, float exponent) {
    Microsoft::WRL::ComPtr<ID2D1PathGeometry> geometry;
    if (factory == nullptr) {
        return geometry;
    }
    if (FAILED(factory->CreatePathGeometry(&geometry))) {
        return nullptr;
    }
    Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
    if (FAILED(geometry->Open(&sink))) {
        return nullptr;
    }

    const float width = rect.width();
    const float height = rect.height();
    const float max_radius = std::max(0.0f, std::min(width, height) * 0.5f);
    const float r = std::clamp(radius, 0.0f, max_radius);
    const float n = exponent <= 1.0f ? 2.0f : exponent;
    const float power = 2.0f / n;

    sink->BeginFigure(D2D1::Point2F(rect.left + r, rect.top), D2D1_FIGURE_BEGIN_FILLED);
    if (r <= 0.0f) {
        sink->AddLine(D2D1::Point2F(rect.right, rect.top));
        sink->AddLine(D2D1::Point2F(rect.right, rect.bottom));
        sink->AddLine(D2D1::Point2F(rect.left, rect.bottom));
    } else {
        const int steps = std::clamp(static_cast<int>(std::ceil(r)), 6, 24);
        auto add_corner = [&](float cx, float cy, float start_angle) {
            for (int i = 1; i <= steps; ++i) {
                const float angle =
                    start_angle + (kPi * 0.5f) * static_cast<float>(i) / static_cast<float>(steps);
                const float cosine = std::fabs(std::cos(angle));
                const float sine = std::fabs(std::sin(angle));
                const float dx = r * std::pow(cosine, power);
                const float dy = r * std::pow(sine, power);
                const float sign_x = std::cos(angle) >= 0.0f ? 1.0f : -1.0f;
                const float sign_y = std::sin(angle) >= 0.0f ? 1.0f : -1.0f;
                sink->AddLine(D2D1::Point2F(cx + sign_x * dx, cy + sign_y * dy));
            }
        };

        // Top edge to top-right corner.
        sink->AddLine(D2D1::Point2F(rect.right - r, rect.top));
        add_corner(rect.right - r, rect.top + r, -kPi * 0.5f);
        // Right edge to bottom-right corner.
        sink->AddLine(D2D1::Point2F(rect.right, rect.bottom - r));
        add_corner(rect.right - r, rect.bottom - r, 0.0f);
        // Bottom edge to bottom-left corner.
        sink->AddLine(D2D1::Point2F(rect.left + r, rect.bottom));
        add_corner(rect.left + r, rect.bottom - r, kPi * 0.5f);
        // Left edge to top-left corner.
        sink->AddLine(D2D1::Point2F(rect.left, rect.top + r));
        add_corner(rect.left + r, rect.top + r, kPi);
    }
    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    if (FAILED(sink->Close())) {
        return nullptr;
    }
    return geometry;
}

} // namespace island::ui
