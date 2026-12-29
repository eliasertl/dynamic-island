# Memory

Current state and working memory for dynamic-island. Update this file in every session.

## Current state

**M1 complete, M2 next.** Version `0.1.1`, with post-M1 glass fixes on `main` (not released). Experimental branch `experimental/liquid-glass` (not merged) replaces the `liquid` displacement map with a build-time compiled HLSL shader effect (D-025).

The repo builds locally with CMake presets and vcpkg. `dynamic-island.exe` is the first runnable app: a single-instance top-centre transparent `island_ui` window (Direct2D 1.3 + DirectComposition) with a squircle pill, three glass modes (`off`, `blur`, `liquid`), config and theme hot reload, autostart registration, a performance overlay and a CLI skeleton that prints the version. The island and bar surfaces, components and the dock are still planned.

## What exists

- Build: `CMakeLists.txt`, `CMakePresets.json` (`x64-debug`, `x64-release`, Ninja Multi-Config), `vcpkg.json` (baseline `e456309491fd875487bf02b8a0dca76c1b1b00cc`; nlohmann-json, spdlog, Catch2), `CMake/triplets/x64-windows-island.cmake` (v143 toolset), `CMake/version_generated.hpp.in`, `Tools/bump-version.py`, `Tools/format.sh`. On `experimental/liquid-glass` CMake also finds `fxc.exe` in the Windows SDK and compiles `Src/ui/shaders/liquid_glass.hlsl` to an embedded bytecode header at build time (target `island_liquid_glass_shader`).
- `island_core` (`Src/core/`): version from `VERSION`, paths (`ISLAND_DATA_DIR`/`ISLAND_LOG_DIR` overrides), spdlog rolling file log, settings parse/load/save with defaults and validation, theme token model with defaults matching `Assets/themes/default.json`, strict theme parsing and validation.
- `island_platform` (`Src/platform/`): system theme/animations/high contrast, autostart (HKCU Run value `dynamic-island`), single instance (per-session mutex + focus existing window), event-driven directory watcher (`ReadDirectoryChangesW`), D3D11/D2D/DComp/DirectWrite device and per-window composition surface, live desktop capture (DXGI Desktop Duplication rectangle copy + one GDI BitBlt snapshot to prime) with window capture exclusion (`WDA_EXCLUDEFROMCAPTURE`), resource sampler (CPU, RAM, PDH GPU Engine counters).
- `island_ui` (`Src/ui/`): squircle SDF/gradient, concentric radius, harmonic scale, cell grid snapping, superellipse path geometry, D2D renderer (squircle fill, cached blur effect, build-time compiled HLSL liquid glass custom effect with cached constants, variant-aware tint, live-updated backdrop bitmap, cached text layouts), `FrameScheduler` (idle = no timer, no redraws), transparent composition window with animation timer and a pre-frame callback for backdrop capture.
- App (`Src/app/`): startup order (single instance, settings, theme seed/load, autostart, device, window, capture exclusion, watchers), test pill window, keyboard controls (`1`/`2`/`3` glass modes, `Space` animation, `O` overlay, `Esc` close), live backdrop capture before each frame in `blur`/`liquid`, config/theme hot reload, performance overlay, `PerfOverlay` state unit, local flags `--glass`, `--animate`, `--overlay`, `--no-autostart`, `--exit-after-ms`.
- CLI (`Cli/`): `dynamic-island-cli.exe` prints `dynamic-island 0.1.1` (also `--version`, `--help`).
- Assets: `Assets/themes/default.json` (copied next to the exe and seeded to `%APPDATA%\dynamic-island\themes\default.json`).
- Tests: `Tests/unit/` Catch2 suite `island_tests` (config parse + file round trip, theme validation and default match, version file check, squircle/shapes, grid, `FrameScheduler` performance gate). Fixtures in `Tests/fixtures/`.
- Docs: all `Docs/*.md` refined for M1 where affected; `Agents/Decisions.md` has D-001 to D-025.
- Git: local commits on `main`; M1 release tag `v0.1.1` and GitHub release with `dynamic-island-0.1.1-win-x64.zip`.

