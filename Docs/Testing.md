# Testing

Status: implemented in M4

Tests run locally with `ctest`. There is no CI and no hosted test run.

## Commands

- Build, then run `ctest --preset x64-debug` or `ctest --preset x64-release`.
- The test executable is `island_tests` (Catch2 v3). CTest runs it as one suite.

## What we test

Write only tests that catch a real regression or guard core behaviour. Current tests:

- Config: valid settings, missing fields fall back to defaults, unknown version, bad JSON, invalid values, glass mode strings, bar notification position, component toggles, `launcherTrigger` parse/validate/save and the M4 fields `flyoutTrigger`, `componentOptions`, `extensions`, `extensionPermissions`, `lastPane`, `activeProfile` and `glassStrength` (`Tests/unit/core/test_config.cpp`).
- Profiles: name rules, snapshot/switch/create/rename/duplicate/delete round trip, protection of `default` and the active profile, export zip and inspect (no secrets or account files), import into another data folder keeping the local active profile, broken zip rejection (`Tests/unit/core/test_profiles.cpp`).
- Control Panel grid: default layout tiles and fit, swap and nearest-free-spot drag, extension tiles adding rows, cell/gap geometry and clamping, layout save/load and rejection of broken or overlapping files (`Tests/unit/shell/test_control_panel.cpp`).
- Widget runtime: manifest validation with file/field/problem errors, Lua sandbox (blocked libraries, memory cap, 10M instruction limit and disable after 3 hits, error state), native C ABI sample load/click and bad-ABI refusal, extension install from folder and zip, remove, bad manifest listing, release JSON parsing, SemVer compare, installer asset selection, Markdown blocks (`Tests/unit/widgets/test_manifest.cpp`, `test_lua.cpp`, `test_extensions.cpp`, `test_updates.cpp`).
- Platform quick settings and desktop grid: radio/Focus/Night light/Dark mode helpers build and the desktop grid returns a sane cell size and gap (`Tests/unit/platform/test_quick_settings.cpp`).
- Layout: default slots for both modes, file round trip, mode mismatch, partial layout merge, duplicate id rejection, edit move/resize snapping and clamping, right-anchor slots (`Tests/unit/core/test_layout.cpp`).
- Shell surfaces: island and pill as the same content-sized one-line pill, notification and notes cards below the pill, bar notification card at centre/left/right, theme radii, slot anchors, layout animation interpolation (`Tests/unit/shell/test_surface.cpp`).
- Components: timer live activity state, tick scheduling, stopwatch and pomodoro modes, key handling (`Tests/unit/components/test_timers.cpp`); layout helper exposes zone actions with icons (`Tests/unit/components/test_launcher.cpp`).
- Launcher trigger: trigger text parse/format round trip (including rejection of bare character keys and acceptance of bare function keys), a Win tap swallows its key-down and key-up and opens on key-up, Win+key swallows the combo key and replays Win with it while the Win key-up passes, Ctrl+Win passes through, long holds do not open, rebound combos require exact modifiers and rebinding resets state (`Tests/unit/launcher/test_trigger.cpp`).
- Launcher search: match quality order, ranking (quality before usage history, subtitle matches in the lowest tier), scope labels, action registry and owner clearing, history round trip/clear/caps, app grouping with 10-shortcut and 4-quick-action caps, file entries (shared id for Recent and scanned files) and folder scan depth/count limits, settings provider, App Provider scan (`Tests/unit/launcher/test_search.cpp`).
- Theme: shipped `Assets/themes/default.json` matches the built-in fallback, fixture tokens parse, missing token, spacing outside the harmonic scale, bad color, text below 11 px, harmonic membership (`Tests/unit/core/test_theme.cpp`).
- Version: `version()` matches the root `VERSION` file and is MAJOR.MINOR.PATCH (`Tests/unit/core/test_version.cpp`).
- Squircle and shapes: superellipse corners vs a circle, SDF sign, concentric radius, harmonic snapping (`Tests/unit/ui/test_shapes.cpp`).
- Grid: snapping to whole cells with gap (`Tests/unit/ui/test_layout.cpp`).
- Performance gate logic: an idle surface has no timer and no redraws, a content change draws one frame, the frame timer runs only while animating (`Tests/unit/ui/test_frame_scheduler.cpp`).

