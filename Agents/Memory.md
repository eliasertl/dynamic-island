# Memory

Current state and working memory for dynamic-island. Update this file in every session.

## Current state

**M2 complete (review done, release waits for owner confirmation).** Version `0.1.2`. Built on `main`; shader liquid glass (D-025) is part of `main`.

`dynamic-island.exe` now shows one line of components in three modes: `island` (pill that reserves a 30 DIP strip), `pill` (same pill, floats, no reserved space) and `bar` (full-width strip that reserves 28 DIP). Notifications, the launcher card and the notes flyout drop below the line. All three glass modes work on all surfaces. Eleven M2 components read real data. Edit mode moves and resizes component slots on a surface grid, saves `layouts\<mode>.json` and hot-reloads it. The dock, full launcher, Settings window, Control Panel flyout and notifications listener are still planned.

## What exists

- Build: `CMakeLists.txt`, `CMakePresets.json` (`x64-debug`, `x64-release`, Ninja Multi-Config), `vcpkg.json` (baseline `e456309491fd875487bf02b8a0dca76c1b1b00cc`; nlohmann-json, spdlog, Catch2), `CMake/triplets/x64-windows-island.cmake` (v143 toolset), `CMake/version_generated.hpp.in`, `Tools/bump-version.py`, `Tools/format.sh`. `fxc.exe` from the Windows SDK compiles `Src/ui/shaders/liquid_glass.hlsl` at build time (target `island_liquid_glass_shader`).
- `island_core` (`Src/core/`): version from `VERSION`, paths (`ISLAND_DATA_DIR`/`ISLAND_LOG_DIR` overrides, plus layouts/notes/cache folders), spdlog rolling log, settings parse/load/save with defaults and validation (`mode`, `glassMode`, `barNotificationPosition`, `components`), layout model (`default_layout`, `parse_layout`, load/save, `move_slot`, `resize_slot` with 24+4 DIP grid snapping), theme token model with defaults matching `Assets/themes/default.json`, strict theme parsing and validation.
- `island_platform` (`Src/platform/`): system theme/animations/high contrast, autostart, single instance, event-driven recursive directory watcher, D3D11/D2D/DComp/DirectWrite device and composition surface, live desktop capture with capture exclusion, resource sampler, WinHTTP GET (`http`), Core Audio default endpoint volume/mute (`volume`), monitor brightness via DXVA2 (`brightness`).
- `island_ui` (`Src/ui/`): squircle SDF/gradient, concentric radius, harmonic scale, cell grid snapping, superellipse path geometry, D2D renderer (squircle fill, cached blur effect, build-time compiled HLSL liquid glass effect, variant-aware tint, live-updated backdrop bitmap, cached text layouts with per-call font family and `draw_symbol` through Segoe Fluent Icons), `FrameScheduler`, transparent composition window with animation timer and mouse/character callbacks.
- `island_shell` (`Src/shell/`): `compute_surface` for one-line pill/island/bar sizes, card below the line (notification, launcher, notes heights; notifications at bar centre/left/right or pill center; flyouts anchored under their widget and clamped to the monitor with an 8 DIP gap), `slot_rect` (left/right anchor, edit mode), `SurfaceAnimator` (ease-out interpolation, card grows/shrinks).
- `island_components` (`Src/components/<name>/`): shared `Component` interface, `Snapshot`, `Action`, `render_chip` helper; components: clock, media (SMTC + C++/WinRT, event-driven worker), sysmon (CPU/RAM/GPU/net/disk, 1 s tick, redraw only on change), volume + brightness (Core Audio callback thread, brightness via DXVA2), battery, notes (JSON in `notes\notes.json`), timers (timer/stopwatch/pomodoro, live activity), worldclock (C++20 tzdb), weather (Open-Meteo + ip-api location, cache, backoff), layout helper (snap active window zones), launcher basic (Start Menu shortcuts + small search panel).
- App (`Src/app/`): startup order, single instance, settings/theme/layout load and seeding, component registry with enable/disable sync, one component timer for earliest due time, hover-free render of island/bar surfaces with glass, edit mode drag/resize with save and hot reload, sample notification (`F`), basic launcher (`K`), focus/keys, overlay, live glass capture, `PerfOverlay`. Local flags: `--glass`, `--mode`, `--notification`, `--edit`, `--animate` (starts timer activity), `--overlay`, `--no-autostart`, `--exit-after-ms`.
- CLI (`Cli/`): `dynamic-island-cli.exe` prints `dynamic-island 0.1.2`.
- Assets: `Assets/themes/default.json`.
- Tests: Catch2 suite `island_tests` (31 test cases): config (+ bar position/components, pill mode), layout (+ defaults for island/pill/bar, one-line arrange order and `minWidth` round trip, round trip, validation, bounds-aware snapping), theme, version, squircle/shapes, grid, `FrameScheduler`, screen capture expand, shell surfaces/animator (+ theme radii, one-line pill, card heights), timers component, basic launcher Start Menu scan and layout helper actions.
- Docs: `Docs/*.md` refined for M2 where affected (Design, Architecture, Components, Settings-and-Data, Build, Testing, Repo-Layout, Performance); `Agents/Decisions.md` has D-001 to D-026.
- Git: local `main` commits; M1 release tag `v0.1.1`. M2 release not tagged yet (needs owner confirmation, D-023).