## Milestones

| Milestone | Title | Version | State |
| --- | --- | --- | --- |
| M0 | Repo basis and agent docs | 0.1.0 | done |
| M1 | Core shell and renderer | 0.1.1 | done |
| M2 | Island and bar modes + base components | 0.1.2 | next |
| M3 | Launcher and Windows key | 0.1.3 | planned |
| M4 | Flyout, Settings window, widget runtime | 0.1.4 | planned |
| M5 | Dock | 0.2.0 | planned |
| M6 | Notifications | 0.3.0 | planned |
| M7 | Online components and accounts | 0.4.0 | planned |
| M8 | Desktop widgets, polish, installer | 0.5.0 | planned |

## M1 measurements (release build, local machine, AMD Radeon 860M, 2880x1800 60 Hz, 150 % DPI)

- Test pill animation runs at 61 to 66 FPS in all three glass modes.
- Glass `off` while animating: ~0.6 % GPU, 62 MB RAM, 0 % CPU (overlay visible).
- Glass `blur` while animating: ~1.2 % GPU, 68 MB RAM.
- Glass `liquid` while animating: ~5.3 % GPU, 83 MB RAM, ~6 % CPU (overlay visible, displacement map cached).
- Idle without animation and overlay closed: no frame timer, no redraws (unit test covers `FrameScheduler`; app does not start a timer until `Space` or `--animate`).
- Reference laptop with the oldest supported Intel iGPU still needs the manual check before M2.

## Post-M1 glass fix measurements (debug build, local machine)

- `off` + animation + overlay: 65 FPS, ~0.6 % GPU.
- `blur` + animation + overlay: 65 FPS, ~1.9 % GPU.
- `liquid` + animation + overlay: 60 to 66 FPS, ~4.7 % GPU.
- Capture + bitmap upload per frame: about 0.6 to 2 ms total.
- Screenshot check: with glass on, the surface is not in GDI screen captures (expected, `WDA_EXCLUDEFROMCAPTURE`); with glass off it is visible.
- Caveat: these numbers were taken before the padded capture (`27f986a`) and the idle glass timer. The padded blur, the idle 30 FPS glass rate and the oldest supported Intel iGPU are not measured yet.

## Experimental liquid glass shader (`experimental/liquid-glass`, release build, local machine)

