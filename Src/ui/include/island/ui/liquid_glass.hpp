#pragma once

#include "island/core/config.hpp"
#include "island/core/theme.hpp"

#include <d2d1_1.h>

#include <string>

namespace island::ui {

// Liquid glass material constants shared by the shader parameters, the input margin and the
// backdrop padding.
inline constexpr float kLiquidLensDisplacement = 0.85f;       // of the corner radius
inline constexpr float kLiquidMaxDisplacementFraction = 0.6f; // of the padded ring
inline constexpr float kLiquidDispersion = 0.09f;             // red/blue split at the rim

/// Constant buffer for the liquid glass pixel shader. The layout must match
/// Src/ui/shaders/liquid_glass.hlsl.
struct LiquidGlassParams {
    float shape_rect[4]; // left, top, right, bottom in padded backdrop pixels
    float shape_data[4]; // radius px, squircle exponent, lens band px, unused
    float edge_data[4];  // edge width px, pixels per DIP, max displacement px, dispersion
    float edge_color[4]; // edge highlight rgb, token alpha
    float tint_color[4]; // tint rgb (tint token x variant surface), tint alpha
    float image_data[4]; // backdrop width px, height px, unused, unused
};
static_assert(sizeof(LiquidGlassParams) == 96, "LiquidGlassParams must match the shader cbuffer");

/// Backdrop padding in pixels that the liquid glass lens needs for a shape: enough ring for the
/// widest refracted sample, so refraction works when the blur radius is small or zero.
int liquid_glass_pad_px(float radius_dip, float refraction, float dpi);

/// Largest corner radius (DIP) that the theme uses with the glass path.
float liquid_glass_max_radius_dip(const island::core::Theme& theme);

/// Backdrop padding in pixels for a glass mode: the blur ring (1.5 x blur radius) and, in liquid
/// mode, at least the widest refracted sample for max_radius_dip. One owner for every surface.
int glass_backdrop_pad_px(const island::core::Theme& theme, island::core::GlassMode mode,
                          float max_radius_dip, float dpi);

/// Register the liquid glass custom Direct2D effect on the factory. Does nothing when the factory
/// already has the effect registered. On failure, error holds the reason.
bool register_liquid_glass_effect(ID2D1Factory1* factory, std::string& error);

/// Create an instance of the liquid glass effect (loads the embedded pixel shader bytecode).
/// On failure, error holds the reason.
bool create_liquid_glass_effect(ID2D1DeviceContext* context, ID2D1Effect** effect,
                                std::string& error);

/// Set the shader constants blob on a liquid glass effect instance.
HRESULT set_liquid_glass_params(ID2D1Effect* effect, const LiquidGlassParams& params);

} // namespace island::ui
