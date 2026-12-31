// Liquid glass pixel shader for the island_ui custom Direct2D effect.
//
// Input 0 is the blurred padded backdrop behind the surface; input 1 is the sharp backdrop used
// for the refracted bevel. The shader models Apple's Liquid Glass material: the backdrop bends
// inside a bevel band along the squircle rim (strongest at the rim, smoothly zero toward the
// interior), a soft bright specular rim carries light around the silhouette from the top-left, a
// cooler darker inner edge and soft inner shadow give thickness on the far side, subtle chromatic
// dispersion lives only in the bend band, and the theme tint stays token driven.
// Compiled at build time with fxc (see CMakeLists.txt); never loaded from disk at runtime.

#define D2D_INPUT_COUNT 2
#define D2D_INPUT0_COMPLEX
#define D2D_INPUT1_COMPLEX
#define D2D_REQUIRES_SCENE_POSITION
#include "d2d1effecthelpers.hlsli"

cbuffer LiquidGlassConstants : register(b0)
{
    float4 shape_rect;   // left, top, right, bottom in backdrop pixels
    float4 shape_data;   // x radius px, y squircle exponent, z bend band px, w size factor 0..1
    float4 edge_data;    // x edge width px, y pixels per DIP, z max displacement px, w dispersion
    float4 edge_color;   // rgb edge highlight, a highlight alpha
    float4 tint_color;   // rgb theme tint x surface color, a tint alpha
    float4 image_data;   // x backdrop width px, y backdrop height px, z and w unused
};

float smooth_max(float a, float b, float k)
{
    float h = saturate(0.5 + 0.5 * (a - b) / max(k, 0.001));
    return lerp(b, a, h) + k * h * (1.0 - h);
}