- `Src/ui/shaders/liquid_glass.hlsl` (HLSL `ps_4_0`, compiled at build time with SDK `fxc`, embedded header); `Src/ui/src/liquid_glass.cpp` (custom D2D effect, `ID2D1EffectImpl` + `ID2D1DrawTransform`); `Renderer::draw_squircle_glass` feeds it the blurred padded backdrop and falls back to the `blur` draw with one warning if the effect or shader cannot be used. Old DisplacementMap path removed.
- Shader: squircle SDF and gradient in backdrop pixels from `D2DGetScenePosition`; displacement `min(refraction * radius * 0.85, pad * 0.6)` with linear falloff `1 - depth / band`, band = half the shorter side of the shape (min 4 DIP), so the lens spans the whole shape, is strongest at the rim and zero at the center; bend direction = radial in normalized shape coordinates (smooth, no distance-field creases); R/B chromatic split 10 % of the local displacement; saturation 1.10; theme tint; directional top-left rim highlight (`rim_line` using `glassEdgeWidth`) plus broad sheen; thin shadow line and faint shading on the bottom-right side. `MapOutputRectToInputRects` expands the input by the max displacement times `1 + dispersion` so D2D does not crop the blur to the shape bounds. In `liquid` mode the backdrop capture ring is also at least the lens refraction ring (`liquid_glass_pad_px`), so refraction works with small or zero `glassBlurRadius`. Visual check after tuning and facet fix: pill and overlay panel show smooth color warping across the interior like a convex lens with no crease lines, easy to tell apart from `blur`.
- Animating (test animation + animated fullscreen background, overlay on, 17 samples): `liquid` 65.4 FPS avg, 0.96 % GPU, 1.1 % CPU, 85 MB; `blur` 64.9 FPS, 0.76 % GPU, 77 MB; `off` 65.2 FPS, 0.38 % GPU, 61 MB. Same run on `main` (old displacement liquid): 65.5 FPS, 2.38 % GPU, 91 MB. Idle redraw loop with overlay on: `liquid` 22 FPS (33 ms desktop check, same as `main`), 0.33-0.35 % GPU vs 0.85 % on `main`; `blur` 22 FPS, 0.29 %; `off` 0.01 % GPU and no glass timer.
- Fallback verified by forcing `create_liquid_glass_effect` to fail in a temporary build: one warning `liquid glass shader unavailable (...); liquid falls back to blur`, app keeps running. Temp build change reverted.
- Visual check (temp visual patch, reverted; screenshots only in the temp folder): pill and overlay over a bold colour-bar background and a moving mosaic, before (`main`) and after, at 150 % DPI. New look bends the background at the edges, has a thin bright top-left rim and a dark bottom-right edge; `blur` and `off` are unchanged. The old look had no visible bending and a uniform pale inner stroke.
- Limitation seen in the local harness: with live DXGI capture the glass timer stays at 33 ms even on a static background (`main` shows the same) because the excluded window's own presents keep producing desktop frames; the 2 s D-024 slow path was not triggered in the test setup. Idle timer code is unchanged.
- Not verified yet: oldest Intel iGPU, WARP device, 100 % DPI, owner visual review.

## Open questions

| # | Question | Owner | Status |
| --- | --- | --- | --- |
| 1 | Hook injection method into `explorer.exe` with no admin rights | M5 | open |
| 2 | Replace capture exclusion with Windows Graphics Capture per-session display exclusion (build 26100+) so screenshots show the island; cheaper `liquid` graph | M2 | live DXGI capture done (D-022); shader `liquid` done on `experimental/liquid-glass` (D-025); WGC exclusion open |
| 3 | How `island-hook.dll` draws the dock without `island_ui` | M5 | open |
| 4 | Tray icon ownership between hook and app | M5 | open |
| 5 | Sparse MSIX registration and removal before M8 has an installer | M6 | open (plan: D-018) |
| 6 | Per-app banner suppression API and notification center policy key | M6 | open |
| 7 | vcpkg baseline, preset names, C++/WinRT header source | M1 | resolved in M1 (D-020) |
| 8 | File search index source and scope for the launcher | M3 | open |
| 9 | Default theme token values | M1 | resolved in M1 (`Assets/themes/default.json`) |
| 10 | Hardware sensor source without adding a heavy dependency | M7 | open |
| 11 | Glass strength slider in Settings > Appearance (runtime control over `glassStrength`) | M4 | planned (D-022) |

## Known M1 limitations (owned by M2)

- While glass is `blur` or `liquid`, the surface is excluded from screen capture tools (`WDA_EXCLUDEFROMCAPTURE`), so screenshots and recordings do not show the island. Glass `off` is capturable. Replaced by WGC display exclusion on build 26100+ in M2.
- Desktop Duplication delivers frames only when the desktop changes. While glass is on, an idle 1 ms timer checks at 30 FPS or more and slows to every 2 s when the desktop is static (D-024); capture loss is retried on the slow tick. Glass `off` has no timer and no idle redraws.
- Only the `off`/`blur`/`liquid` glass modes exist; the `regular`/`clear` liquid variants, live activities and both island/bar surfaces are M2.
- The test window stays at the top centre of the primary monitor.

## Recent changes

