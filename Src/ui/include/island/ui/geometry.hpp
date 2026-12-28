#pragma once

#include "island/ui/shapes.hpp"

#include <d2d1_1.h>
#include <wrl/client.h>

namespace island::ui {

/// Build a D2D path geometry for a superellipse squircle with continuous curvature corners.
Microsoft::WRL::ComPtr<ID2D1PathGeometry>
create_squircle_geometry(ID2D1Factory* factory, const RectF& rect, float radius, float exponent);

} // namespace island::ui