## Milestones

| Milestone | Title | Version | State |
| --- | --- | --- | --- |
| M0 | Repo basis and agent docs | 0.1.0 | done |
| M1 | Core shell and renderer | 0.1.1 | done |
| M2 | Island and bar modes + base components (incl. pill mode, D-027) | 0.1.2 | done (owner feedback applied; release needs confirmation) |
| M3 | Launcher and Windows key | 0.1.3 | next |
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
- Idle without animation and overlay closed: no frame timer, no redraws.

## M2 measurements

- Debug build, local machine, 144 dpi, bar mode glass `off`, overlay on, 7 s: CPU 0.0-0.2 %, RAM 77-78 MB, GPU 0.02-0.10 %. Well inside the idle bar budget.
- Non-card surface changes (for example mode or content width) animate with the theme's medium duration; cards (notification, launcher, notes) snap open and close. Not yet measured on the oldest supported Intel iGPU.
- Smoke runs (debug and release) with `--mode island|bar`, `--glass off|blur|liquid`, `--notification`, `--edit`, `--animate`, `--overlay`: exit 0, no warnings or errors; liquid shader log has no fallback warning.
- Hot reload verified by editing `layouts\bar.json` and `settings.json` while running: "layout reloaded for bar", "glass mode -> blur", "mode -> bar" logged.
- Not yet verified: visual review of the rendered components in both modes, oldest supported Intel iGPU FPS, multi-monitor.

## Open questions

| # | Question | Owner | Status |
| --- | --- | --- | --- |
| 1 | Hook injection method into `explorer.exe` with no admin rights | M5 | open |
| 2 | Replace capture exclusion with Windows Graphics Capture per-session display exclusion (build 26100+) so screenshots show the island; cheaper `liquid` graph | M2 -> later | live DXGI capture done (D-022); shader `liquid` done (D-025); WGC exclusion still open (not done in M2) |
| 3 | How `island-hook.dll` draws the dock without `island_ui` | M5 | open |
| 4 | Tray icon ownership between hook and app | M5 | open |
| 5 | Sparse MSIX registration and removal before M8 has an installer | M6 | open (plan: D-018) |
| 6 | Per-app banner suppression API and notification center policy key | M6 | open |
| 7 | vcpkg baseline, preset names, C++/WinRT header source | M1 | resolved in M1 (D-020) |
| 8 | File search index source and scope for the launcher | M3 | open |
| 9 | Default theme token values | M1 | resolved in M1 (`Assets/themes/default.json`) |
| 10 | Hardware sensor source without adding a heavy dependency | M7 | open |
| 11 | Glass strength slider in Settings > Appearance (runtime control over `glassStrength`) | M4 | planned (D-022) |
| 12 | Per-monitor island/bar placement (M2 uses the primary monitor only) | M4/M5 | open |
| 13 | Settings file reload logs "settings reloaded" on any data-dir change (noisy but harmless) | M4 | open |
| 14 | Split `Src/app/main.cpp` (component registry, surface painting, edit drag) into smaller owners | M3 | open |
| 15 | Move the Core Audio callback listener into `island_platform` so the volume component uses a platform API | M4 | open |
| 16 | Top app bar reservation uses the primary/nearest monitor only; multi-monitor strips come with per-monitor placement (M4/M5) | M4/M5 | open |

