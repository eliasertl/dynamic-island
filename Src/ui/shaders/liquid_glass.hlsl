// Liquid glass pixel shader for the island_ui custom Direct2D effect.
//
// Input 0 is the blurred padded backdrop behind the surface. The shader bends the backdrop across
// the whole shape (lensing from the squircle distance field, strongest at the rim and zero at the
// center), adds a slight chromatic split, applies the theme tint and draws a directional rim
// highlight and inner shadow.
// Compiled at build time with fxc (see CMakeLists.txt); never loaded from disk at runtime.

#define D2D_INPUT_COUNT 1
#define D2D_INPUT0_COMPLEX
#define D2D_REQUIRES_SCENE_POSITION
#include "d2d1effecthelpers.hlsli"

cbuffer LiquidGlassConstants : register(b0)
{
    float4 shape_rect;   // left, top, right, bottom in backdrop pixels
    float4 shape_data;   // x radius px, y squircle exponent, z lens band px, w unused
    float4 edge_data;    // x edge width px, y pixels per DIP, z max displacement px, w dispersion
    float4 edge_color;   // rgb edge highlight, a highlight alpha
    float4 tint_color;   // rgb theme tint x surface color, a tint alpha
    float4 image_data;   // x backdrop width px, y backdrop height px, z and w unused
};

float squircle_sdf(float2 p)
{
    float2 center = (shape_rect.xy + shape_rect.zw) * 0.5;
    float2 half_size = (shape_rect.zw - shape_rect.xy) * 0.5;
    float radius = clamp(shape_data.x, 0.0, min(half_size.x, half_size.y));
    float exponent = max(shape_data.y, 1.0);
    float2 q = abs(p - center) - (half_size - radius);
    if (radius <= 0.001)
    {
        // Euclidean distance to the box, matching the CPU squircle_sdf.
        return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0);
    }
    if (q.x > 0.0 && q.y > 0.0)
    {
        float2 qn = q / radius;
        return radius *
                   pow(pow(max(qn.x, 0.0), exponent) + pow(max(qn.y, 0.0), exponent),
                       1.0 / exponent) -
               radius;
    }
    return max(q.x, q.y) - radius;
}

// Smooth lens normal over the whole shape: radial in normalized shape coordinates. The distance
// field gradient has creases along the corner diagonals, which show as facets when the lens
// covers the whole shape.
float2 shape_normal(float2 p, float2 half_size)
{
    float2 q = (p - (shape_rect.xy + shape_rect.zw) * 0.5) / max(half_size, float2(0.001, 0.001));
    float len = length(q);
    return len > 1e-4 ? q / len : float2(0.0, -1.0);
}

D2D_PS_ENTRY(main)
{
    // Geometry is in backdrop pixels. Sampling offsets use the opaque texel step in coord.zw, so
    // the shader never depends on how Direct2D maps texel space.
    float4 coord = D2DGetInputCoordinate(0);
    float2 size = image_data.xy;
    float2 p = D2DGetScenePosition().xy;
    float2 half_size = (shape_rect.zw - shape_rect.xy) * 0.5;

    float depth = max(-squircle_sdf(p), 0.0);
    float band = max(shape_data.z, 1.0);
    float falloff = 1.0 - saturate(depth / band);
    // Convex lens profile across the whole shape: strongest at the rim, zero at the center.
    float lens = falloff;

    float2 normal = shape_normal(p, half_size);
    float2 offset = normal * (edge_data.z * lens);
    float dispersion = edge_data.w * lens;

    float2 clamp_min = float2(0.5, 0.5);
    float2 clamp_max = size - float2(0.5, 0.5);
    float2 base_p = clamp(p + offset, clamp_min, clamp_max);
    float2 red_p = clamp(p + offset * (1.0 + dispersion), clamp_min, clamp_max);
    float2 blue_p = clamp(p + offset * (1.0 - dispersion), clamp_min, clamp_max);
    float3 refracted = D2DSampleInput(0, coord.xy + (base_p - p) * coord.zw).rgb;
    refracted.r = D2DSampleInput(0, coord.xy + (red_p - p) * coord.zw).r;
    refracted.b = D2DSampleInput(0, coord.xy + (blue_p - p) * coord.zw).b;

    // Keep some color in the frosted backdrop so the glass reads as glass, not gray blur.
    float luma = dot(refracted, float3(0.2126, 0.7152, 0.0722));
    float3 color = saturate(lerp(float3(luma, luma, luma), refracted, 1.10));

    // Theme tint (already multiplied by the active variant surface color and glass strength).
    color = lerp(color, tint_color.rgb, tint_color.a);

    // Rim: crisp highlight that follows the silhouette and faces the top-left light, a soft
    // sheen inside the bend band, and a thin shadow line on the opposite side.
    float edge_width = edge_data.x;
    float edge_on = step(0.001, edge_width);
    float rim_line = saturate(1.0 - depth / max(edge_width * 1.8, 0.75));
    rim_line *= rim_line;
    float2 light_dir = normalize(float2(-0.45, -0.9));
    float ndl = dot(normal, light_dir);
    float lit = saturate(ndl);
    float shade = saturate(-ndl);

    float highlight = edge_on * (rim_line * (0.22 + 0.78 * lit) * 0.58 + lit * lens * 0.10);
    color += edge_color.rgb * edge_color.a * highlight;
    color *= 1.0 - edge_on * shade * rim_line * 0.34;
    color *= 1.0 - lens * shade * 0.05;
    color *= 1.0 - edge_on * rim_line * 0.05;

    return float4(saturate(color), 1.0);
}