- 2026-12-29: Liquid glass facet fix on `experimental/liquid-glass` (not merged). The full-shape lens used the squircle distance-field gradient as its bend direction, which has creases along the corner diagonals and made the pill look like four triangles in screenshots. Replaced it with a radial normal in normalized shape coordinates: smooth over the whole shape, still strongest at the rim and zero at the center. `blur` and `off` unchanged. Debug and release build pass; `ctest` passes; release smoke runs clean; new before/after screenshots captured locally (temp capture patch reverted).

- 2026-12-29: Liquid glass lens tuning on `experimental/liquid-glass` (not merged). Fixed the shader reading the lens band from `shape_data.w` instead of `.z` after the review cleanup moved it, which made the band 1 px wide and left only the rim visible. Widened the band to half the shorter side and changed the falloff from squared to linear, so the lens spans the whole shape and is zero at the center. `blur` and `off` unchanged. Debug and release build pass; `ctest` passes; release smoke runs clean; before/after screenshots captured locally with a temporary app capture patch (reverted).

- 2026-12-29: Liquid glass shader review fixes on `experimental/liquid-glass` (details in Review log): refraction ring in the backdrop padding for small or zero blur radius, per-factory registration check, checked effect output, dispersion-based input margin, shader constants uploaded only when they change, dead code removed. Not merged.

- 2026-12-29: Experimental branch `experimental/liquid-glass` (not merged). `main` got one commit adding the branch rule to `AGENTS.md` (`96c02e8`). On the branch: research notes `Agents/Research/liquid-glass-shader.md` (`f88d8aa`); then the shader-based `liquid` mode (D-025) with build-time `fxc` compilation into embedded bytecode, custom Direct2D effect, SDF lens refraction with dispersion and directional rim, removed DisplacementMap/CPU map, blur fallback with one warning, cached shader constants, docs updates. Release numbers and fallback test are in the experimental section above. Not merged, pushed or tagged; merge waits for owner confirmation.

- 2026-12-29: Glass review fixes. The glass timer now runs with 1 ms timer resolution so 33 ms gives 30 FPS or more (it ran at ~21 FPS on the default 15.6 ms tick). Capture loss is retried on the slow tick; exclusion is reverted when live capture is not active so screenshots show the flat-tint island; the idle tick skips the second capture on redraw; a theme blur-radius change resets the backdrop and re-primes; display/DPI restart forces the fast timer; `expand_screen_capture` copies rows and repeats edge pixels instead of a per-pixel loop (unit test added). Docs updated for D-022/D-024.

- 2026-12-29: Uniform blur at glass edges. The backdrop capture is padded by `ceil(glassBlurRadius * 1.5 * dpi / 96)` px on each side (clamped to the monitor, missing border pixels repeated), and the renderer offsets the blur/liquid image by the padding. The Gaussian kernel is no longer cut off at the surface edges. `expand_screen_capture` added in platform; `Renderer::set_backdrop` takes the padding in pixels.

- 2026-12-29: Glass refresh timer (D-024). With glass `blur`/`liquid`, a 33 ms timer checks the desktop capture and updates/redraws when a new frame arrives (30 FPS or more); after 1 s without desktop changes it slows to a 2 s check. Island animation still updates the backdrop every frame at 60 FPS. Glass `off` keeps no timer and no idle redraws. Docs/Performance.md and AGENTS.md updated.
- 2026-12-29: Post-M1 bug-fix commit (local only, no release). Live glass backdrop: `blur` and `liquid` capture the desktop behind the surface with DXGI Desktop Duplication on every frame (window excluded with `WDA_EXCLUDEFROMCAPTURE`, toggled with glass mode; static desktop primed once with GDI BitBlt); backdrop bitmap reused and updated with `CopyFromMemory`; displacement maps cached per surface rect; DPI/display change restarts the capture. Tint fix: glass tint is the tint token multiplied by the active variant surface color, and edge highlight alpha is lower, so dark glass stays dark. Release rule: releases, tags and pushes only after the user confirms in chat (D-022, D-023). Planned glass strength slider noted for M4. Build and tests re-run locally; debug `blur` 65 FPS, `liquid` 60-66 FPS with overlay and animation, `off` 65 FPS; GDI screenshot confirms the island is excluded while glass is on and visible with glass `off`.
- 2026-12-28: M1 done. Added build system and presets, `island_core`, `island_platform`, `island_ui`, app, CLI, tests, default theme, tools, M1 docs and decisions D-019 to D-021. Bumped `VERSION` to 0.1.1. Verified locally: debug and release build, `ctest` pass (14 test cases), single instance focus, autostart Run value, live glass mode switch and theme hot reload (screenshots), overlay FPS/GPU numbers, CLI version. Tag `v0.1.1`, push and GitHub release with `dynamic-island-0.1.1-win-x64.zip`.

