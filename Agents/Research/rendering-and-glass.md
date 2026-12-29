# Rendering and Glass

Research notes for M1 and M2. Reference mod: see AGENTS.local.md.

## What we know

- Direct2D 1.3 with a DirectComposition swap chain gives per-pixel alpha on a transparent window with DWM-composited visuals, without XAML. `IDCompositionDesktopDevice` / `IDCompositionDevice3` hosts visuals; DWM composites them.
- `IDCompositionVisual` effect graphs can host D2D effects (`CLSID_D2D1GaussianBlur`, `CLSID_D2D1Turbulence`, `CLSID_D2D1DisplacementMap`, `CLSID_D2D1Blend`, `CLSID_D2D1ColorMatrix`, `CLSID_D2D1Composite`, `CLSID_D2D1Scale`) for blur, refraction and edge highlights.
- Backdrop blur behind a window can be done with:
  - DWM system backdrop (`DwmSetWindowAttribute` with `DWMWA_SYSTEMBACKDROP_TYPE`: Mica, Acrylic, Tabbed) for whole windows; it follows system appearance but cannot be shaped to an arbitrary squircle island and does not refract.
  - `DwmEnableBlurBehindWindow` (old, rectangular, no refraction).
  - Render the blurred backdrop ourselves: capture the desktop region under the surface with Windows Graphics Capture or `DwmActivateWindow`-free capture, blur it in a D2D effect graph, then draw the tint, edge highlights and content on top. This is the only option that works for a transparent shaped island and gives us refraction control.
- A squircle SDF can be evaluated in a pixel shader for refraction: offset the backdrop sample along the gradient of the superellipse distance field near the edge, add a highlight on the rim, and blur first.
- `ID2D1DeviceContext::DrawImage` with a custom vertex/pixel shader via `ID2D1Effect` (custom effect, `ID2D1PixelShaderEffect` / `CLSID` registration) is the path for custom refraction.
- `DwmGetCompositionTimingInfo` and `IDCompositionDesktopDevice::WaitForCommitCompletion` help with frame pacing; `IDCompositionTarget` / `Commit()` batches changes per frame.
- Occupancy and format: `DXGI_FORMAT_B8G8R8A8_UNORM` premultiplied alpha, D3D11 device with `D3D11_CREATE_DEVICE_BGRA_SUPPORT`, WARP fallback only if hardware is missing.

## Three glass modes (binding)

| Mode | Implementation | Budget |
| --- | --- | --- |
| `off` | Flat theme fill, opaque or lightly translucent. No blur, no refraction, no backdrop capture. | GPU < 1 % while animating on integrated graphics. |
| `blur` | Backdrop capture + Gaussian blur (downscaled) + tint. No refraction. | 60 FPS minimum; idle budgets hold. |
| `liquid` | Blur + refraction via SDF displacement + edge highlight. `regular` for text-heavy surfaces, `clear` only over rich media. | 60 FPS minimum; idle budgets hold. |

M1 implementation (D-019): the backdrop is a desktop snapshot of the surface rectangle captured with GDI BitBlt before the window is shown. `blur` draws a cached D2D Gaussian blur effect graph over the snapshot with the theme tint. `liquid` adds a D2D displacement map built from the squircle distance field plus an inner edge highlight. `off` is a flat fill with no GPU effect. Effect objects and the displacement map are cached; the snapshot refreshes only at start and on move. Live per-frame backdrop capture is evaluated in M2.

Experimental liquid glass shader: `liquid` is replaced by a custom Direct2D effect with a build-time compiled HLSL pixel shader that refracts the padded blurred backdrop from the squircle SDF, adds subtle dispersion, tint and a directional rim. The old displacement map is removed; if the shader cannot be used, `liquid` falls back to the `blur` look. See `Agents/Research/liquid-glass-shader.md`.

## Options to verify (M1/M2)

1. Backdrop capture method: Windows Graphics Capture (`GraphicsCaptureItem` on the monitor, `Direct3D11CaptureFramePool`) vs `Dwm` thumbnail APIs (`DwmRegisterThumbnail` does not give pixels) vs DXGI desktop duplication (excluded: cannot capture own window/overlays and needs careful handling of protected content). Verify latency and overlay exclusion; our own windows must not appear in the capture.
2. Whether to use the DWM system backdrop for the Settings window only (it is a normal rectangular window) while the island and bar use our own glass. One glass mode setting must still control all surfaces.
3. GPU cost of downscaled blur (for example capture at 1/2 or 1/4 size, blur, upscale) on the oldest Intel iGPU.
4. Custom effect route: pixel shader via `ID2D1Effect` with a compiled HLSL (`fxc`/`dxc` at build time) and D2D's effect description, or `ID2D1DeviceContext5::CreateSpriteBatch`? Verify what is available in D2D 1.3 and the SDK. Resolved on `experimental/liquid-glass`: custom `ID2D1EffectImpl` + `ID2D1DrawTransform` with `fxc`-compiled pixel shader embedded as bytecode (see `Agents/Research/liquid-glass-shader.md`).
5. Edges: anti-aliased squircle clip via geometry or SDF mask; edge highlight width from the theme token.

## Why no XAML / WinUI / WebView2

- XAML and WinUI bring a large runtime, a second layout/visual model and cannot draw our squircle or custom glass without escaping to DComp anyway.
- WebView2 adds a Chromium runtime per surface (memory, startup, GPU cost) and cannot reach the performance budget.
- A small retained toolkit on D2D/DComp gives full control over shapes, effects, dirty regions and frame timing, and keeps the idle footprint low.

## What to verify

- Minimum D2D/DComp API set available on 22H2 (DComp 1.3 features).
- Whether DWM system backdrop can be clipped to a squircle for the Settings window or must be replaced by our own glass.
- Blur/refraction shader cost at 60 FPS on the reference laptop.
- How to exclude our own overlays from the backdrop capture (M1 captures the snapshot before the window is shown; a live capture path in M2 must exclude our windows).
- Protected content (DRM video) behavior: the capture may be black; the glass falls back to tint only.

## Constraints

- Glass only on the functional layer (island, bar, dock, Control Panel flyout, menus, notifications, widget containers); never inside content.
- `off` is always available and uses no GPU effect; it is the forced fallback.
- 60 FPS minimum on integrated graphics; idle budgets in `Docs/Performance.md`.
- Every rounded shape is a squircle with concentric radii.
- The hook draws the dock with its own compact code; shared math lives in `island_core` / `island_platform`, not `island_ui`.

## Sources

- Microsoft Learn: Direct2D effects, `ID2D1Effect`, custom effects, DirectComposition (`IDCompositionDesktopDevice`, `IDCompositionVisual`), `DwmSetWindowAttribute` (`DWMWA_SYSTEMBACKDROP_TYPE`), Windows Graphics Capture.
- WinUI / Fluent Design docs: Acrylic and Mica material descriptions (as background reading only; not a dependency).
- Reference mod: see AGENTS.local.md.
