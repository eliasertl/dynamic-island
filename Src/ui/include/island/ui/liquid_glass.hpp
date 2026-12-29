#pragma once

#include <d2d1_1.h>

#include <string>

namespace island::ui {

/// Constant buffer for the liquid glass pixel shader. The layout must match
/// Src/ui/shaders/liquid_glass.hlsl.
struct LiquidGlassParams {
    float shape_rect[4]; // left, top, right, bottom in padded backdrop pixels
    float shape_data[4]; // radius px, squircle exponent, refraction, bend band px
    float edge_data[4];  // edge width px, pixels per DIP, max displacement px, dispersion
    float edge_color[4]; // edge highlight rgb, token alpha
    float tint_color[4]; // tint rgb (tint token x variant surface), tint alpha
    float image_data[4]; // backdrop width px, height px, padding px, unused
};

/// Register the liquid glass custom Direct2D effect on the factory. Registration is skipped when
/// this factory already registered it. On failure, error holds the reason.
bool register_liquid_glass_effect(ID2D1Factory1* factory, std::string& error);

/// Create an instance of the liquid glass effect (loads the embedded pixel shader bytecode).
/// On failure, error holds the reason.
bool create_liquid_glass_effect(ID2D1DeviceContext* context, ID2D1Effect** effect,
                                std::string& error);

} // namespace island::ui