## Review log

- 2026-12-29, liquid glass shader review (fresh reviewer agent, no implementation context; commits f88d8aa, e7bf861, f0ed1a1). Findings and fixes:
  1. Refraction vanished when `glassBlurRadius` was 0 and weakened with small blur radii, because the displacement cap followed the blur padding ring. Fixed: `liquid_glass_pad_px` adds a lens ring to the backdrop padding in `liquid` mode (`blur` and `off` padding unchanged); a glass mode switch clears the fresh-backdrop flag so the new ring is captured; D-025, Theming and research notes updated.
  2. Factory registration cached one raw `ID2D1Factory1*`, so a second factory or a reused address could skip or repeat registration. Fixed: check `ID2D1Factory1::GetRegisteredEffects` for the effect ID instead of caching a pointer.
  3. If the effect output image could not be read, `liquid_image_` stayed null and every frame fell back to blur without the one-time warning. Fixed: read the output with `ID2D1Effect::GetOutput` and fail through `fail_liquid_shader` if it is null.
  4. The effect input margin used a fixed 1.15 factor instead of the dispersion constant. Fixed: margin = max displacement x (1 + dispersion).
  5. The effect uploaded constants on every prepare while docs said the blob is only re-uploaded on input changes. Fixed: a dirty flag uploads only when the constants changed; wording corrected in Architecture and D-025. With the overlay on, pill and panel still alternate the blob each draw.
  6. Cleanup: removed unused `liquid_registration_attempted_`, dead cbuffer fields (refraction, padding), duplicate include and `<vector>`; moved the `Constants` blob setter to `set_liquid_glass_params`; reused the lens falloff in the shader instead of a duplicate `rim` term; fixed the radius-0 shader SDF to the Euclidean box distance and the wrong error text for a null output pointer.
  Checks: debug and release build pass with `/W4 /WX`; `ctest` passes in both presets; release app runs `liquid`, `blur` and `off` with overlay (exit 0, no warnings); `liquid` with a `glassBlurRadius: 0` theme runs clean; forced failure of effect creation logs exactly one warning and falls back (temp change reverted). Not re-viewed: visuals of the zero-blur case, 100 % DPI, WARP, oldest iGPU.
- 2026-12-29, glass backdrop review (fresh reviewer agent, no implementation context; last three commits 9985e92, a426318, 27f986a). Findings and fixes:
  1. 33 ms `WM_TIMER` ran at ~21 FPS on the default 15.6 ms tick. Fixed: `timeBeginPeriod(1)` while the fast glass timer runs (matching `timeEndPeriod` on slow/off/exit).
  2. Capture loss never recovered. Fixed: `on_glass_tick` calls `apply_capture_exclusion()` when duplication is inactive and stays on the 2 s retry interval until it works.
  3. Exclusion stayed on while only a flat tint was shown. Fixed: `WDA_NONE` is restored when duplication or exclusion cannot start.
  4. Static desktop to a moving one waited up to 2 s. Kept: the owner allowed a slow check for a static background; the 1 s static window and 2 s slow interval follow D-024.
  5. Double capture per shown frame. Fixed: the idle tick marks the backdrop fresh so the redraw's pre-frame callback does not capture again.
  6. Theme blur radius change kept the old padded backdrop. Fixed: `reload_from_disk` clears the backdrop and re-primes when the pad changes; DPI/display restarts force the fast timer.
  7. `expand_screen_capture` per-pixel loop. Fixed: row memcpy with edge fills; added `Tests/unit/platform/test_screen_capture.cpp`.
  8. Stale docs/measurements. Fixed: Architecture, Design, Performance, screen_capture.hpp comment and D-022 wording updated; Memory notes that post-padding and idle glass timings are not measured yet.
