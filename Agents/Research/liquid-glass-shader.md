# Liquid Glass Shader

Research notes for the shader-based `liquid` glass mode (experimental branch `experimental/liquid-glass`). Reference mod: see AGENTS.local.md.

## What we know

Apple-documented behavior (WWDC25 sessions, Human Interface Guidelines, SwiftUI docs):

- Liquid Glass is a dynamic material that bends, shapes and concentrates light in real time. Apple's HIG illustration shows the background bending near a rounded glass edge. Apple does not publish the edge-distortion profile, refraction index or shader math.
- Highlights and shadows respond to the material's geometry and trace its silhouette; they are not a fixed border. Apple does not document a fixed rim shape or intensity.
- The two variants are `regular` and `clear`. `regular` blurs and adjusts background luminosity for legibility. `clear` is highly translucent so content behind it stays prominent and may need a dimming layer under symbols. Apple does not document a rule where only the rim is blurred and the center stays sharp.
- Tint and appearance adapt to context: hue, brightness and saturation shift with the background; larger elements can show stronger refraction, deeper shadows and softer scattering.
- `glassEffect` defaults to Regular glass on a capsule and anchors the material to the view bounds. `GlassEffectContainer` groups nearby glass shapes so they sample consistently and can blend; glass cannot sample other glass.
- Accessibility settings change the material: Reduced Transparency makes it frostier, Increased Contrast adds stronger borders, Reduced Motion reduces some effects.

Common shader practice in open-source imitations (inference, not Apple's disclosed implementation):

- A signed distance field (SDF) of the rounded shape gives both the silhouette and an edge normal. The background sample is offset along that normal, with displacement weighted by distance from the edge.
- The bend is limited to a bevel band. Displacement peaks at the rim and falls smoothly to zero toward the interior; band width and falloff are tuning parameters.
- Chromatic aberration comes from sampling R, G and B at slightly different offsets, strongest in the bevel band and zero in the flat interior.
- Rim light is approximated with a Fresnel or directional term plus a thin edge line. A soft inner shadow on the side away from the light adds depth.
- Blur is a Gaussian pass; several clones mix blurred and sharp samples by edge distance, boost saturation slightly, then apply tint. Center clarity and saturation boost are implementation choices, not Apple settings.

## Design driven by these findings

- Keep the padded backdrop blur pass as the input. The center stays frosted (`regular` look); the `clear` variant is M2.
- Refract in the HLSL pixel shader from the squircle SDF: outward normal, displacement strong at the rim and falling smoothly to zero over a band tied to the corner radius. No CPU displacement map, no Direct2D DisplacementMap.
- Limit displacement to the padded capture ring so the shader never tears or clamps at the padding seam; clamp UVs to the half-texel range as a last guard.
- Add subtle chromatic dispersion (different R/B offsets) only in the bend band, plus a small saturation boost so blurred color stays alive under the tint.
- Tint stays token driven (`glassTint` x variant `surface`, alpha `glassStrength`); the rim uses `glassEdgeHighlight` and `glassEdgeWidth`. A directional top-left rim highlight and a multiplicative inner shadow on the far side give the glass shape. No new hard-coded theme colors.
- `glassBlurRadius` still sets the Gaussian blur; `glassRefraction` scales the lens displacement.
- If the shader effect cannot be registered, created or set up, `liquid` uses the `blur` look (blur plus tint) and logs the reason once.

## What to verify

- Visual strength of the bend, rim highlight and dispersion on the pill and the overlay panel over colorful and moving backgrounds, at 100 % and 150 % DPI.
- 60 FPS while animating and the idle glass budget (D-024) on integrated graphics, including the oldest supported Intel iGPU.
- That the custom effect works on the WARP fallback device and after theme hot reload, DPI change and overlay height change.

## Constraints

- Custom HLSL pixel shader compiled at build time with `fxc` and embedded as bytecode; no runtime file load or compile.
- Existing stack only: Direct3D 11, Direct2D 1.3, DirectComposition. Shader code stays in `island_ui`.
- `off` and `blur` keep their current look and cost. `off` uses no GPU effect.
- Same `Renderer::draw_squircle_glass` path for the pill and the overlay panel.

## Sources

- Apple, WWDC25 session 219: "Meet Liquid Glass" - https://developer.apple.com/videos/play/wwdc2025/219
- Apple, WWDC25 session 323: "Build a SwiftUI app with the new design" - https://developer.apple.com/videos/play/wwdc2025/323
- Apple Human Interface Guidelines, Materials - https://developer.apple.com/design/human-interface-guidelines/materials
- Apple Developer Documentation: `glassEffect(_:in:)` - https://developer.apple.com/documentation/swiftui/view/glasseffect(_:in:)
- Apple Developer Documentation: `GlassEffectContainer` - https://developer.apple.com/documentation/swiftui/glasseffectcontainer
- Microsoft Learn, Direct2D custom effects - https://learn.microsoft.com/en-us/windows/win32/direct2d/custom-effects
- Microsoft Learn, Direct2D HLSL helpers - https://learn.microsoft.com/en-us/windows/win32/direct2d/hlsl-helpers
- Microsoft Learn, Effect shader linking - https://learn.microsoft.com/en-us/windows/win32/Direct2D/effect-shader-linking
- Microsoft Windows-universal-samples, D2DCustomEffects (RippleEffect pattern for `ID2D1EffectImpl` + `ID2D1DrawTransform`) - https://learn.microsoft.com/en-us/samples/microsoft/windows-universal-samples/d2dcustomeffects
- Open-source shader imitations reviewed for common technique only (no code copied): https://github.com/ybouane/liquidglass , https://github.com/m2-md/liquid-glass-refraction-shader , https://github.com/radiofun/LiquidGlass