float squircle_sdf(float2 p)
{
    float2 center = (shape_rect.xy + shape_rect.zw) * 0.5;
    float2 half_size = (shape_rect.zw - shape_rect.xy) * 0.5;
    float radius = clamp(shape_data.x, 0.0, min(half_size.x, half_size.y));
    float exponent = max(shape_data.y, 1.0);
    float2 q = abs(p - center) - (half_size - radius);
    if (radius <= 0.001)
    {
        // Euclidean distance to the box.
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
    // Smooth max instead of a hard max: the hard box distance has a crease along the corner
    // diagonals, which shows as a wedge in the bevel refraction when the band reaches inside the
    // corner. The smooth version keeps the normal continuous around the corner.
    return smooth_max(q.x, q.y, max(radius * 0.45, 1.0)) - radius;
}

// Outward normal from the squircle geometry, computed analytically (no extra SDF evaluations):
// exact superellipse gradient in the corners, smooth-max gradient along the edges and inside the
// corners, so the normal has no crease along the corner diagonals.
float2 squircle_normal(float2 p)
{
    float2 center = (shape_rect.xy + shape_rect.zw) * 0.5;
    float2 half_size = (shape_rect.zw - shape_rect.xy) * 0.5;
    float radius = clamp(shape_data.x, 0.0, min(half_size.x, half_size.y));
    float exponent = max(shape_data.y, 1.0);
    float2 d = p - center;
    float2 sign_dir = float2(d.x >= 0.0 ? 1.0 : -1.0, d.y >= 0.0 ? 1.0 : -1.0);
    float2 q = abs(d) - (half_size - radius);
    if (radius <= 0.001)
    {
        float2 g = float2(q.x > 0.0 ? sign_dir.x : 0.0, q.y > 0.0 ? sign_dir.y : 0.0);
        float len = length(g);
        return len > 1e-5 ? g / len : float2(0.0, -1.0);
    }
    if (q.x > 0.0 && q.y > 0.0)
    {
        float2 qn = q / radius;
        float2 g =
            float2(pow(qn.x, exponent - 1.0), pow(qn.y, exponent - 1.0)) * sign_dir;
        float len = length(g);
        return len > 1e-5 ? g / len : sign_dir * 0.70710678;
    }
    float k = max(radius * 0.45, 1.0);
    float h = saturate(0.5 + 0.5 * (q.x - q.y) / k);
    float2 g = float2(h, 1.0 - h) * sign_dir;
    float len = length(g);
    return len > 1e-5 ? g / len : float2(0.0, -1.0);
}

D2D_PS_ENTRY(main)
{
    // Geometry is in backdrop pixels. Each effect input has its own texel-space mapping and
    // opaque texel step (coord.zw), so sample each input with its own D2DGetInputCoordinate(N).
    float4 coord = D2DGetInputCoordinate(0);
    float4 sharp_coord = D2DGetInputCoordinate(1);
    float2 size = image_data.xy;
    float2 p = D2DGetScenePosition().xy;
    float to_px = max(edge_data.y, 0.001);

    float depth = max(-squircle_sdf(p), 0.0);
    float band = max(shape_data.z, 1.0);
    float size_factor = saturate(shape_data.w);

    // Bevel lens: a smooth bump that starts at the rim and fades to zero with zero slope at the
    // inner edge of the band. Nothing bends in the flat interior.
    float t = saturate(depth / band);
    float lens = pow(1.0 - t, 2.0);
    // Slight extra "lip" just inside the rim where the glass is thickest.
    float lip = exp(-depth / max(band * 0.30, 1.0));
    lens *= 0.80 + 0.20 * lip;

    float2 normal = squircle_normal(p);
    float2 offset = normal * (edge_data.z * lens);
    // Dispersion is tied to the local bend, so it exists only inside the band.
    float dispersion = edge_data.w * lens;

    float2 clamp_min = float2(0.5, 0.5);
    float2 clamp_max = size - float2(0.5, 0.5);
    float2 base_p = clamp(p + offset, clamp_min, clamp_max);
    float2 red_p = clamp(p + offset * (1.0 + dispersion), clamp_min, clamp_max);
    float2 blue_p = clamp(p + offset * (1.0 - dispersion), clamp_min, clamp_max);
    // Blurred center for the frosted regular look; sharp backdrop in the bevel band so the bend
    // shows real refracted detail and fades back into frost toward the interior.
    float3 frosted = D2DSampleInput(0, coord.xy + (base_p - p) * coord.zw).rgb;
    float3 bent =
        D2DSampleInput(1, sharp_coord.xy + (base_p - p) * sharp_coord.zw).rgb;
    bent.r = D2DSampleInput(1, sharp_coord.xy + (red_p - p) * sharp_coord.zw).r;
    bent.b = D2DSampleInput(1, sharp_coord.xy + (blue_p - p) * sharp_coord.zw).b;
    float3 refracted = lerp(frosted, bent, saturate(lens * 0.95));

    // Keep colour alive under the frosted backdrop (regular glass) with a slight saturation and
    // luminosity lift.
    float luma = dot(refracted, float3(0.2126, 0.7152, 0.0722));
    float3 color = saturate(lerp(float3(luma, luma, luma), refracted, 1.16) * 1.03 + 0.005);

    // Theme tint (already multiplied by the active variant surface color and glass strength).
    color = lerp(color, tint_color.rgb, tint_color.a);

    // Specular rim. A bright soft-edged line follows the full silhouette; it is strongest on the
    // lit top-left side, wraps softly around the sides and carries a faint counter-reflection on
    // the far side. A broader sheen sits just inside the rim, and a wide soft glow inside the
    // bend band gives the edge its thickness.
    float edge_px = edge_data.x;
    float edge_on = step(0.001, edge_px);
    float rim_width = max(edge_px * 2.6, 2.6 * to_px);
    float rim = exp(-depth / max(rim_width * 0.50, 0.5));
    float rim_line = rim * rim;
    float sheen = exp(-depth / max(rim_width * 1.30, 0.75));
    float broad = exp(-depth / max(band * 0.55, 1.0));

    float2 light_dir = normalize(float2(-0.38, -0.92));
    float ndl = dot(normal, light_dir);
    float lit = saturate(ndl);
    float shade = saturate(-ndl);
    float around = 0.22 + 0.78 * pow(saturate(ndl * 0.5 + 0.5), 1.2);

    float highlight = edge_on * (rim_line * around * 1.05 + sheen * lit * 0.30 +
                                 broad * lit * (0.06 + 0.06 * size_factor) +
                                 rim_line * shade * 0.10);
    color += edge_color.rgb * edge_color.a * highlight;

    // Cooler, darker inner edge on the far side plus a soft inner shadow for thickness. Larger
    // shapes get a slightly deeper, softer shadow.
    color *= 1.0 - edge_on * shade * (rim_line * 0.50 + sheen * 0.14);
    color *= 1.0 - lens * shade * (0.09 + 0.06 * size_factor);
    color *= 1.0 - broad * shade * (0.03 + 0.05 * size_factor);
    // Thin ambient definition line around the whole silhouette.
    color *= 1.0 - edge_on * rim_line * 0.05;

    return float4(saturate(color), 1.0);
}