- 2026-12-28, M1 review (fresh reviewer agent, no implementation context). Findings and fixes:
  1. Definition-of-done docs still said M1 next and `VERSION` was 0.1.0. Fixed: bumped to 0.1.1, ticked M1 roadmap boxes, rewrote Memory, refreshed Repo-Layout and Glossary statuses.
  2. Theme typography had one weight while app hard-coded 600/400. Fixed: added `titleWeight` token in the model, default theme, fixture and parser; renderer reads both weights.
  3. `--glass`/`--overlay` overrides were re-applied after hot reload, so key changes reverted. Fixed: CLI overrides apply only at startup.
  4. DPI change left a stale backdrop. Fixed: backdrop is cleared on `WM_DPICHANGED` (flat tint fallback) and text cache is invalidated; live capture is M2 work.
  5. FPS and frame time could disagree and had two owners. Fixed: extracted `PerfOverlay` (one owner for frame timing, resource samples and text); stopping animation clears frame history.
  6. Unused pieces: dead `initguid.h` include removed; unused `wil` dependency removed from manifest, CMake and docs; unused fixture wired into a settings load/save round-trip test; stale `.gitkeep` files removed from populated folders.
  7. `App` duplicated animation state with `Window::scheduler_`. Fixed: `Window` is the single animation owner; removed `App::animating_`.
  8. Release steps were pending. Done after the fixes: final local release build and `ctest`, zip artifact, commit, tag `v0.1.1`, push, GitHub release.
- 2026-12-28, M0 review (fresh reviewer agent, no implementation context). Findings and fixes:
  1. Reference loader named in `Agents/Research/inspiration-analysis.md`. Fixed: rewrote to generic wording; loader, repository and author are not named.
  2. M0 checklist unticked while claiming done. Fixed: ticks added after the review fixes, this log filled.
  3. "flyout" used alone in `Agents/Research/rendering-and-glass.md` and `Docs/Settings-and-Data.md`. Fixed: "Control Panel flyout" everywhere.
  4. `Docs/Architecture.md` said `island_ui` applies to every surface including the dock, against D-002. Fixed: the D2D/DComp stack applies to every surface; the dock uses its own compact code and does not link `island_ui`.
  5. `Agents/Research/apple-hig.md` lacked the `What we know` heading. Fixed: heading added.
  6. Monitor placement of the launcher differed between `Docs/Architecture.md` and `Docs/Launcher.md`. Fixed: Architecture defers to `Docs/Launcher.md` for the launcher.
  7. Performance overlay toggle location differed between `Docs/Performance.md` and `Docs/Settings-and-Data.md`. Fixed: About pane.
  8. `Docs/Architecture.md` had no lifecycle sequence. Fixed: `Lifecycle` section added (startup, safe mode, shutdown).
  9. Launcher history and action registry ownership not stated. Fixed: `launcher.json` added to the data table in `Docs/Settings-and-Data.md`; action registry owner `Src/launcher/` stated in `Docs/Launcher.md`.
  10. `Docs/Design.md` draft numbers read as owner-set (24 px status item target, one-line title). Fixed: marked as draft theme-token values.