Planned with their systems: IPC protocol (M5), notification listener (M6), accounts (M7).

Do not add tests for trivial getters, simple wrappers or formatting helpers. Delete weak or duplicate tests freely.

## Layout

- `Tests/unit/` mirrors the target folder it tests.
- `Tests/integration/` holds tests that span targets (IPC between app and hook model, manifest load and run).
- `Tests/fixtures/` holds small fixture files: configs, manifests, theme JSON, sample payloads.

Catch2 v3 is the test framework. The test list lives in CTest.

## Performance gate

- `FrameScheduler` tests guard the rules that can be checked without a human: no timers when idle, no redraws when hidden or idle.
- The performance overlay (key `O` in the M1 test window, or `performanceOverlay` in `settings.json`) shows FPS, frame time, CPU, RAM and GPU use in a compact card under the line (sized to its text, at most 360 DIP wide), not a full-width panel.
- The full numbers in `Docs/Performance.md` are checked manually on the reference laptop before each release.
- A failing gate blocks the release until the cause is fixed or a new decision is recorded.

## Manual checklist

Run before a milestone release (the milestone's checklist in `Agents/Roadmap.md` is the minimum):

- The app starts, starts once, and registers autostart.
- Both modes and all three glass modes switch live; theme reloads without restart.
- The changed surfaces of the milestone work with real data.
- Idle budgets hold (CPU, RAM, GPU) and animations hold 60 FPS on integrated graphics.
- No error in the log at startup.

M2 controls: `M` cycles the mode island -> pill -> bar. Direct edit mode (`E`, drag, resize) is removed (D-046); layouts are edited in Settings > Menu bar. Every mode shows one line of components; clicking a component runs it (media play/pause, launcher toggle, layout snap, layout helper). Clicking `Notes` again closes its flyout card; the notes card animates open and closed and opens centered under its widget (clamped to the screen edges with an 8 DIP gap). The `Apps` slot toggles the separate centered launcher window. Components are mouse only: there is no `Tab` focus cycle and no focus highlight. `M` keeps working after a component click. Clicking the notes component opens a notes flyout with a focused text field; typing (and `Enter` for a new line) edits the note, `Esc` or clicking the slot again closes it. The Notes slot always shows the label `Notes`. The launcher search field is focused while the launcher is open. With the timers component clicked: `1` timer, `2` stopwatch, `3` pomodoro, `Space` start/pause, `r` reset. While the launcher window is open, typing filters the list, Up/Down select, Enter runs. `Esc` closes the launcher window (or its quick action menu first), leaves edit mode, clears focus, hides a notification, then quits. There are no global keys for glass mode, overlay, bar position or sample notifications; local flags (`--glass`, `--overlay`, `--notification`, `--mode island|pill|bar`, `--launcher`, `--launcher-query`) exist for smoke runs only.

M3 controls: tap the Windows key (press and release without another key) to toggle the launcher window; Win+E, Win+D and other Win+key combos still go to Windows. `launcherTrigger` in `settings.json` rebinds the trigger (for example `Ctrl+Space`) and hot-reloads; a bad value logs a warning and keeps `Win`. The launcher is a centered dark 820x500 DIP window with the search field at the top and the list below. While it is open: typing searches, `Up`/`Down` and the mouse wheel scroll, `Enter` runs the selected result, `Ctrl+Enter` runs its secondary action, a click runs a row, right-click opens the row's quick action menu, and `Esc` closes the menu first, then the window. A click outside the window closes it. With an empty query the recent searches show with a clickable `Clear`; `Clear` empties recent searches and usage. A failing action shows its error on the left of the footer. When a component is disabled its actions leave the launcher. Local flag `--launcher` (or `--launcher-query <text>`) opens the window for smoke runs.

M4 controls: clicking the `Control Panel` line slot or pressing `Ctrl+Alt+C` (Settings > Shortcuts, or `flyoutTrigger` in `settings.json`) toggles the Control Panel flyout. `Esc` or a click outside closes the flyout. Edit/rearrange mode is removed (D-046): the footer has one `Settings` button, errors show on a line below the footer, and `layouts\controlpanel.json` is read at start. The `Settings` tile opens the Settings window (resizable, hides on close/Esc, title `Settings - <Pane>`, opens on the last pane). Settings > Shortcuts rebinds the launcher trigger and the flyout hotkey (Enter confirms, Esc cancels; invalid input keeps the old value). Settings > Appearance changes glass mode and strength, theme, mode, bar notification position, profiles and export/import. Settings > Extensions installs a sample from `Sdk/lua/clock-sample` or `Sdk/cpp/sample-extension` (or a zip), enables it (the tile appears in the flyout), revokes a permission, and removes it. Settings > Updates: `Check for updates` runs a manual check only; with the current releases (portable zip only) the pane shows the notes and `No installer is available for this release.` Local flags `--controlpanel` and `--settings` open the flyout or the Settings window for smoke runs.

M4 live smoke run (2026-12-30, release build 0.1.4 on the real desktop, local flags `--no-autostart --mode island --glass off`, temp data directory): the flyout opened from `--controlpanel`, from a click on the `Control Panel` slot and from `Ctrl+Alt+C`, and the slot click closed the open flyout. The default 17 tiles rendered (Wi-Fi on, media title and controls, Bluetooth, Airplane, Focus, Dark mode, Night light, Display and Sound sliders, 8 utility tiles, `Edit Controls` pill). The `Settings` tile opened the Settings window; every pane (Components, Shortcuts, Appearance, Extensions, Updates, About) rendered with its controls, a sidebar click saved `lastPane`, and the X and Esc closed the window. Profiles: New `Work`, pill click switched, Rename to `WorkOffice`, Duplicate (`WorkOffice Copy`), Export wrote a zip through the Save dialog, Import read that zip through the Open dialog, asked for confirmation and overwrote settings, layouts and themes. Extension: `Sdk/lua/clock-sample` was installed by picking its `manifest.json`, enabled, and `Lua Clock` showed as a tile in the flyout. Updates: `Check for updates` reached GitHub and showed `You are on the latest version.`, `Latest release: v0.1.3 (2026-12-29)` and the notes. Shortcuts: an invalid flyout trigger kept `Ctrl+Alt+C` and logged `flyout trigger '...' rejected` (the pane shows no inline message). Not exercised live: flyout drag/rearrange and snap, permission chip revoke, extension Remove and zip install, the native sample, profile Delete, glass mode/strength/theme/mode/bar position changes from the pane, window resize, and the Update download button (no release has an installer asset yet).

Liquid glass look check (2026-12-30, `--glass liquid`, temporary local capture hook, not committed): the island line, the Control Panel flyout and the Settings window drew the dark frosted panel with the blurred desktop visible through it. The flyout structure matches the iOS Control Center reference (wide Wi-Fi tile, 2x2 media card, circular 1x1 toggles, sliders with end glyphs, utility tiles); the `Edit Controls` pill was removed later in D-046. Utility tiles are rounded squares with the label inside, not the reference's round icon-only tiles.

Glass lab (local visual check, D-043): `dynamic-island.exe --glass-lab` opens a separate test window outside normal startup (no single-instance lock, no autostart, no data changes). It draws three shapes through the real `Renderer::draw_squircle_glass` path with the `liquid` effect: an 88x88 DIP tile, a 160x44 DIP pill and a 360x420 DIP panel, over a vivid wallpaper or a photo. It looks for `wallpaper.jpg` and `photo.jpg` in `.scratch/glass-lab` (relative to the working directory, override with `ISLAND_GLASS_LAB_DIR`; procedural backgrounds are used when the files are missing). Keys: `B` toggles wallpaper/photo, `D` toggles the light/dark variant, `Esc` quits. Screenshots, crops and side-by-side comparison images with the Apple references are local only in `.scratch/glass-lab/` (round log in `rounds.md`, comparisons in `compare-tile.jpg`, `compare-tile-dark.jpg`, `compare-pill.jpg` and `compare-panel.jpg`); never commit them.

Glass checks: the shader is compiled at build time, so a build failure catches HLSL errors. With `--glass liquid`, the log must not contain `liquid glass shader unavailable`; if the effect or shader cannot be used, `liquid` logs that warning once and draws the `blur` look (blur plus tint).

## M4 UI redesign live checks (2026-12-30, debug build, glass off, temporary data folders)

- Control Panel flyout (default layout, 4 x 7 grid at the local 106 DIP desktop cell): 14 tiles render with real data (Wi-Fi `Mordor`, media title and artist with three controls, Bluetooth `Off`, Nearby Sharing `Off`, Dark Mode inverted white pill `On`, Focus `Off`, Display `Unavailable` on this desktop, Sound `Muted` with slider and mute button, round Apps/Layout/Notes/Timers/Calculator/World clock tiles; the `Edit Controls` pill was removed later in D-046). Tiles are soft translucent squircles; 1x1 tiles are true circles. Liquid glass look was checked in phase 1; the flyout window is excluded from screen capture while a live glass backdrop is active, so the flyout was captured with glass `off`.
- Settings window: title `Settings - Appearance`; tabs Components, Menu bar, Accounts, Shortcuts, Appearance (active), Extensions, Updates, About; live preview strip shows the real island row scaled to fit (all 11 elements with real values) over a translucent tray; Glass / Theme / Window sections with rows, segmented controls, slider readout and colour swatches. Menu bar pane (island mode): Row section explains that bar options apply in Bar mode only; Spacing and size rows (4/8/12/16, icon 12/16/20, text 11 to 14); Elements list with `-`, `Auto`, `+`, `Icon only`, `Hide`, up/down arrows. Bar mode: Row alignment Left/Centre/Right, Bar thickness 28 px, Top and bottom padding 0 px sliders; the preview strip scales the full bar row to fit with no overlap.
- Direct edit mode (`--edit`, `E`, toolbar, drag, resize) was removed in D-046; the checks above describe the old build. All layout editing is in Settings > Menu bar and the preview strip.
- Not yet exercised live: tile taps (radio toggles, Dark Mode tile, Focus, Nearby Sharing settings page, snap layouts, calculator, world clock notification, sliders), Settings preview drag/hide/restore, Menu bar row controls and keyboard focus rings, light theme variant, liquid glass on the reworked flyout and Settings window (excluded from capture), release build.

## D-046 live checks (2026-12-30, debug build, temp data folders)

- Control Panel (glass `off`, blur and liquid): blur shadow background in Blur/Liquid fades on all four sides with no panel or tint; glass tiles and rims; 1x1 circles, 2x1 capsules, 2x2/4x1 rounded corners; footer shows only `Settings`; Off keeps the solid theme panel. The blur/liquid flyout is capture-excluded, so those captures used a temporary local exclusion bypass (restored, not committed).
- Settings: Components pane rows/toggles aligned and readable (`Units: °C`); About shows `Start with Windows`; Appearance, Shortcuts, Extensions, Updates and Accounts panes render cleanly; weather option click cycles to `°F`, saves `componentOptions.weather.units = f` and updates the preview; autostart toggle saves `autostart: false` under `--no-autostart`; profile switch to `work` then Delete (confirm) switches back to `default` and removes the profile folder; `<`/`>` preview step on Clock moves it right of World clock in `bar.json` and in the preview; split-bar drag to the right group verified earlier, and right-to-left drag verified after the audit fix (`d5b8e61`): Clock dragged from the right group into the left group saved a canonical order (all left slots, then all right slots, no mixed raw order).
- Not re-verified live after D-046: release build, fresh capture-excluded glass flyout check (bypass restored), all tile taps and profile export/import (unchanged code).

## D-047 live checks (2026-12-30, debug build, temp data folders)

- Build and tests: debug build `/W4 /WX` and `ctest --preset x64-debug` pass after `bash Tools/format.sh`; the temporary QA backbuffer dump code in `Src/platform/win/src/gfx.cpp` was reverted and no QA code remains in `Src`.
- Blur-shadow fix: raw swapchain frames (temporary QA dump of the Control Center backbuffer) over an animated bright-stripe desktop show the full-alpha blur-shadow panel with 12 DIP feathered edges and the blurred backdrop aligned across panel gaps and glass tiles, moving together frame to frame; the Control Center background no longer drops to the live desktop in gaps. Verified in blur and liquid frames after the fix.
- Control Center layout (glass `off` and `liquid`, QA swapchain raw frames composited over gray): 40 DIP chips with 22 DIP glyphs; 1x1 tiles show only centered glyphs; 2x2 Media tile has 32 DIP corners and shows the real SMTC track artwork (cover-cropped, rounded corners), full title and muted artist, with plain glyph-only transport controls; 4x1 Display/Sound sliders have 28 DIP corners, title top-left, larger end glyphs, Sound mute glyph and round output button, with no percent, `Muted` or `Unavailable` text; `Nearby Sharing` fits in full. Earlier blur/liquid frames from the same build family show the same blur-shadow panel and glass tiles.
- Not verified live: hover, press and keyboard focus on the new layout; live track change while the flyout is open (code refreshes on `kMessageRedraw`); release build; all tile actions.
- Audit follow-up (no new visual capture): thumbnail retry when the first read is empty, one-lock `media_state()`, single artwork cache key with `evict_icon`, mute hit box moved clear of the knob at 100 % volume. Re-ran the debug build and `ctest --preset x64-debug`.

## Control Panel Liquid Glass flicker check (2026-12-31, debug builds, D-052)

- Method: a topmost random 96 px colored square grid window behind the flyout, opened with the hotkey trigger; temporary read-only raw backbuffer and capture dumps plus temp data/log folders, all removed afterward. Raw Control Panel frames (600x1035 capture rect: 510x945 window plus 45 px padding) composited over the grid screenshot; frames matched by their numeric frame index, not file-name order.
- Before (steady frames f8..f151, 144 frames, 143 transitions): 138 transitions changed (mean absolute difference up to 14.07/255, 95th percentile up to 74); the glass tiles cycled through different displaced grid patterns every frame. Blur mode was stable.
- After (steady frames f12..f86, 75 frames, 74 transitions): 0 transitions changed; float noise mean at most 3.1e-6/255, 95th percentile 0, at most 1/255 rounding on isolated pixels. Frames f4..f11 are the open animation and change by design (scale and fade). Composited steady frames (f8..f11 before, f12..f15 after) show the frosted glass aligned with the grid and the same output on consecutive frames. Local sheets: `.scratch/before-after.png`, `.scratch/before.png`, `.scratch/after.png` (not committed).
- Other liquid glass surfaces (normal `build/x64-debug` with the fix, 144 dpi, same random 96 px grid; temporary read-only backbuffer dump for the capture-excluded windows, removed and the target rebuilt clean afterwards): island line (one-line island window, 1441 to 1467 x 45 px as content width changed) draws the frosted line over the grid with all items readable; of 129 same-size frame transitions, 123 show no glass change (max mean 0.012/255), 4 are sysmon text updates on the right, 2 are small one-frame lower-edge changes after window resizes (220 px each, mean 0.66/255). App Launcher (1230x750 px): 193 of 193 plateau frame transitions identical (max difference 0). Settings window: opaque, one static frame; live preview strip draws the line in Liquid mode. Glass lab (visible window capture, 1200x900 px): tile, pill and panel show the frosted refraction and rims over the wallpaper. Logs have no warnings, errors or shader fallback. Local images: `.scratch/surfaces-after.png`, `surface-island.png`, `surface-launcher.png`, `surface-settings.png`, `glass-lab-after.png` (not committed).
- Final clean build: after the temporary dump was removed, `build/x64-debug` (`/W4 /WX`) built and `--glass liquid` smoke runs exited 0 with no warnings or errors (island, `--launcher`, `--settings`).
- Not checked: release build, the visible Control Panel on the real screen (excluded from screen capture; checked through composited raw frames), other DPI values, oldest Intel iGPU.

## Review agent

- After every large feature (a new surface, a new subsystem, or a set of related components) and after every finished milestone, start a fresh reviewer agent with no context of the implementation.
- The reviewer reads the repo and reports issues and bad design. It changes nothing.
- The working agent fixes the real findings, records them in `Agents/Memory.md` (and `Agents/Decisions.md` when a decision changes), then releases if the milestone is finished.
- A milestone is not released with an open finding.

## No CI

- No workflow files. `git ls-files` must never show `.github/workflows/`.