## Known M2 limitations

- Island and bar run on the primary monitor only; the window is positioned from the monitor nearest its current window.
- While glass is `blur` or `liquid`, the surface is excluded from screen capture tools (`WDA_EXCLUDEFROMCAPTURE`), so screenshots and recordings do not show it. Glass `off` is capturable. WGC display exclusion is still open (question 2).
- The basic launcher lists Start Menu shortcuts first and then enabled component actions (no files/settings search, ranking or quick actions); the Windows key trigger is M3.
- No Settings window or Control Panel flyout yet: mode, bar notification position, glass and component toggles are changed by keys or by editing `settings.json`.
- Notes open a flyout card with a focused field (accent caret and underline); a static caret is drawn, there is no blinking or click-to-place caret.
- Weather needs internet; offline it shows cached data marked "(stale)" or a clear error, retrying with backoff.
- Motion is a single layout lerp (size and shape); no per-element crossfade.

## Recent changes

- 2026-12-29: New cards open from their own position (D-034). Added `collapsed_card_start(target)` in shell; `refresh_surface` uses it as the animation start when a card opens from the fully closed state (`!animator_.active() && !target.show_notification`), so the card grows straight down under its widget instead of sliding from the pill center or the last card. Replacing an open card still transitions from the current layout. New surface test (32 test cases). Debug and release builds and `ctest` pass.

- 2026-12-29: Flyout anchoring and compact overlay (D-033). New surface test `flyout cards anchor under their widget and stay on the monitor` (31 test cases). `SurfaceInput` gains `use_anchor`/`anchor_x`; `App::card_anchor_x()` computes the widget center from the packed row; `anchored_card_left()` clamps the 360 DIP card to the monitor with an 8 DIP gap on each side; for island/pill the window grows around pill and card via base coordinates so the pill stays centered; collapsed card rects sit at the anchored position. Notifications unchanged. Performance overlay is now a text-sized card (max 360 DIP, left edge of the line, below it). New surface test `flyout cards anchor under their widget and stay on the monitor` (31 test cases). Verified with window captures: pill notes flyout under the Notes slot, bar with only Notes at the left edge opens the card 8 DIP from the screen edge, compact overlay card under the pill. Debug and release builds and `ctest` pass.

- 2026-12-29: Owner feedback on D-031 (D-032). Notes slot label is always `Notes` (`NotesComponent::snapshot` compact fixed; note text only in the flyout). Card open/close animates again without the old pop: closed surface layouts keep a zero-height card rect at the card position, `SurfaceAnimator` keeps `show_notification = from || target`, and `App::closing_card_` keeps the closing card's content drawn until the animation ends (`close_notes`, `close_launcher`, `hide_notification`, disabling a component; cleared in `on_frame`/snap). `Apps` slot toggles the launcher (`close_launcher` no longer clears the query; `open_launcher` clears it). Surface tests updated for the collapsed card rect and the closing animation (still 31 test cases). Verified with window captures: notes flyout mid-open and open with label `Notes` while text `Test note` is typed, switching to launcher then clicking Apps again closes it (capture shows the closing card mid-shrink). Debug and release builds pass.

- 2026-12-29: Self-review fixes (D-031). Edit mode in island/pill widens the pill to the layout extent and edits the one line: horizontal drag reorders, corner drag sets `minWidth`, row is tidied by `arrange_layout_row()` and saved; normal row uses layout order + `max(chip width, minWidth)`. `M`/`E` work after any component click. Cards snap on open/close (no 50% pop or stale notification during close). Disabling notes/launcher closes its card. Empty-field caret no longer overlaps the placeholder. Removed dead `SurfaceInput::edit_mode/bar_radius`; shared row constants `kRowGap/kRowSidePad/kRowHeight`; layout defaults fit content (pill extent 962 DIP). Tests: new `arrange_layout_row` / `minWidth` round-trip case (31 test cases). Docs updated (media slot, edit mode, Testing wording, Design live activity, D-029 row width note).

- 2026-12-29: Notes flyout, focused text inputs and content-packed row (D-030). Clicking `notes` opens a 360x148 DIP flyout card below the line; typing goes to the note via the flyout (`Enter` newline, saved while typing); `Esc`/click again/`Apps`/notification closes it. Launcher search field and notes field draw an accent caret and accent underline (`Renderer::measure_text` added). Normal display packs the one-line row by measured chip width (`chip_width` in `render_chip.hpp`) with equal 4 DIP gaps in pill and bar (bar status group packed from the right edge); rendering and hit-testing share `App::row_slots`; layout slot positions now apply to edit mode only. Removed `island_panel_open_` feedback leftovers and the old slot loop in render/click. Verified with window captures: pill row uniform spacing (896 DIP wide), notes flyout open with caret and saved text `Buy milk now`, launcher open with caret and filtered query `able`, bar left/right groups with equal gaps. Unit tests cover the notes card in `test_surface.cpp`; debug and release builds and `ctest` pass (30 test cases).

- 2026-12-29: All three modes are one line (D-029). Island and pill now share the same content-sized pill (11 slots: clock, weather, media, notes, Apps launcher, timers, layout, volume, battery, sysmon, worldclock; layout 956 DIP wide, 30 high) with no expanded island, no component panel and no detached activity shapes; live activity shows inline in the slots. `island` reserves a 30 DIP strip with the top app bar, `pill` reserves nothing and floats, `bar` is the full-width strip with a 28 DIP strip. Notifications and the launcher drop below the line as a 360 DIP card in every mode (centered under the pill, window widens and stays centered). Layout version 3 (defaults reset old files). Removed `island_panel_open_`, `App::live_activities()`, `SurfaceLayout::expanded/detached` and the island expanded/activity/panel constants. Verified: pill 956x30 DIP centered at 144 dpi with work area 0,0,1920,1200 (no reservation), island same window with work area top 30, bar full width with same line and no overlap; debug and release builds and `ctest` pass (30 test cases).

- 2026-12-29: Media live activity now requires `has_session && playing` (`MediaComponent::live_activity()`); a paused media session stays only in the media slot and does not expand the island. Docs/Components updated.

- 2026-12-29: Owner feedback on D-027 (D-028). Components are mouse only (`Tab`, `Enter`/`Shift+Enter` activation and focus highlights removed; `M`, `E`, `Esc` remain). Bar is solid with radius 0. Island and pill are flush with the top edge with square top corners and round bottom corners (shape drawn one radius above the window top; detached shapes too); pill strip is now 30 DIP. Panel slots two 210 DIP columns with 4 DIP gaps (min height 232); bar slots content-fitted with 4 DIP gaps and battery widened to 128 DIP. Typography defaults body 13 / caption 12 / title 14. Battery has no progress bar and shows one inline line (percent + remaining time/state). Theme files carry `version: 2` and existing seeded default theme files are upgraded on start; layouts bumped to version 2 and bad/old layout files are rewritten with defaults. Verified with window captures of bar, island edit panel and compact island; debug and release builds and `ctest` pass (30 test cases).

- 2026-12-29: Owner feedback after M2 review (D-027). Added third mode `pill` (same compact pill as island, reserves its strip at the top edge with a top app bar like `bar`; `M` cycles island -> pill -> bar, `--mode pill`, own `layouts\pill.json`). Matched the reference mod metrics: compact pill 120x30 DIP, 6 DIP top margin, radius 16; expanded island 440 wide (activity 64, notification 76, panel 248, launcher 220), content inset 8; bar 28 high, radius 0, flush top, card 360x74; default layouts re-fitted (panel two 208 DIP columns with 8 DIP gaps, bar slots content-fitted with 6 DIP gaps, no overlap); typography defaults body 12 / caption 11 / title 13; chip icon 14/15 in 18/20 slot, 4 DIP padding, 2 DIP progress bar. Removed development shortcuts `1`/`2`/`3`, `C`, `F`, `K`, `O`, `P`; global keys are now `M`, `E`, `Tab`, `Enter`, `Shift+Enter`, `Esc`. Edit handles only draw in edit mode. Verified visually with window captures in bar, pill activity, island edit panel and compact island; `pill` reserved 42 DIP (63 px at 144 dpi) in the work area. Debug and release builds and `ctest` pass (30 test cases).

- 2026-12-29: M2 review fixes on `main` (see review log): launcher app list and query typing fixed, layout helper tracks the last foreground window, surface radii from theme tokens, island component panel on click, edit slot bounds and right-anchor resize, duplicate surface resize removed, sysmon n/a for missing PDH counters, weather daily fields removed, secondary action wired, UTF-8 helpers in core, `is_compact` helper. Added shell radius/panel tests and launcher/layout tests. Debug and release build and `ctest` pass; release smoke runs clean.

- 2026-12-29: M2 implemented on `main`. Added settings fields (`barNotificationPosition`, `components`), layout model (`Src/core/layout.*`), platform helpers (WinHTTP, Core Audio volume, monitor brightness), renderer symbol/font support and window mouse/character callbacks, `island_shell` surface geometry/animation, `island_components` (11 components), app wiring (mode switch, expand/collapse animation, edit mode drag/resize/save, hot reload of layouts, sample notification, basic launcher, focus keys, component timer), tests (config, layout, shell, timers), docs and D-026. Bumped `VERSION` to `0.1.2`. Debug and release builds and `ctest` pass; smoke runs clean in both modes with all glass modes; hot reload verified. Fixed a shutdown hang where the volume listener thread waited on an event that was never set.

- 2026-12-29: Earlier M1 and liquid glass work (D-022 to D-025) as recorded below.

## Review log

- 2026-12-29, sixth owner feedback round (D-033). Changed: flyouts (launcher, notes) anchor under their widget and clamp to the monitor with an 8 DIP edge gap; island/pill window grows around pill and card with the pill staying centered; notifications unchanged; performance overlay is a compact content-sized card instead of a full-width panel. Re-checked: debug and release build with `/W4 /WX`, `ctest` in both presets (31 test cases), captures of the pill overlay, the pill notes flyout under Notes, and the bar notes flyout clamped at the left screen edge.

- 2026-12-29, fifth owner feedback round (D-032). Fixed: Notes label no longer changes while typing; card open/close animates again (zero-height closed card rect, show_notification held for the transition, closing card content kept); Apps slot closes the launcher on click. Re-checked: debug and release build with `/W4 /WX`, `ctest` in both presets (31 test cases), window captures of notes open/typing, notes→launcher switch and launcher close.

- 2026-12-29, self-review of this chat's changes (D-031). Fixed: island/pill edit mode clipping and no visible effect (widen pill, order by drag, `minWidth` resize, tidy+save, normal row honors order and width); `M`/`E` swallowed after clicking a component; card open/close pop at 50% and stale notification content; notes/launcher flyout left open when the component is disabled; caret touching placeholder in empty launcher and notes fields; dead `SurfaceInput` fields. Re-checked: debug and release build with `/W4 /WX`, `ctest` in both presets (31 test cases), pill edit mode capture shows all 11 slots with handles inside the window, smoke runs in all modes.

- 2026-12-29, fourth owner feedback round (D-030). Fixed: notes opens a flyout text field instead of inline typing; launcher and notes text fields show focus (caret + accent underline); all items are packed to content with equal 4 DIP gaps in every mode. Re-checked: debug and release build with `/W4 /WX`, `ctest` in both presets (30 test cases), window captures of pill row, notes flyout (typed text updates the row and card stays open), launcher with typed query and bar row.

- 2026-12-29, third owner feedback round (D-029). Rebuilt modes as one line: island and pill share one content-sized pill and differ only by reserved space (island reserves, pill floats); bar is the full-width line; notification/launcher card drops below the line in every mode; island panel, expanded island and detached activity shapes removed. Re-checked: debug and release build with `/W4 /WX`, `ctest` in both presets (30 test cases), window captures of pill and bar, work area for pill (full 1920x1200) and island (top 30 DIP reserved).

- 2026-12-29, second owner feedback round (D-028). Fixed: mouse-only components with no focus highlight or `Tab` cycle; solid bar with no radius; island/pill flush with the top and square top corners; tighter panel and bar spacing; slightly larger type defaults; battery inline line without progress bar. Also added default theme upgrade (version 2) and layout version 2 rewrite so the new defaults reach existing data folders. Re-checked: debug and release build with `/W4 /WX`, `ctest` in both presets (30 test cases), window captures of bar (no overlap, inline battery), island edit panel (flush top, square top corners, round bottom) and compact island (128x30 at y 0), and a data folder with an old theme file was upgraded to version 2 on start.

- 2026-12-29, owner feedback on M2 look and keys. Fixed: three top styles (island, pill, bar) with app bar reservation for pill/bar; smaller type and tighter layout matching the reference mod; panel and bar default layouts re-fitted to content so items no longer overlap or leave large gaps; removed global development shortcuts (`1`/`2`/`3`, `C`, `F`, `K`, `O`, `P`), kept `M` and `E`; edit corner handles hidden outside edit mode. See D-027 and Recent changes. Re-checked: debug and release build with `/W4 /WX`, `ctest` in both presets (30 test cases), release smoke runs in island, pill and bar, work area reservation checked for pill, window captures of bar, pill expanded activity, island panel and compact island.

- 2026-12-29, M2 review (fresh reviewer agent, no implementation context; uncommitted M2 working tree). Findings and fixes:
  1. Basic launcher had no apps and typing triggered app shortcuts: `rebuild_launcher_actions` only collected actions of layout slots, and `default_layout` has no launcher slot; `on_key` fell through to app shortcuts while the launcher was open. Fixed: collect the launcher component's Start Menu apps first, then actions of all enabled components; while the launcher is open all other keys return and reach the query through WM_CHAR. Added `Tests/unit/components/test_launcher.cpp` (Start Menu scan + run actions, layout helper zone actions).
  2. Layout helper no-op from the UI because our own surface is foreground when actions run. Fixed: `LayoutComponent` installs `SetWinEventHook(EVENT_SYSTEM_FOREGROUND)` and remembers the last non-self, non-shell foreground window; `stop()` removes the hook.
  3. Main surface and notification radii were hard-coded in `compute_surface`. Fixed: `SurfaceInput` takes `island_radius`, `bar_radius`, `card_radius`, `panel_radius` from theme tokens; island notification uses the concentric radius (outer minus 12 DIP). Test added.
  4. Island mode had no component interaction and components were hidden outside edit mode. Fixed: clicking the island body toggles a component panel (same slot layout as edit mode); slots in the panel are clickable/focusable; Esc closes it; mode switch and entering edit mode close it.
  5. Edit mode could push slots out of the surface, grow the island edit height without limit, produce off-grid widths, and resized right-anchored slots the wrong way. Fixed: bounds clamping against the bar height or island main rect keeps slots on the grid; right-anchored resize moves the right edge and snaps x.
  6. Double swap-chain resize per animation frame (`SetWindowPos` -> `WM_SIZE` plus explicit `configure_surface`). Fixed: `Window::configure_surface` returns early when size and dpi are unchanged.
  7. Sysmon showed 0 % for GPU/disk when PDH counters were unavailable. Fixed: GPU/disk availability flags; snapshot shows `n/a` when a counter is missing.
  8. Dead code and duplication: weather fetched and cached unused daily high/low (removed from request, cache and state); `TimersComponent::finished_` removed; `Component::secondary()` now wired to `Shift+Enter`; UTF-8 conversion moved to `island::core` (`text.hpp/.cpp`); repeated compact-height threshold replaced by `is_compact(rect)`; `Tools/format.sh` covers the new folders.
  Deferred design notes (not blockers): `Src/app/main.cpp` is still large and owns component registry, surface painting and edit dragging; the Core Audio listener in `volume` duplicates some platform endpoint code. Recorded in open questions.
  Checks after fixes: debug and release build with `/W4 /WX`; `ctest` passes in both presets (28 test cases); release smoke runs in island/bar, all glass modes, notification, overlay and timer activity exit 0 with no warnings or errors.

- 2026-12-29, liquid glass shader review (fresh reviewer agent, no implementation context; commits f88d8aa, e7bf861, f0ed1a1). Findings and fixes:
  1. Refraction vanished when `glassBlurRadius` was 0 and weakened with small blur radii, because the displacement cap followed the blur padding ring. Fixed: `liquid_glass_pad_px` adds a lens ring to the backdrop padding in `liquid` mode (`blur` and `off` padding unchanged); a glass mode switch clears the fresh-backdrop flag so the new ring is captured; D-025, Theming and research notes updated.
  2. Factory registration cached one raw `ID2D1Factory1*`, so a second factory or a reused address could skip or repeat registration. Fixed: check `ID2D1Factory1::GetRegisteredEffects` for the effect ID instead of caching a pointer.
  3. If the effect output image could not be read, `liquid_image_` stayed null and every frame fell back to blur without the one-time warning. Fixed: read the output with `ID2D1Effect::GetOutput` and fail through `fail_liquid_shader` if it is null.
  4. The effect input margin used a fixed 1.15 factor instead of the dispersion constant. Fixed: margin = max displacement x (1 + dispersion).
  5. The effect uploaded constants on every prepare while docs said the blob is only re-uploaded on input changes. Fixed: a dirty flag uploads only when the constants changed; wording corrected in Architecture and D-025.
  6. Cleanup: removed unused `liquid_registration_attempted_`, dead cbuffer fields, duplicate include and `<vector>`; moved the `Constants` blob setter; reused the lens falloff; fixed the radius-0 shader SDF and wrong error text.
  Checks: debug and release build pass with `/W4 /WX`; `ctest` passes in both presets; release app runs `liquid`, `blur` and `off` with overlay (exit 0, no warnings); forced failure logs one warning and falls back. Not re-viewed: visuals of zero-blur case, 100 % DPI, WARP, oldest iGPU.
- 2026-12-29, glass backdrop review (fresh reviewer agent, no implementation context; commits 9985e92, a426318, 27f986a). Findings and fixes: 1 ms timer resolution for 30 FPS glass checks; capture retry on slow tick; exclusion restored when capture fails; double capture removed; theme blur radius change resets backdrop; `expand_screen_capture` row copy with test; stale docs updated.
- 2026-12-28, M1 review (fresh reviewer agent, no implementation context). Findings and fixes: docs/VERSION for M1; `titleWeight` token; CLI overrides only at startup; DPI change clears backdrop; `PerfOverlay` single owner; dead includes/dependency removed; single animation owner; release steps done after fixes.
- 2026-12-28, M0 review (fresh reviewer agent, no implementation context). Findings and fixes: generic reference wording; M0 ticks after fixes; "Control Panel flyout" full name; Architecture glass wording; research heading; launcher monitor placement; overlay toggle location; lifecycle section; `launcher.json` ownership; draft numbers marked.
