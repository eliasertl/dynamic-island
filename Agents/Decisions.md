# Decisions

Decision log for dynamic-island. New entries are appended. A changed decision gets a new entry that supersedes the old one; the old entry keeps its text and gets status "superseded".

Format: id, date (YYYY-MM-DD), status, decision, why.

## D-001 Stack

- Date: 2026-12-28
- Status: accepted
- Decision: C++20, MSVC v143 (19.40+), CMake 3.28+ with `CMakePresets.json`, Ninja Multi-Config, vcpkg manifest mode, `/W4 /WX`, `/permissive-`. UI uses our own retained toolkit `island_ui` on Direct2D 1.3 + DirectWrite + WIC + DirectComposition. No XAML, no WinUI, no WebView2.
- Why: full control over squircle shapes, glass effects and frame timing; no large web or XAML runtime in memory or on the GPU; one code path for every surface, including the Settings window and the dock.

## D-002 Two-process model

- Date: 2026-12-28
- Status: accepted
- Decision: `dynamic-island.exe` owns all UI and features. `island-hook.dll` runs inside `explorer.exe` of the same user with no admin rights, hides the taskbar, draws the dock and keeps tray icons. The app injects the hook, talks to it over a named pipe and shared memory, and runs a watchdog. The hook must not depend on `island_ui` or feature libs.
- Why: the dock must live in Explorer to replace the taskbar and keep tray icons. Separating it keeps Explorer crashes away from the app and lets the watchdog restore the taskbar.

## D-003 Platform floor

- Date: 2026-12-28
- Status: accepted
- Decision: Windows 11 22H2+ (build 22621+) only, Windows SDK 10.0.26100 or newer.
- Why: the WinRT APIs we need (notifications, media sessions, focus) and the DComp/D2D features exist only on this floor, and it keeps the supported matrix small.

## D-004 Notifications

- Date: 2026-12-28
- Status: accepted
- Decision: Replace Windows toasts. Read them with `UserNotificationListener` (sparse MSIX identity, one-time consent), turn off native banners per app, clear the Windows copy at once, hide the Windows notification center by policy. Own API (CLI, local HTTP, plugins) and per-app adapters cover apps that do not use Windows toasts. With the app off, toasts stay in Windows history. The app never falls back to Windows toast banners for its own notifications.
- Why: a notification UI inside the island or bar is the core product. A silent fallback to native banners would look broken and break the design.

## D-005 Dual widget/extension paths

- Date: 2026-12-28
- Status: accepted
- Decision: Extensions use a JSON manifest with optional sandboxed Lua 5.4, or a native DLL with a versioned C ABI (plain C types only). Both paths get the same data sources, actions and permissions.
- Why: Lua keeps simple extensions safe and easy; the C ABI lets serious integrations reach real APIs. One manifest and one permission model keep the user experience the same.

## D-006 Components vs extensions

- Date: 2026-12-28
- Status: accepted
- Decision: Built-in features that ship with the app are components. Installable add-ons are extensions. Built-ins are never called extensions.
- Why: the two have different trust, install and update rules; the names must match that difference.

## D-007 Control Panel flyout and Settings window

- Date: 2026-12-28
- Status: accepted; amended by D-053
- Decision: The Control Panel flyout opens from the island or bar and holds quick toggles and rearrangeable widgets. The Settings window is a separate window with seven panes (Components, Accounts, Shortcuts, Appearance, Extensions, Updates, About). `Control Panel flyout` is the only flyout and is always called by that full name.
- Why: quick controls and configuration are different tasks with different frequency, size and state.

## D-008 Launcher and Windows key

- Date: 2026-12-28
- Status: accepted
- Decision: A tap of the Windows key opens the launcher. Win+key combinations still go to Windows. The trigger key or combo can be rebound. Every component can expose actions; an app shows up to 10 shortcuts and up to 4 quick actions.
- Why: the Windows key is the most natural launcher key, and users need Win+key shortcuts to keep working.

## D-009 Glass modes

- Date: 2026-12-28
- Status: accepted
- Decision: One glass mode setting with three values: `off` (flat fill, no blur, no refraction), `blur` (basic frosted blur plus tint), `liquid` (blur, refraction and edge highlights; `regular` and `clear` variants). Glass sits only on the functional layer. `off` is always available and uses no GPU effect.
- Why: one switch is easy to understand; `off` is the fallback for weak GPUs and for users who want less GPU load.

## D-010 Performance budget

- Date: 2026-12-28
- Status: accepted
- Decision: 60 FPS minimum for every animation on integrated graphics. Idle bar mode: CPU < 0.5 %, RAM < 150 MB, GPU < 2 %. Hidden or idle island: no redraws, GPU < 1 %. Glass `off` while animating: GPU < 1 %. The numbers are binding and live in `Docs/Performance.md`.
- Why: the app sits on the desktop all day; it must be invisible in resource use.

## D-011 License

- Date: 2026-12-28
- Status: accepted
- Decision: MIT license, copyright "dynamic-island contributors".
- Why: permissive, simple and standard for a community tool.

## D-012 Versioning and release policy

- Date: 2026-12-28
- Status: superseded by D-023 (release confirmation); other parts remain
- Decision: SemVer in the root `VERSION` file, changed in the same commit as the milestone finish. Fixed milestone versions: M0 0.1.0, M1 0.1.1, M2 0.1.2, M3 0.1.3, M4 0.1.4, M5 0.2.0, M6 0.3.0, M7 0.4.0, M8 0.5.0. Release only for a finished milestone (never M0, never bug fixes): tag `vX.Y.Z`, push, GitHub release with the artifact and 2 to 4 short notes lines. Bug fixes are commits only. Artifact before M8: `dynamic-island-<version>-win-x64.zip`. From M8: `dynamic-island-Setup-<version>.exe`; the portable zip is manual only.
- Why: one clear version per milestone makes reports and update checks unambiguous.

## D-013 Updates through GitHub releases

- Date: 2026-12-28
- Status: accepted (the startup and daily check timing is amended by D-042: checks are manual only)
- Decision: The Update button in Settings reads the latest GitHub release of `eliasertl/dynamic-island` over WinHTTP. It offers an update only when the release has `dynamic-island-Setup-<version>.exe`; otherwise it shows the notes and says that no installer is available. Checks run on demand (amended by D-042: manual only, only on the `Check for updates` click; no startup or daily check). Nothing installs silently.
- Why: GitHub releases are the only distribution channel; no separate update server is needed. A clear no-installer message prevents broken downloads.

## D-014 No CI

- Date: 2026-12-28
- Status: accepted
- Decision: No GitHub Actions and no hosted CI. Builds, tests and releases run locally.
- Why: the project is Windows-only with a Win32/Explorer hook that needs a real interactive desktop; hosted runners cannot run it. Local runs are the source of truth.

## D-015 Squircles and the desktop grid

- Date: 2026-12-28
- Status: accepted
- Decision: Every rounded shape in our surfaces is a squircle (superellipse, continuous curvature); true circles only for dots and radial gauges. Inner radii are concentric (inner = outer - padding). Spacing uses the harmonic scale 4, 8, 12, 16, 24, 32 px at 100 %. Desktop widgets read the live Explorer desktop shortcut grid and snap cell for cell; Control Panel and other widget grids use the same cell size and gaps.
- Why: one geometric language makes the surfaces look like one product and lets desktop widgets line up with the real desktop.

## D-016 Component milestone and default assignment

- Date: 2026-12-28
- Status: accepted
- Decision: Built-in components are split across milestones as listed in `Docs/Components.md`. Now playing and output switcher, clipboard history, transfers, quick toggles, sensors, shelf, OBS, VLC, Calendar, Inbox, RSS and To-do are built in M7; tray in M5; Focus/DND in M6; launcher basic in M2 and full in M3. Components that need an account or a third-party app start off until configured.
- Why: the roadmap groups components by their shared infrastructure (dock, notifications, online accounts). This fills the gap between the roadmap's short lists and the full component list without adding features.

## D-017 Documentation layout

- Date: 2026-12-28
- Status: accepted
- Decision: The 15 `Docs/` files are the binding product and engineering documentation; `Agents/` holds roadmap, memory, decisions and research. Research notes use the structure What we know / What to verify / Constraints / Sources. The inspiration link lives only in `AGENTS.local.md` and is never in a tracked file.
- Why: a future session must find the product rules in one place without depending on local notes.

## D-018 External MSIX identity before the installer

- Date: 2026-12-28
- Status: accepted
- Decision: The sparse MSIX identity for notifications (M6) is registered by a script in `Packaging/msix/` until the M8 installer registers it during setup. The uninstall path for this early registration is part of the same script.
- Why: M6 needs package identity before M8 exists, and the installer must take over cleanly later.

## D-019 M1 glass implementation

- Date: 2026-12-28
- Status: superseded by D-022
- Decision: `off` draws a flat theme fill with no GPU effect. `blur` draws a cached Direct2D Gaussian blur effect graph over a desktop snapshot of the surface rectangle (captured with GDI BitBlt before the window is shown) plus the theme tint. `liquid` adds a refraction displacement map built from the squircle distance field and an inner edge highlight. Effect objects and the displacement map are cached. If the snapshot is unavailable, `blur` and `liquid` fall back to a flat fill plus tint. Live per-frame backdrop capture is evaluated in M2.
- Why: it gives all three glass modes on a shaped squircle window with the allowed stack, keeps `off` free of GPU effects, and keeps the snapshot from blurring the surface itself. The live capture path (Windows Graphics Capture and self-exclusion) needs its own evaluation in M2.

## D-020 Build and test setup

- Date: 2026-12-28
- Status: accepted
- Decision: vcpkg manifest baseline `e456309491fd875487bf02b8a0dca76c1b1b00cc`. A triplet overlay `CMake/triplets/x64-windows-island.cmake` pins `VCPKG_PLATFORM_TOOLSET=v143`. Presets are `x64-debug` and `x64-release` (Ninja Multi-Config, `Debug;Release`) and share `build/vcpkg_installed`. The version header is generated from `VERSION` via `CMake/version_generated.hpp.in`; `Tools/bump-version.py` edits `VERSION` and the `version` field of `vcpkg.json`. C++/WinRT headers come from the Windows SDK. M1 builds `island_core`, `island_platform`, `island_ui`, `dynamic-island.exe`, `dynamic-island-cli.exe` and `island_tests`; other targets come with their milestones. Tests are one Catch2 v3 suite `island_tests` run through CTest.
- Why: dependency binaries must match the MSVC v143 toolchain, and one shared install folder keeps local configure fast. Versions stay in one file for the app.

## D-021 M1 defaults and test surface

- Date: 2026-12-28
- Status: accepted
- Decision: Default settings: mode `island`, glass mode `off`, theme `default`, autostart `true`, performance overlay `false`. The M1 test window is a top-centre transparent `island_ui` window that draws a squircle pill. Keys `1`, `2`, `3` switch glass mode, `Space` toggles the test animation, `O` toggles the performance overlay, `Esc` closes. `ISLAND_DATA_DIR` and `ISLAND_LOG_DIR` override the data and log folders for local runs. Local smoke flags: `--glass`, `--animate`, `--overlay`, `--no-autostart`, `--exit-after-ms`.
- Why: safe defaults meet the performance budget; the test window and flags make every M1 checklist item testable without user setup.

## D-024 Glass refresh rate while idle

- Date: 2026-12-29
- Status: accepted
- Decision: While glass mode is `blur` or `liquid`, a glass refresh timer checks the desktop capture every 33 ms (30 FPS or more). When a new desktop frame is available, the backdrop updates and the glass redraws. After 1 s without a new desktop frame, the check slows to every 2 s until a frame arrives. With glass `off` there is no timer and no redraw when idle. Island animations still render at 60 FPS, and the backdrop updates every frame while they run. This replaces the idle redraw rule of D-010 for the glass modes.
- Why: Desktop Duplication only delivers frames when the desktop changes, and the surface only redrew on other events, so the glass jumped every few seconds. The owner agreed to the 30 FPS minimum and the 2 s static fallback in the chat.

## D-022 Live glass backdrop and tint

- Date: 2026-12-29
- Status: accepted (displacement-map cache superseded by D-025)
- Decision: `blur` and `liquid` capture the desktop behind the surface live with DXGI Desktop Duplication on the device adapter's output. Each frame takes the next desktop frame (no wait), copies only the surface rectangle to a staging texture and updates the cached backdrop bitmap; a static desktop is primed once with a GDI BitBlt snapshot. The window is hidden from screen capture APIs with `WDA_EXCLUDEFROMCAPTURE` while glass is `blur` or `liquid`, so the capture never includes the surface itself; with glass `off` the window is capturable again and no capture runs. Displacement maps are cached per surface rectangle (pill and overlay panel each keep their own), so no map is rebuilt per frame. If capture, duplication or exclusion fails, glass falls back to a flat fill plus tint. The tint color is the theme tint token multiplied by the active color variant's surface color, and inner edge highlight alpha is lower, so dark mode glass stays dark instead of turning milky white. The glass strength slider in Settings > Appearance is planned for M4.
- Why: a static pre-show snapshot left the glass stale whenever content behind it changed, and per-frame GDI BitBlt on the UI thread broke the 60 FPS budget. Desktop Duplication copies only the small padded surface region on the render path and gives 60 FPS or more in `blur` and `liquid`. Known limit: while live capture is active, screenshots and screen recordings do not show the island; the window is capturable again when capture fails, and Windows Graphics Capture with a per-session display exclusion list (build 26100+) is the planned replacement in M2.

## D-023 Releases need user confirmation

- Date: 2026-12-29
- Status: accepted
- Decision: The agent never creates a release, tag or push on its own. It prepares the release (version bump, build, tests, artifact) and asks the user in the chat. Tag, push and GitHub release happen only after the user confirms.
- Why: the owner wants control over when a release is published.

## D-025 Shader-based liquid glass

- Date: 2026-12-29
- Status: accepted on `experimental/liquid-glass` (merge needs owner confirmation)
- Decision: `liquid` is drawn by a custom Direct2D effect (`LiquidGlassEffect`, `ID2D1EffectImpl` + `ID2D1DrawTransform`) that runs one HLSL `ps_4_0` pixel shader compiled at build time by `fxc` and embedded as bytecode in `island_ui`. Input 0 is the blurred padded backdrop. The shader bends the backdrop across the whole shape: the bend direction is radial in normalized shape coordinates (smooth over the whole shape) and the magnitude comes from the squircle distance field, strongest at the rim and falling linearly to zero at the center (displacement capped to the padded ring). It adds a small red/blue chromatic split, a saturation lift, the theme tint (`glassTint` x variant `surface`, alpha `glassStrength`), a directional rim highlight (`glassEdgeHighlight`, `glassEdgeWidth`) and a thin inner shadow. `glassRefraction` scales the lens displacement (capped to the padded ring); `glassBlurRadius` still sets the Gaussian blur. In `liquid` mode the backdrop padding ring also covers the widest refracted sample, so refraction works when `glassBlurRadius` is small or zero. The Direct2D DisplacementMap effect, the CPU displacement-map cache and the inner edge stroke are removed. If the effect or shader cannot be registered, created or set up, `liquid` falls back to the `blur` look (blur plus tint) and logs the reason once. The shader constant blob is cached and only sent when it changes; the effect updates the shader constant buffer only when the constants changed. Live capture, D-022 and D-024 are unchanged.
- Why: the displacement map was a texture offset with a hard band and read like a blurry rectangle. Lensing from the squircle SDF with a directional rim looks closer to Apple's Liquid Glass and costs about 2.5x less GPU than the old displacement path in local release measurements.

## D-026 M2 island/bar surfaces, edit system and base components

- Date: 2026-12-29
- Status: accepted
- Decision:
  - Targets: `island_shell` (`Src/shell/`: surface geometry, slot placement, notification card placement, surface layout animation) and `island_components` (`Src/components/<name>/`: the 11 M2 built-in components). The component interface lives in `Src/components/include/island/components/component.hpp`; components render themselves with theme tokens through `island_ui::Renderer` and expose a `Snapshot` (symbol, value, detail, compact, progress), live-activity state, `next_tick_ms()` and actions.
  - Layout: `layouts\island.json` and `layouts\bar.json` store slots in DIPs (`id`, `x`, `y`, `width`, `height`, optional `anchor: left|right`). Edit mode (`E`) moves slots and resizes them from the bottom-right corner, snapping to a 24 DIP cell + 4 DIP gap grid (harmonic steps). Slots stay inside the surface bounds (bar height 32 DIP, island main rect) and right-anchored slots resize from their right edge. Saving writes the file; the watcher hot-reloads it. Missing default components are added at their default slot; duplicate ids and wrong modes are rejected.
  - Surfaces: island mode is a top-centre pill (220x36 DIP compact) that expands to 440 DIP for activity (72 high), notification (88 high), component panel/edit panel (fits the layout, at least 196 high) or launcher (240 high). Clicking the island body toggles the component panel, so every component is visible and interactive in island mode too. Up to three live activities: one attached to the body, up to two detached 28 DIP shapes beside it. Bar mode is a full-width top bar 32 DIP high; notifications drop below the bar in a 360x64 DIP card at `center`, `left` or `right` per `barNotificationPosition`. The bar notification card grows to 220 DIP for the launcher. Corner radii come from the theme radius tokens (`radiusIsland`, `radiusBar`, `radiusCard`, `radiusPanel`); island content uses the concentric inner radius. Only the primary monitor is used in M2; per-monitor island/bar placement stays open.
  - Motion: surface size/shape changes animate between layouts with the theme `mediumMs` ease-out on the frame clock; Windows "show animations" off snaps. The animation timer stops at the target.
  - Data sources: media via SMTC (`Windows.Media.Control`, SDK C++/WinRT, event subscriptions), volume via Core Audio callbacks, brightness via `GetMonitorBrightness`, battery via `GetSystemPowerStatus`, sysmon via `GetSystemTimes`, `GlobalMemoryStatusEx`, PDH (`\GPU Engine(*)\Utilization Percentage`, `\PhysicalDisk(_Total)\% Disk Time`) and `GetIfTable2`, weather via Open-Meteo with public-IP location (no API key, cached in `cache\weather.json`, 30 min refresh, retry backoff), world clock via the C++20 time zone database, notes in `notes\notes.json`, layout helper via Win32 zone snapping, launcher basic via Start Menu shortcut scan.
  - Updates: the app runs one component timer at the earliest due time across enabled components plus notification expiry. Sysmon samples once per second while enabled and redraws only when shown values change; all other components are event-driven or tick at minute/30 s boundaries. Disabled components are stopped and unregistered.
  - Keys: `1`/`2`/`3` glass, `M` mode, `E` edit, `C` bar notification position, `F` sample notification (5 s), `K` basic launcher, `O` overlay, `Tab` focus next component, `Enter` activate focused component (`Shift+Enter` secondary), `P` media play/pause; with a component focused its keys apply (`Space`, digits, `r` for timers; typing for notes). While the launcher is open all character keys edit the query; app shortcuts are off. `Esc` closes the launcher, leaves edit mode, closes the island panel, clears focus, hides a notification, then quits. Clicking a component focuses it; non-notes components activate on click. The basic launcher lists the launcher component's Start Menu apps first, then actions of all enabled components. The layout helper remembers the last non-self foreground window through `SetWinEventHook(EVENT_SYSTEM_FOREGROUND)`, so its actions work while our surface is foreground.
  - Local flags: `--mode island|pill|bar`, `--notification`, `--edit` in addition to `--glass`, `--overlay`, `--no-autostart`, `--exit-after-ms`; `--animate` now starts the timer live activity.
- Why: both modes need the same squircle surfaces, an edit system that survives hot reload, and real component data before the launcher, flyout and dock milestones build on them. Using OS APIs and Open-Meteo adds no vcpkg dependency or secret. A single timer grouped by component deadlines keeps idle cost low without polling every component.

## D-027 Three top styles, compact metrics and fewer shortcuts

- Date: 2026-12-29
- Status: accepted (owner request after M2 review; supersedes the numbers and key list in D-026)
- Decision:
  - Modes: `island` (Dynamic Island pill at top centre over windows, reserves no space), `pill` (same compact pill that reserves its strip at the top edge so maximized windows stop below it, like the Mac Island & Dock mod's Fixed style) and `bar` (full-width top bar, 28 DIP high, reserves its strip). `island`, `pill` and `bar` each keep their own `layouts\<mode>.json`. `pill` and `bar` register a top app bar with `SHAppBarMessage` (`ABM_NEW`, `ABM_QUERYPOS`, `ABM_SETPOS`) on exit/mode change and remove it on stop or when switching to `island`.
  - Metrics (from the reference mod, see `AGENTS.local.md`): compact pill 120x30 DIP, 6 DIP from the top edge, radius token 16 (clamped to a full pill end on the 30 DIP pill); expanded island 440 DIP wide, activity 64 high, notification 76 high, panel/edit fits the slots (5 rows of 40 DIP, 248 high), launcher 220 high. Island content inset 8 DIP, concentric inner radius = outer radius minus the inset. Detached activity shapes 24 DIP with a 6 DIP gap. Bar: full width, 28 DIP high, flush with the top edge, radius token 0. Bar notification card 360x74 DIP below the bar with an 8 DIP gap and 12 DIP side margin.
  - Default layouts use content-fitted slot widths and 6 to 8 DIP gaps so bar items do not overlap or leave large empty gaps: island/pill panel two columns of 208 DIP at x 8 and x 212, rows 40 DIP high, 8 DIP gaps; bar slots 22 DIP high at y 3, left group from x 12 (clock, weather, media, notes), right group anchored to the right with 6 DIP gaps.
  - Typography defaults: body 12 DIP, caption 11 DIP, title 13 DIP (was 13/11/15). Compact chips use caption; two-line slots use body + caption. Icon size 14/15 DIP in an 18/20 DIP slot; horizontal padding 4 DIP; progress bar 2 DIP high.
  - Keys: global keys are `M` (cycle mode island -> pill -> bar), `E` (edit mode), `Tab` (focus next component), `Enter` (activate), `Shift+Enter` (secondary), `Esc` (close launcher/panel/edit/notification, then quit). Removed the development shortcuts `1`/`2`/`3` (glass), `C` (bar notification position), `F` (sample notification), `K` (launcher), `O` (overlay) and `P` (media play/pause). Media play/pause and the launcher run from clicking their components; the launcher panel opens from the launcher component in the panel. Component keys apply only while that component is focused (timers: `Space`, `1`/`2`/`3`, `r`; notes: typing).
- Why: the owner wants the three top styles of the reference mod (island, bar, pill that keeps its room), smaller type and tighter spacing, and no hidden keyboard shortcuts that duplicate normal clicks.

## D-028 Mouse-only components, top-flush shapes and inline battery

- Date: 2026-12-29
- Status: accepted (owner feedback on D-027)
- Decision:
  - Components are mouse only. No `Tab` focus cycle, no `Enter`/`Shift+Enter` keyboard activation and no focus highlight on slots (bar or panel). Clicking a component still sets internal focus so typing (notes) and component keys (timers) work, and `Esc` clears it. Global keys stay `M` and `E`.
  - Shapes: `bar` is a solid full-width strip with no corner radius (always 0, not a theme value). `island` and `pill` sit flush with the top edge (`kIslandTopMargin = 0`) and have square top corners with round bottom corners: the squircle is drawn one radius above the window top, so the window clips the top corners. Detached activity shapes follow the same rule. Pill's reserved strip is now the compact pill height (30 DIP).
  - Spacing: island/pill panel slots are two 210 DIP columns at x 8 and x 222 with 4 DIP gaps, rows 40 DIP high with 4 DIP gap (edit min height 232). Bar slots stay 22 DIP high at y 3, 4 DIP between slots; the slot widths fit content (clock 60, weather 46, media 160, notes 58; right group: timers 60, layout 64, volume 50, battery 128, sysmon 132, worldclock 84 DIP).
  - Typography defaults: body 13, caption 12, title 14 DIP (a little larger than D-027; caption went from 11 to 12).
  - Battery: no progress bar; one inline line with percent and remaining time or state (`61%  2h 09m left`) in bar and panel. Media still shows its progress bar when playing.
  - Theme upgrade: `Assets/themes/default.json` carries `"version": 2`; on start the seeded `themes/default.json` is replaced by the shipped default when it has no version or an older one, so updated defaults reach existing data folders. Layouts moved to version 2; a layout file that fails to load is rewritten with the new defaults.
- Why: the owner wants a cleaner top surface without keyboard focus states, a solid bar, a top-attached island, tighter element spacing, slightly larger text and a plain inline battery readout.

## D-029 All modes are one line; island and pill differ only by reserved space

- Date: 2026-12-29
- Status: accepted (owner feedback on D-027/D-028)
- Decision:
  - Every mode shows one line of components. Island and pill are the same content-sized pill (height 30 DIP, flush top, square top corners, round bottom corners) centered at the top. `bar` is the full-width solid strip across the top (height 28 DIP, no radius).
  - The only difference between the three modes is width/look and reserved space: `bar` is full width and reserves a 28 DIP strip; `island` is the pill and reserves a 30 DIP strip; `pill` is the same pill and reserves nothing (floats over windows). Island and bar register a top app bar; pill does not.
  - The island no longer expands, has no component panel and no detached activity shapes. Media and timers show their state inline in their slots. Removed `island_panel_open_`, the island panel click toggle, expanded/activity/panel island constants and `SurfaceLayout::expanded/detached`.
  - All three modes use the same `apps` (launcher) slot in the line, and all M2 components are in the line by default. Pill/island row: clock 60, weather 46, media 160, notes 58, Apps 58, timers 60, layout 64, volume 50, battery 128, sysmon 132, worldclock 84 DIP with 4 DIP gaps at x 8; row width 956 DIP including 8 DIP padding. Bar: same widths, left group from the left edge (clock, weather, media, notes, Apps), status group right-anchored. Layout version 3. (Corrected by D-030/D-031: normal display packs each item to its measured content width (about 896 DIP with all items); layout slot positions and widths describe the edit-mode row, and layout order plus optional `minWidth` drive the normal row.)
  - A notification or the launcher drops below the line as a 360 DIP card in every mode: below the bar at centre/left/right as chosen, centered under the pill otherwise; for the pill the window widens to fit the card and the pill and window stay centered, so the pill never expands into a second row.
- Why: the owner wants the reference mod's behavior: one line in all modes, with the modes differing only in the width and look of the line and in whether they reserve space above windows.

## D-030 Notes flyout, focused text fields and content-packed one-line row

- Date: 2026-12-29
- Status: accepted (owner feedback on D-029)
- Decision:
  - Notes does nothing inline. Clicking the `notes` slot opens a notes flyout card below the line (360x148 DIP, panel radius, same card slot as the launcher) with a focused text field: accent caret after the text, accent underline and placeholder `Type a note…` when empty. Clicking the slot again, clicking `Apps`, a notification or `Esc` closes it. Keys go to the notes component while the flyout is open; `Enter` adds a new line; the note is saved as you type and the row width updates.
  - All text inputs look focused: the launcher search field draws an accent caret after the query (or at the start when empty) and a 2 DIP accent underline. Text width comes from a new `Renderer::measure_text()` (DirectWrite layout metrics).
  - Normal display packs the one-line row to content: each enabled item's width is measured (padding 4, icon 18, text, padding 4, 1 DIP slack) and items are laid out with equal 4 DIP gaps, 8 DIP side padding. Pill width is the sum of item widths plus gaps and padding; bar left group packs from the left edge and the status group (timers, Layout, volume, battery, sysmon, worldclock) packs from the right edge with the same gap. `layouts\<mode>.json` slot positions apply to edit mode only (`E`); edit mode, the slot handle test and the slot-anchor helper still use the layout rects.
  - Rendering and click hit-testing share one helper (`App::row_slots`) so items and gaps match in every mode. The pill width is recomputed from the row when a component's compact text changes (for example media title, note preview, battery time).
- Why: the owner wants widgets to open a flyout instead of reacting inline, text inputs to look focused, and the spacing between items to be the same everywhere.

## D-031 Review fixes: coherent one-line edit mode, keys, cards and carets

- Date: 2026-12-29
- Status: accepted (review of D-027 to D-030)
- Decision:
  - Edit mode in island/pill widens the pill to fit the layout extent, so no slot is clipped. The line is edited as a single row: horizontal drag changes the slot order; the bottom-right handle changes the slot width, stored as an optional `minWidth` per layout slot; `y` and height stay on the line. On mouse up `arrange_layout_row()` sorts each anchor group by position, rewrites x with 8 DIP side padding and 4 DIP gaps, saves and refreshes. Normal display uses layout order and `max(content width, minWidth)`; layout files without `minWidth` behave as before. Layout schema stays version 3 (the field is optional).
  - `M` and `E` keep working after a component click: the focused component only captures other keys (timers keys go through `WM_CHAR`), and `M`/`E` clear focus first.
  - Cards (notification, launcher, notes) snap open and close instead of animating: the content behind `show_notification` changes at the same time, so the old 50% flip popped and showed stale notification text. Surface size changes without a card change still animate.
  - Disabling `notes` or `launcher` closes its open card (state cleared in `sync_components`). Empty text fields shift the placeholder right so the caret does not touch its first letter (launcher and notes).
  - Row packing constants (`kRowGap` 4, `kRowSidePad` 8, `kRowHeight` 22) live in `surface.hpp` and are used by `row_slots` and `row_content_width`; `SurfaceInput::edit_mode` and `bar_radius` dead fields removed; pill layout slot widths fit their content (volume 64, pill row extent 962 DIP; bar right group re-based).
  - Media stays a normal slot in the line (playing, paused, or `Media`); it no longer opens a live activity surface because one-line modes have none. Docs state this.
- Why: a self-review of this chat's changes found edit mode clipped and without visible effect, global keys swallowed after a click, a card animation pop, a flyout that stayed open after its component was disabled, and caret/placeholder overlap.

## D-032 Notes label, animated card open/close and Apps toggle

- Date: 2026-12-29
- Status: accepted (owner feedback on D-031)
- Decision:
  - The `notes` line slot always shows the label `Notes`. The note text is shown only in the flyout; typing no longer changes the label or the pill width.
  - Card open and close animate again (D-031 had made them snap to avoid the 50% pop). The fix for the pop is in the animation itself: a closed card layout keeps the card rect at its card position with zero height, `SurfaceAnimator` keeps `show_notification` true while either end of the transition has a card, and the app keeps the closing card's content (`closing_card_` in `App`) on screen while the card shrinks into the line. Content is only cleared when the animation ends. Switching between two open cards (notes ↔ launcher) still animates via the card height change.
  - The `Apps` slot toggles the launcher card: clicking it while open closes it (same as `Notes`), and `close_launcher` keeps the query until the close animation ends.
- Why: the owner wants the one-line `Notes` label to stay fixed, wants the flyout open and close animated (switching between notes and launcher already animated), and wants the launcher card to close by clicking its slot.

## D-033 Anchored flyout cards and compact performance overlay

- Date: 2026-12-29
- Status: accepted (owner feedback on D-032)
- Decision:
  - Flyout cards (launcher, notes) open centered under their own widget in the line: the `Apps` slot for the launcher, the `notes` slot for the notes flyout. `SurfaceInput` gets `use_anchor` and `anchor_x` (widget center in line-local DIPs); `App::card_anchor_x()` measures it from the packed row. Notifications keep the existing placement (bar position setting; centered under the pill).
  - The card is clamped to the monitor with an 8 DIP gap on each side (same as the gap between the line and the card): `anchored_card_left(anchor_monitor, monitor_width)` uses `clamp(anchor - 180, 8, monitor - 360 - 8)`. For island/pill the base coordinate is the pill left edge; the card anchor is converted through the pill's centered monitor position, then the window is widened to span pill and card plus the 8 DIP gaps, so the pill stays centered on the monitor and the card never clips the screen edge. Closed layouts keep the collapsed zero-height card rect at the same anchored position, so open/close grows out of / into the widget.
  - The performance overlay is a compact card under the line, sized to its two text lines plus 24 DIP padding (120 to 360 DIP, clamped to the window), placed at the line's left edge with an 8 DIP gap (bar: 8 DIP from the left) instead of a full-width glass panel.
- Why: the owner wants flyouts to appear under their widgets without clipping at screen edges, and wants the debug overlay to stop covering the screen from left to right.

## D-034 New cards open from their own position

- Date: 2026-12-29
- Status: accepted (owner feedback on D-033)
- Decision:
  - When a card opens from the fully closed state (no open card and no animation running), the open animation starts from `collapsed_card_start(target)`: the target layout with the card at zero height, same window, pill rect and card position. The card therefore grows straight down from under its widget instead of sliding in from the pill center or the previous card's place.
  - A card replacing another open card (notes <-> launcher, notification replacing a card) still animates from the current layout, as does a card opening while a close animation is running.
- Why: the owner wants the opening of a new flyout to start at its own position, not at the last flyout's position.

## D-035 Launcher M3: trigger, providers, ranking and actions

- Date: 2026-12-29
- Status: accepted (implements D-008; refines the M0 draft in `Docs/Launcher.md`)
- Decision:
  - Target: `island_launcher` in `Src/launcher/` owns the trigger model (`TriggerCombo`, `parse_trigger`/`format_trigger`), the low-level keyboard hook (`KeyTriggerHook`, `WH_KEYBOARD_LL` on its own thread), the tap state machine (`TapDetector`), the action registry, the search providers, ranking (`rank_entries`, `match_quality`, `scope_label`) and `LauncherHistory` (`launcher.json`). `Src/app/` owns the launcher card rendering, input and the background scan threads. `LauncherComponent` is only the `Apps` slot and exposes no app list any more.
  - Trigger: default is a tap of the Windows key alone within a 400 ms window. Any other key or modifier while the trigger is down marks a combination: Windows shortcuts pass through untouched and the hook never swallows them. Only the key-up of a pure Win tap is suppressed so the Start menu does not open on top of the launcher. Injected key events are ignored. The trigger is rebound with `launcherTrigger` in `settings.json` (modifiers `Ctrl`/`Alt`/`Shift`/`Win` plus a key, for example `Ctrl+Space`); a bare non-modifier key is rejected unless it is `F1`-`F24`, and an invalid value logs a warning and falls back to `Win`. Combo triggers are only observed, never suppressed. `Settings > Shortcuts` edits the value in M4.
  - Surface: the launcher stays the card below the line anchored under the `Apps` slot (D-033, D-034); no separate full-screen window and no desktop dim in M3. Opening from the tap handler attaches the app thread to the foreground thread before `SetForegroundWindow`/`SetFocus`, so typing goes to the search field. This replaces the M0 draft wording "full-screen overlay" for M3.
  - Search providers: apps (user and common Start Menu `.lnk` grouped by target into one main entry plus up to 10 shortcut entries, `App Paths` registry entries, packaged apps enumerated from `shell:AppsFolder` and launched via `IApplicationActivationManager` with a `shell:AppsFolder` fallback); files (Windows Recent folder up to 60, plus a background worker scan of Desktop, Documents and Downloads at depth 2 up to 300 files; no Windows Search index); settings (Windows `ms-settings:` pages; the app's own Settings panes join with the Settings window in M4); actions (the action registry rebuilt from all enabled components when the launcher opens and when components change). The app scan runs on a worker thread at startup and again when the launcher opens after 60 s, and posts its results to the UI; the file scan runs on a worker thread when the launcher opens and posts its result to the UI, so a slow provider never delays apps, settings or actions.
  - Ranking: exact > prefix > word-prefix > substring > fuzzy subsequence. A subtitle match counts only in the lowest (fuzzy) tier, so generic subtitles (`App`, `File`, `Settings`) never outrank title matches. Usage history breaks ties inside one quality step and never beats a better quality.
  - Actions: component actions gain optional `id` and `symbol` fields and are registered under `action:<owner>:<id>`; registry `RunFunction` returns bool and fills an error string, and a failed run shows the error in the launcher card. Each entry has up to 4 quick actions; each target has one main app entry plus up to 10 shortcut entries, enforced while entries are built and by `cap_entry`. Quick actions are commands such as `Open`, `Open file location`, `Run as administrator`; `Ctrl+Enter` runs the secondary action (`runas`). Selected-row quick actions appear as clickable chips.
  - UI: the scope label (`All`, `Apps`, `Files`, `Settings`, `Actions`, or a joined label) sits at the right of the search field; empty query shows recent searches (up to 8) with a clickable `Clear` that clears recent searches and usage (shown whenever history has entries); rows show type labels; errors draw at the bottom of the card. History saves to `%APPDATA%\dynamic-island\launcher.json` (version 1); entries are recorded only after an action succeeds. File entries use the resolved target path as id, so a file in Recent and in Desktop appears once.
  - Local smoke flags `--launcher` and `--launcher-query <text>` open the card (with a query) for checks.
- Why: the launcher is the main keyboard entry point. A separate `island_launcher` target keeps the trigger, search and action logic testable without UI, and keeps the component folder free of launcher infrastructure. The card below the line keeps the existing one-line surface design unchanged. Own recent-file plus bounded folder scan avoids a Windows Search index dependency and stays fast and permission-free.

## D-036 Launcher trigger never swallows keys

- Date: 2026-12-29
- Status: accepted (owner bug report after M3; supersedes the key-up suppression part of D-035)
- Decision:
  - The keyboard hook never swallows a key, including the key-up of a pure Win tap. Suppressing the Win key-up kept the Start menu closed, but Windows then kept the Win modifier held, so every next key became a Win+key shortcut (pressing `E` opened Explorer).
  - A Win tap now reaches Windows fully, so the modifier state is always correct. If the Start menu opens, the launcher window takes focus back: a 60 ms one-shot timer runs for up to 6 checks (about 360 ms) after the launcher opens and refocuses the launcher when the foreground window belongs to `StartMenuExperienceHost.exe`.
  - `TapDecision` loses the `suppress` field; the hook always calls the next hook.
- Why: the Windows keyboard state must stay correct after a tap. Dismissing the Start menu by focus keeps the tap working without breaking the next key press or Win+key shortcuts.

## D-037 Launcher Win trigger: swallow the tap, replay combinations

- Date: 2026-12-29
- Status: accepted (owner bug report after D-036; supersedes D-036)
- Decision:
  - For the Win-alone trigger the hook swallows the Win key-down (when no other modifier is held) and the key-up of a tap. Windows never sees the tap, so the Start menu does not open, the Win modifier never stays held, and the next key is a normal key.
  - When another key arrives while the swallowed Win is held, the hook swallows that key-down and replays the swallowed Win key-down together with that key in one ordered `SendInput` call (the hook ignores injected events). The real key-up and real Win key-up then pass through, so Windows sees a normal Win+key combination (verified with Win+E and Win+R).
  - Key repeat of the swallowed Win key-down is swallowed; holding Win longer than the tap window does not open the launcher. Win pressed while Ctrl/Alt/Shift is held passes through untouched. Combo triggers (for example `Ctrl+Space`) are only observed, never swallowed.
  - The Start menu focus-takeback timer from D-036 is removed: it could not take foreground from the Start/Search host (`SearchHost.exe`) on Windows 11 24H2.
- Why: Windows must not keep the Win modifier held, and the Start menu cannot be dismissed reliably from a background process. Owning the whole tap and replaying only real combinations keeps both the launcher trigger and Win+key shortcuts working.

## D-038 Window region passes clicks through outside drawn elements

- Date: 2026-12-30
- Status: accepted (owner bug report after M3 release)
- Decision:
  - The app window sets its Win32 window region (`App::update_hit_region`) to the union of the drawn elements: the line surface (`surface.main`), the open card (`surface.notification`, only while `show_notification` is true) and the performance overlay panel while `performance_overlay` is on. Mouse input outside these rectangles reaches the window below.
  - The region is rebuilt when the surface layout, its animation or the overlay panel size changes (surface refresh, animation frames, overlay tick) and is cached, so `SetWindowRgn` runs only when the rectangles change. When one rectangle covers the full window, the region is removed.
  - `HTTRANSPARENT` from `WM_NCHITTEST` was tried first and rejected: it only forwards to windows in the same thread, so a maximized window in another process still lost the click. A window region works across processes and changes nothing that is drawn, because the area outside the region is transparent.
- Why: the window is larger than the visible line (extra height for the performance overlay, the pill and card bounding box with a card open, the gaps around them), and it swallowed clicks there. The owner could not click the close button of a maximized window with the overlay on.

## D-039 Real app and file icons in the launcher

- Date: 2026-12-30
- Status: accepted (owner request)
- Decision:
  - `LauncherEntry` gains `icon_source`, a shell parsing name: the `.lnk` or `.exe` path for Win32 apps, `shell:AppsFolder\<AUMID>` for packaged apps and the file path (or Recent target) for files. Settings and component actions keep `symbol` only.
  - `island_launcher` (`icons.hpp`, `icons.cpp`) loads a 32x32 shell icon with `IShellItemImageFactory::GetImage(SIIGBF_ICONONLY)` and converts it to top-down premultiplied BGRA (`load_shell_icon`).
  - The app loads icons on a dedicated worker thread with a pending queue and posts `kMessageLauncherIcons`. The UI thread owns the icon cache keyed by `icon_source`; the renderer caches Direct2D bitmaps (`Renderer::draw_icon`). Rows draw the icon in the existing 16x16 DIP icon slot and fall back to the type glyph while loading or when loading fails. Icons for the top 40 results are requested when the list changes; drawn rows request theirs on demand.
- Why: the launcher showed only type glyphs for every app and file (known M3 limitation). Real shell icons make results recognizable, and worker loading keeps shell calls off the UI thread.

## D-040 Centered SOL-style launcher window

- Date: 2026-12-30
- Status: accepted (owner request, designed through the B.I.P. interview with the SOL screenshot as reference; replaces the launcher card, scope label and quick action chips of D-035)
- Decision:
  - Surface: the launcher is a separate topmost window, 820x500 DIP, wider than tall, centered on the monitor of the foreground window at open time (fallback: primary monitor; DPI of that monitor; clamped to the monitor). It replaces the card under the `Apps` slot in every mode; the line surface is unchanged and notes/notifications stay cards. The `Apps` slot, the Win trigger and `--launcher`/`--launcher-query` open it. The query starts empty. Esc, a click outside (focus loss), or a successful action closes it; closing returns focus to the previous window when it still exists.
  - Look: always the dark color variant with the theme panel radius as a squircle; the glass setting (off, blur, liquid) applies. The window is excluded from capture while blur/liquid is active and gets its own backdrop through the shared live capture (flat tint when exclusion or capture fails). The top 64 DIP is the search field: magnifier glyph left, query and caret, placeholder only when empty, thin separator below. No scope label and no accent underline.
  - List: 40 DIP rows with an 18x18 DIP icon slot (real shell icon or glyph fallback), title, optional muted subtitle and a muted type label (`App`, `File`, `Setting`, `Action`) at the right. The selected row gets a blue rounded highlight using the theme accent. No quick action chips. Empty query shows `Recent searches` with a clickable `Clear` (up to 8 rows); typing shows up to 9 visible result rows. Up/Down and the mouse wheel scroll the list; the selected row stays visible.
  - Footer: 36 DIP band at the bottom. Key hints at the right: `Select` `Enter`, `Secondary` `Ctrl+Enter`, `Close` `Esc`. A failed action shows its error on the left of the footer instead of closing the window.
  - Actions: Enter runs the selected result, Ctrl+Enter runs its secondary action, a click runs the row. Right-click on a result row with quick actions opens a small dark menu at the pointer with up to 4 quick actions; clicking one runs it and closes the launcher on success (error in the footer on failure). Esc closes the menu first, a second Esc closes the launcher; a click beside the menu closes it without running the row under it; typing closes the menu and edits the query.
  - Motion: about 200 ms fade plus a slight scale (0.94 to 1) around the center using the theme's medium motion (clamped 160 to 280 ms) with a quadratic ease-out; instant when system animations are off. The frame timer runs only during the open or close animation. Amended 2026-12-30 after owner feedback: the first version (120 ms, 0.965 to 1, ease-out cubic, short motion) looked like the window simply appeared.
  - Code: second `island::ui::Window` (`DynamicIslandLauncherWindow`) with its own renderer and composition surface. `Window` gains `right_click`, `mouse_wheel`, `focus_lost` (`WM_ACTIVATE` inactive) callbacks and `hide()`. `Renderer` gains `push_frame_effect`/`pop_frame_effect` (D2D transform and layer opacity). The launcher card is removed from the top surface (`SurfaceInput::launcher`, `kBarLauncherHeight`, `CardKind::Launcher`).
- Why: the owner wants an app launcher that looks and works like SOL: a centered dark window, wider than tall, with the search field on top and the result list below, instead of the 360x220 DIP card under the `Apps` slot.

## D-041 M4 Control Panel flyout, Settings window, widget runtime

- Date: 2026-12-30
- Status: accepted (owner answers in the M4 B.I.P. interview; implements D-007, D-005 and D-015 for M4)
- Decision:
  - Control Panel flyout: a new line slot component `controlpanel` (glyph E7E7, text `Control Panel`) sits in the default island, pill and bar layouts. Clicking it or pressing the default hotkey `Ctrl+Alt+C` (`RegisterHotKey`, stored as `flyoutTrigger`, rebindable in Settings > Shortcuts and validated with the launcher trigger parser; it needs a key plus modifiers) toggles the flyout. Esc (leaving rearrange mode first), a click outside (focus loss) or the toggle closes it. The flyout is its own topmost `island_ui` window like the launcher, anchored under the line slot, clamped to the monitor, with its own capture exclusion and live glass backdrop. The Settings tile opens the Settings window.
  - Grid: 4 columns, 7 default rows and an 8 DIP pad; cell size and gap come from the live desktop grid. Tiles are 1x1, 2x1, 2x2 or 4x1 (sliders). The default grid is full, so extension widget tiles add rows below row 7 up to 12 rows. The layout lives in `layouts\controlpanel.json` (version 1: id, col, row, w, h), saves on drag end, hot-reloads and falls back to defaults on bad files. The `Edit Controls` pill toggles rearrange mode (its label becomes `Done`); dragging snaps to cells, swaps equal-size tiles when the target fits and otherwise snaps to the nearest free spot. Default tiles: Wi-Fi (2x1), Media (2x2), Bluetooth, Airplane, Focus, Dark mode, Night light, Display slider (real brightness), Sound slider (real volume), utilities Snipping Tool, Calculator, Clock, Camera (real Windows apps) and Timers, Notes, Launcher, Settings (own features). Toggle tiles show symbol, title, value and a tinted on-state; Windows APIs that are not available show `Unavailable`.
  - Settings window: a separate resizable `island_ui` window (`WS_THICKFRAME`, edge resize), default 860x600 DIP centered on the primary monitor, hidden on close and Esc instead of quitting, title `Settings - <Pane>`, left pane list, opens on `lastPane`. Panes: Components (enable/disable each built-in plus component options and the notification consent status row), Shortcuts (launcher trigger and flyout hotkey text fields), Appearance (glass mode, glass strength slider = `glassStrength` 0..1 where -1 uses the theme token, theme picker, mode, bar notification position, Profiles, Export/Import, and a note that per-monitor placement arrives with M5), Extensions, Updates, About (version, MIT license, project link, safe mode status, performance overlay toggle). The Accounts pane stays hidden until M7.
  - Component options: clock `format` (24h/12h), weather `units` (c/f), sysmon `metrics` (comma list presets), worldclock `cities` (presets of up to three cities), timers `minutes` (default 5), stored in `settings.componentOptions` (`component -> key -> value`).
  - Profiles: `profiles\<name>\` holds snapshots of `settings.json`, `layouts\*.json` and `themes\*.json`. `default` is the live root files; switching snapshots the outgoing profile (including `default`) and restores the target; `activeProfile` is stored in `settings.json`. Create, rename, duplicate and delete work on snapshots; `default` and the active profile cannot be deleted. Export writes a stored (uncompressed) zip with settings, layouts, themes and the active profile snapshot; secrets and accounts are never included. Import validates versions first (`inspect_profile_zip`), asks for confirmation, then overwrites; the local active profile name is kept.
  - Widget runtime (`island_widgets`): manifest schema version 1, host API version 1 and native ABI version 1; a bad manifest names the file, field and problem. Lua sandbox: vcpkg resolves Lua 5.5.1 (not 5.4), guarded with `#if LUA_VERSION_NUM >= 505`; no `os`, `io`, `package`, `debug`, `load`, `dofile`, `loadfile` or coroutines; 16 MB memory cap; 10M instructions per call through a debug hook; a limit hit becomes a widget error state and 3 consecutive hits disable the widget. Native plugins are plain C ABI DLLs (`Sdk/cpp/island_extension.h`); an ABI mismatch is refused. Data sources (http, cli, file, api) run off the UI thread: HTTP 5 s connect and 10 s total (receive timeout 20 s in the update fetch), CLI runs only the declared program with no shell, 10 s timeout and a 64 KB output cap. Permissions are declared, shown on install/enable and revocable; revocations are stored in `settings.extensionPermissions` (only `false` entries; a missing entry means granted). In the app only `controlPanelWidget` extensions are loaded and shown as flyout tiles; the other types are listed in the manager but not run yet. Extensions live in `extensions\<id>\`, start off until enabled, and the samples stay in `Sdk/lua/clock-sample` and `Sdk/cpp/sample-extension` (never pre-installed).
  - Updates: manual only, see D-042.
- Why: the owner chose the Control Center reference model (grid cells, `Edit Controls`, sliders, utility row) on our own Windows data; a separate window keeps the one-line surface unchanged. Hidden Accounts avoids showing a pane that does nothing until M7. Recording the Lua version and limits keeps the sandbox contract testable.

## D-042 Manual-only update checks

- Date: 2026-12-30
- Status: accepted (owner decision during M4; amends D-013 and supersedes the startup and daily check wording there)
- Decision: The app never checks for updates on its own. There is no startup check and no daily or timer check. A check runs only when the user clicks `Check for updates` on Settings > Updates. The rest of D-013 stays: the latest GitHub release is read over WinHTTP, the notes are shown as minimal Markdown, `Update` appears only when the release has `dynamic-island-Setup-<version>.exe`, the installer downloads to `%LOCALAPPDATA%\dynamic-island\updates\`, is checked for size and is started only on the user's click; no asset shows `No installer is available for this release.`; errors are shown in the pane and do not block the window; nothing installs silently.
- Why: the owner does not want automatic update checks ("i dont want automatic updates, i want them to be manually-only"). Manual checks also avoid unrequested network traffic and the GitHub API rate limit.

## D-043 M4 UI redesign and Liquid Glass material model

- Date: 2026-12-30
- Status: accepted (owner prompt; supersedes the M4 checklist in `Agents/Roadmap.md` where they differ and amends D-025/D-041 for the surfaces it covers)
- Decision:
  - The owner's M4 redesign prompt sets the work order for M4: phase 1 Liquid Glass (material, glass lab, side-by-side comparison with Apple's references, owner approval gate), phase 2 Control Panel flyout restyle and full working tiles with Edit Controls, phase 3 Settings window (tabs across the top, live preview strip, polish), phase 4 menu bar editing (reorder, resize, show/hide, separators, icon-only per element, bar thickness/padding, element spacing/size, row alignment), phase 5 docs/tests/review. Phases 2-4 start only after the owner approves the Liquid Glass look. `.refs/` and `.scratch/` are local-only and git-ignored; reference images and comparison captures are never committed. The optional `.refs/mod-settings/` folder was not present; the owner prompt's description of the mod settings style is used.
  - Liquid Glass material: the bend is limited to a bevel band along the squircle rim tied to the corner radius (zero in the flat interior); the single custom effect gets a second input with the sharp backdrop so the bevel refracts visible detail and blends into the frosted center; the normal uses a smooth-max SDF inside corners; the rim is a soft bright line that wraps around the silhouette from top-left with a far-side inner edge and inner shadow; chromatic dispersion is tied to the local bend; saturation lift 1.16; size factor deepens bend/shadow on large shapes. `off` and `blur` are unchanged, the tint stays token-driven, the shader stays one build-time HLSL pass, and the performance budget in `Docs/Performance.md` is unchanged.
  - Glass lab: `--glass-lab` starts a separate local test window (three shapes through `Renderer::draw_squircle_glass` over wallpaper and photo backgrounds; keys `B`, `D`, `Esc`) outside normal startup and without the single-instance lock. Comparison images stay local in `.scratch/glass-lab/`.
- Why: the owner judged the M4 result unpolished and wants Apple-like Liquid Glass proven visually before the other surfaces are reworked; the previous whole-shape lens read as a frosted sheet and hid the bend in the blur.

## D-045 Control Panel macOS restyle, opaque Settings and blur-only bar

- Date: 2026-12-30
- Status: accepted (owner request via BIP interview; direct build; 7 settled answers); the Control Panel background, tile material, footer and edit-mode parts are superseded by D-046; the Control Panel icon and text metrics, corner radii, media and slider layout parts are superseded by D-047
- Decision:
  - Bar glass: in `liquid` mode the bar (bar mode only) renders with the existing Blur look: blurred backdrop plus tint, no liquid shader, no edge refraction and no bright rim. Island and pill keep `liquid`; the glass setting stays `liquid`; the bar preview follows the same rule. Implementation: `App::main_surface_glass_mode()`.
  - Control Panel flyout look: keep the 4-column unit grid, layout v2, all 14 tiles, Edit Controls, the gallery and the saved file. Replace the live desktop shortcut grid with fixed macOS Control Center metrics in DIPs: 72 DIP module cells, 8 DIP gaps, a 14 DIP inset, 340 DIP panel width; panel corner radius 32 DIP and module corner radius 18 DIP (concentric: 32 - 14 = 18); 1x1 tiles stay true circles. Sizes: 34 DIP icon chips with 17 DIP glyphs, 13 DIP semibold titles, 11 DIP values and round labels, a 23 DIP round-tile glyph, 12 DIP footer labels, 11 DIP gallery labels, 42 DIP media artwork, 30 DIP transport buttons, a 6 DIP slider track with a 14 DIP knob. Dark theme uses translucent white modules and the light theme translucent black modules; active (On) tiles use a white module, a soft blue icon chip and accent blue glyph, title and value (blue mixed toward black for contrast). Dark Mode keeps that active style and still writes `themeVariant`. The flyout always fits its content height with no scrollbar (default 14 tiles: 340 x 630 DIP at 100 %), clamped to the monitor with an 8 DIP edge gap. This supersedes the desktop-grid rule for the Control Panel flyout only; other widget grids keep the live desktop grid.
  - Settings button: the footer shows `Settings` next to `Edit Controls`; in edit mode the footer shows `Reset`, `Settings` and `Done`. `Settings` calls `ControlPanelHost::open_settings`, which closes the flyout and opens the Settings window.
  - Settings window: always opaque in Off, Blur and Liquid modes (solid theme surface inside a 1 DIP separator border, panel radius); the preview tray is a solid raised surface. The preview strip still draws the selected surface with the chosen glass mode (the bar preview uses plain blur in Liquid mode) over a synthetic wallpaper-like backdrop generated in the app (`App::ensure_settings_preview_backdrop`, regenerated when the window size, DPI or dark variant changes). The Settings window is no longer excluded from screen capture and does not use the desktop backdrop, so it stays visible in screenshots and recordings in every glass mode. The Appearance copy now says the window stays opaque. Fixed in `54c279c` after review.
  - Measurements note: web search and page retrieval were unavailable in this session, so the macOS values are estimates based on the theme's macOS-like tokens (#1C1C1E, #0A84FF, #007AFF, 13 pt body, 11 pt secondary) and known macOS Control Center proportions (about 340 pt panel width, 13 pt titles, 11 pt secondary text, large concentric corners). They are not values read from an Apple source and can be tuned in one place (`kControlPanelCell`, `kControlPanelGap`, `kControlPanelPad` in `control_panel.hpp`; module constants in `control_panel.cpp`).
  - Review follow-ups (`54c279c`): edit-mode remove and resize controls and the sound output chevron keep the 24 DIP minimum hit target; tall layouts clamp the flyout height to the monitor work area; dead `dpi_`/`set_dpi` state and the duplicate footer gap constant are removed; shared palette helpers cover the neutral module fill, border and active blue; edit-mode errors ellipsize in the footer and share the gallery header (with `Add tile` only when tiles are available).
- Why: the owner found the bar rim odd in Liquid Glass, the Control Panel flyout far too large with oversized icons and text, wanted a closer macOS Control Center look and a Settings button back, and wanted the Settings window opaque except for its preview.

## D-044 M4 UI redesign phases 2 to 4

- Date: 2026-12-30
- Status: accepted (owner approved the Liquid Glass look and said to build phases 2 to 4 from the prompt description; `.refs/mod-settings/` was not present)
- Decision:
  - Control Panel flyout (phase 2): 14-tile default layout in v2 of `layouts\controlpanel.json` (wifi 0,0 2x1; bluetooth 0,1 2x1; nearby 0,2 2x1; media 2,0 2x2; apps 2,2; layout 3,2; darkmode 0,3 2x1; focus 2,3 2x1; display 0,4 4x1; sound 0,5 4x1; notes 0,6; timers 1,6; calculator 2,6; worldclock 3,6). Tiles are translucent squircles with concentric radii inside the content layer; 1x1 tiles are true circles (exponent 2). Version 1 files migrate: `launcher` becomes `apps`, `clock` becomes `worldclock`, the dropped tiles (Airplane, Night light, Snipping Tool, Camera, Settings) are removed, new defaults fill the grid, mapped tiles move to their old cell when the canonical size fits and unknown extension tiles are kept. Shell helpers add/remove/resize/reset tiles and `control_tile_can_resize` allows 2x1 to 4x1 for the wide pills only. Full Edit Controls mode: accent outline wiggle, drag with the existing snap/swap/nearest-free rules, `-` removes to a gallery, gallery adds back, resize control on wide pills, `Reset to default`, `Done`; every change saves at once and calls `layout_changed` so the flyout window is laid out again. Tile actions: Wi-Fi radio plus SSID (WinRT `NetworkInformation`), Bluetooth radio, Nearby Sharing opens `ms-settings:nearbysharing` (setting read from `NearShareChannelUserAuthzPolicy`), Dark Mode toggles `themeVariant` between `light` and `dark` (app colour variant, Dark Mode tile reflects it), Focus uses the Windows focus session API, Media uses the media component (SMTC), Display and Sound use real brightness and volume (mute button added), Apps opens the launcher, Layout sends Win+Z after closing the flyout, Notes opens the notes card, Timers starts the timers component, Calculator opens `calc.exe`, World clock shows a notification with the world clock snapshot. The Sound chevron opens `ms-settings:sound` (Windows has no stable public output-device picker API); long-press details are not added.
  - Settings window (phase 3): tabs across the top in a scrolling strip in the order Components, Menu bar, Accounts, Shortcuts, Appearance, Extensions, Updates, About; title `Settings - <Pane>`; opens on `lastPane`. Live preview strip under the tabs draws the real surface (bar, island or pill) with the real renderer, components, tokens and glass, scaled to fit (`push_frame_effect`); a narrow bar preview scales the full row so left and right groups never overlap. Drag reorders elements (drop indicator, real surface updates at once), dragging out of the strip hides an element, chips under the strip and a click restore it, clicking selects and shows its options under the strip (icon only, hide, minimum width, move, remove for separators). Tab content uses titled sections, per-row descriptions, harmonic spacing, theme tokens and one accent; controls are toggles, sliders with readouts, segmented controls, colour swatches, text fields and buttons; changes apply and save at once; keyboard focus rings are visible. Settings `version` becomes 2 with `themeVariant` (`auto`/`light`/`dark`, default `auto`); version 1 migrates by defaults.
  - Menu bar editing (phase 4): layout `version` 4 adds `hidden`, `iconOnly` and `separator` per slot and `rowAlign` (left/center/right, default left), `barHeight` (20 to 56, default 28), `barPadding` (0 to 16, default 0), `rowGap` (0 to 24, default 4), `iconSize` (8 to 28, default 14) and `textSize` (0 to 24, 0 = theme). Versions 1 to 3 migrate with defaults equal to the old look. `barHeight` drives the bar surface and the reserved strip; `barPadding` adds space above and below the bar inside the window and to the reserved strip. The row uses the layout order for island, pill and the bar centre/right alignments; the bar left alignment keeps the split left/right anchor groups. Icon-only elements show only the glyph and keep a click target of at least 24 DIP; view style fields `iconSize`, `textSize` and `iconOnly` are honoured by `render_chip`. Edit mode now draws the packed row (not stale slot positions), shows a toolbar under the line, supports drag reorder with a drop indicator, resize (minimum width in 8 DIP steps, 24 to 240), Alt+Left/Right reorder, `H` hide, `I` icon-only, Delete for separators and `Esc`/`E` to leave; layout saves on release. Hot reload keeps the last good layout and logs errors.
- Why: the owner judged the M4 UI unpolished and asked for an Apple Control Center style Control Panel flyout, a tabbed Settings window with a live preview strip, and full menu bar editing for bar, island and pill.

## D-046 Blur-shadow Control Center, glass tiles, no direct edit

- Date: 2026-12-30
- Status: accepted (owner request via BIP interview: direct build; binding answers; supersedes the Control Panel flyout background, tile material, footer and edit-mode parts of D-045, and the direct edit-mode parts of D-044); the 2x2/4x1 corner radii and the chip, glyph, media and slider layout parts are superseded by D-047, which also fixes the blur-shadow mask sampling
- Decision:
  - Control Center background is a blur shadow, not a glass panel. `Renderer::draw_blur_shadow(rect, radius, exponent, feather, theme, dark, mode)` blurs the backdrop behind the flyout and masks it with two nested linear-gradient opacity layers (white alpha 0 to 1 to 1 to 0 over 12 DIP per axis), so it fades out on all four sides before and after the outermost tiles. No liquid lens, panel shape, tint or rim. Blur and Liquid use this; glass Off or a missing backdrop keeps the solid theme squircle panel.
  - Inactive tiles and the footer `Settings` button draw `draw_squircle_glass` with the current glass mode (Blur or Liquid); Off stays flat theme panel. On tiles stay solid white with blue ink; unavailable and error tiles stay flat. Hover and press add an ink overlay. Glass strength still applies through the effective theme.
  - Tile shapes: 1x1 stays a true circle (exponent 2); 2x1 pills become capsules with radius = height / 2 (exponent 2, two half circles on the sides); only 2x2 and 4x1 keep the 18 DIP rounded corners and theme exponent (`tile_radius`/`tile_exponent`/`tile_is_round`).
  - Direct edit mode is removed on all surfaces. Bar, island and pill no longer have a toolbar, drag, resize, `E` toggle or `--edit` flag (the flag is now an unknown argument); the edit settings and shortcut code are removed. Layout editing lives in Settings > Menu bar (preview drag, element list controls, Add separator, Reset layout). The Control Panel edit/rearrange mode is removed too: no `Edit Controls` pill, gallery or resize; the footer has a single centered `Settings` button; tile action errors show on a line below the footer and grow the window (`show_error()` + `host_.layout_changed`). `layouts\controlpanel.json` version 2 is still read at start (extension tiles join only a new default layout).
  - Bar preview drag to the right group fixed: `SettingsActions::preview_reorder(id, neighbor, place_after, pointer_fraction)`. For a left-aligned bar the dragged slot joins the right group when the pointer fraction is past 0.5, visual order is the left group in slot order plus the right group reversed, insertion is before or after the same-group neighbor (or the group edge), and slots are rebuilt from copies (left group visual order, right group stored rightmost-first), then normalized and saved. Element list arrows and the preview `<`/`>` buttons step in the same visual order; crossing the group boundary moves the element to that group.
  - Components pane fixed: `draw_option_row` returns `row_top`; `render_components` assigned that return to `ctx.y`, so every row and toggle overlapped. The call no longer assigns `ctx.y` and the toggle uses the advanced-y formula. Weather units display as `°C`/`°F` while storing `c`/`f`.
  - Settings audit fixes: scrolling-content hit rects are clamped to the visible band (scrolled-out controls cannot be clicked through tabs or preview), Tab focus scroll-into-view uses window coordinates, profile Delete asks for confirmation and switches an active profile to `default` before deleting, `Start with Windows` toggle added in About (`set_autostart`, skipped registry write under `--no-autostart`), selected hidden chip button reads `Show`, dead Control Panel edit helpers removed.
  - Audit follow-up (`d5b8e61`): right-to-left preview drag could write a left slot between right-anchored slots and skipped hidden slots. `preview_reorder` and `set_slot_order_step` now share `visual_order_slots` and `write_visual_order`, which rebuild the whole slot list from the displayed order (left group in visual order, right group stored rightmost first, hidden slots included). The blur-shadow gradient mask brushes are cached by fade fraction. Right-to-left drag verified live.
  - Audit result: every `settings.json` key is read and applied (mode, glassMode, theme, autostart, performanceOverlay, barNotificationPosition, triggers, components, componentOptions, extensions, extensionPermissions, lastPane, activeProfile, glassStrength, themeVariant); option choices are consumed by their components; trigger errors keep the old value and log only; profile delete is now usable.
- Why: the owner asked for a blur shadow that fades around the Control Center without a liquid background, liquid glass elements, capsule 2x1 tiles, working drag to the right side of the bar, fixed Components text, and a usable Settings window.


## D-047 Larger Control Center glyphs, reference tiles and media, blur-shadow fix

- Date: 2026-12-30
- Status: accepted (owner request with two Control Center reference images; direct build; on top of D-046; supersedes the Control Panel icon/metrics, corner radius, media and slider layout parts of D-045 and D-046)
- Decision:
  - Tile corners: 1x1 stays a true circle and 2x1 stays a capsule (radius = height / 2, exponent 2; both approved by the owner); the 2x2 Media tile uses 32 DIP corners and the 4x1 Display/Sound sliders use 28 DIP corners with the theme exponent. Other sizes keep 18 DIP.
  - Larger Control Center glyphs: 40 DIP 2x1 icon chips with 22 DIP glyphs, 1x1 round tiles show only a centered glyph (no label) at 0.46 x diameter, media transport prev/next use 19 DIP and play/pause 23 DIP, and slider end glyphs use 18 to 22 DIP.
  - 2x1 tiles match the reference: 40 DIP chip inset 6 DIP from the left, 5 DIP gap, 13 DIP semibold title and 11 DIP value; `Nearby Sharing` fits in full. 2x1 extension pills use the same layout.
  - Media tile matches the reference image: 32 DIP corners; 48 DIP cover artwork with a 14 DIP rounded squircle mask top-left (fallback accent note tile when there is no artwork); full track title (`snap.value`, no 18-character clamp) in 13 DIP semibold and muted artist in 11 DIP below the artwork; plain white glyph-only previous/play-pause/next row with 34 DIP hit boxes and 6 DIP gaps, no pill backgrounds. Track artwork comes from the SMTC thumbnail: `MediaComponent::artwork()` reads it with C++/WinRT (`OpenReadAsync` + `DataReader`), caches the bytes per title and artist, and publishes them as a shared byte buffer whose pointer is kept while the bytes match. The Control Panel decodes the bytes with WIC (cover crop to 128 px BGRA, alpha 255), caches the decoded pixels and draws them through `Renderer::draw_icon`, which now takes an optional squircle corner mask. `kMessageRedraw` refreshes the Control Panel media state while the flyout is open.
  - 4x1 sliders match the reference and show no percentage, `Muted` or `Unavailable` text: title (`Display`/`Sound`) top-left in 13 DIP semibold; track row 48 DIP from the tile top with a 6 DIP track and white fill and knob. Display has a dim sun (18 DIP) on the left and a bright sun (22 DIP) on the right. Sound has a plain speaker (20 DIP) on the left, a speaker-with-waves mute toggle (E767, muted E74F; 30 DIP hit box) and a round 32 DIP output button (devices glyph E772; opens `ms-settings:sound`) on the right. Sliders stay glass in Blur/Liquid even when the hardware reports no brightness value; Off stays flat neutral; hit rects and `slider_track_rect` follow the new layout.
  - Blur-shadow background fix: `Renderer::draw_blur_shadow` opacity-mask gradients were unit gradients with a scaled mask transform; Direct2D applied the mask transform in the inverse direction, sampling past the gradient end so the whole background panel was transparent. `ensure_blur_shadow_mask` now builds the gradient brushes over the actual rect span in layer coordinates and uses an identity mask transform. Raw swapchain frames now show a full-alpha blur-shadow panel with 12 DIP feathered edges and the blurred backdrop aligned across panel gaps and glass tiles; the stale/live mismatch that showed the desktop at two positions is gone.
  - Audit follow-up: `MediaComponent::media_state()` returns session flag, playing, title, artist and artwork in one locked read (replaces the separate `snapshot()`/`artwork()` calls and the `Nothing playing` text sentinel); a missing or late thumbnail is retried on the next media event instead of being skipped for the whole track; the artwork bitmap uses one fixed renderer cache key and `Renderer::evict_icon`; the Sound mute hit box starts past the widest knob position; the slider painter computes its own end-button rects; dead `percent_text` and a stale blur-shadow comment are removed.
- Why: the owner asked for larger Control Center icons, track artwork and a reference-matching media tile, reference corners on 2x2 and 4x1 tiles, 1x1 tiles with circle and glyph only, reference-matching 2x1 and 4x1 tiles, and reported that the Liquid Glass Control Center background flickered between positions.

## D-048 Control Center uniform tile radius, round glyph chips, 40 DIP 1x1 glyphs, Edit Controls back

- Date: 2026-12-30
- Status: accepted (owner request with five items, direct build; on top of D-047; supersedes the Control Panel tile corner, glyph chip, 1x1 glyph size and edit-mode parts of D-046 and D-047)
- Decision:
  - Uniform tile radius: one constant `kTileRadius = kControlPanelCell * 0.5` (36 DIP) is used by every tile and by the solid panel fallback (`kPanelRadius = kTileRadius`). `tile_radius(rect)` returns `min(kTileRadius, half the shorter side)`: a 1x1 tile becomes a full circle, a 2x1 pill keeps capsule ends, and 2x2 / 4x1 tiles get 36 DIP corners (the absolute radius is the same on every element; the 32 / 28 / 18 DIP per-size radii of D-047 are removed).
  - Round glyph background: the icon chip behind the glyph on 2x1 and 4x1 tiles is a true circle (squircle exponent 2) instead of a rounded square. This covers the toggle badge, the extension pill badge and the compact toggle badge, and the Sound output button on the 4x1 Sound tile.
  - 1x1 glyph size: the glyph on 1x1 round tiles is 40 DIP (`kChipSize`), the same size as the chip background of the 2x1 / 4x1 tiles (was 0.46 x diameter). The compact toggle badge is also 40 DIP.
  - Edit Controls restored for the Control Panel flyout only (bar, island and pill stay without direct edit, D-046): the footer shows `Settings` and `Edit Controls` (or `Reset`, `Settings` and `Done` in edit mode; edit mode is 104 DIP wide, reset 60 DIP, done 64 DIP). Edit mode draws an accent outline frame around every tile, 24 DIP `-` remove and `2x1` / `4x1` resize hit targets, drag to move with the existing snap/swap/free-slot rules (`move_control_tile`), a two-column `Add tile` gallery for tiles that are not on the grid (built-in and extension tiles, `add_control_tile`), `Reset`, `Delete` / `R` keys, and Esc or `Done` leaves edit mode. Every change saves `layouts\\controlpanel.json` and asks the host to relayout. `ControlPanel::reset_transient` leaves edit mode when the flyout hides. The 2x1 text area reserves 30 DIP on the right in edit mode so the resize button does not overlap the text.
  - Liquid Glass background: the Control Panel live backdrop was checked with raw swapchain frames against a static desktop, a moving high-contrast animated window and mouse hover. Frames are stable on a static desktop and update in lockstep with the glass tiles (blur-shadow stripe edges and tile stripe edges agree within 1 to 2 px in all 145 checked frames; no cleared or empty-backdrop frames). The live backdrop updates at about 20 to 22 frames per second with the 33 ms glass timer plus capture and paint time. No code change was made for this item; the D-047 mask fix is the last change to this path. Open question to the owner: when and where the flicker still shows.
- Why: the owner asked for the same absolute corner radius on every Control Center tile, round glyph chips on 2x1 / 4x1 tiles, 1x1 glyphs as large as those chips, the `Edit Controls` button back on the Control Center only, and a fix for a blurred background flicker in Liquid Glass.

## D-049 Control Center glyph sizes, glass active tiles, faster live glass refresh

- Date: 2026-12-30
- Status: accepted (owner request, direct build; on top of D-048; supersedes the glyph sizes of D-047/D-048 and the active-tile surface of D-045/D-046/D-048)
- Decision:
  - Glyph sizes: the glyph inside the 40 DIP round chip on 2x1 / 4x1 tiles is 28 DIP (`kChipGlyph`, was drawn at 40 DIP in D-048 and 22 DIP in D-047), so it sits a little inside its background. The centered glyph on 1x1 round tiles is 32 DIP (`kRoundGlyph`, was 40 DIP), a little inside the 72 DIP circle.
  - Active tiles (toggle pills such as Dark Mode and Focus, and extension pills with `on`): the tile keeps the same surface as an inactive tile (glass in Blur/Liquid, flat neutral in Off) and the text stays normal ink; only the glyph background turns white (`white(0.97)`) and the glyph itself uses the active blue. The solid white active module and the blue title/value are removed. Hover and pressed overlays on glass tiles follow the normal hover overlay.
  - Liquid Glass live backdrop: `kGlassFastTimerMs` is now 16 ms (was 33 ms) so the backdrop can follow a changing desktop at up to 60 FPS, and `open_control_panel` calls `update_glass_timer(true)` so a flyout opened after a static period starts with a live backdrop at once. Measured in the debug build with a 16 ms animated window behind the flyout: the Control Panel frame interval was about 30 ms (about 33 frames per second, was about 47 ms / 21 frames per second).
  - Flicker check: raw swapchain frames of the Control Panel in Liquid mode were checked against a static desktop, a mouse moving over the tiles, and a moving high-contrast animated window behind the flyout. On a static desktop frames are identical; with the animated window the blur-shadow stripe edges and the glass-tile stripe edges agree within 1 to 2 px in every checked frame, and no cleared or empty-backdrop frames occur. The dark frames seen in one early test came from the PowerShell stripe form itself being captured half-painted by desktop duplication, not from the app. No other flicker mechanism was found in this environment.
- Why: the owner said the Liquid Glass background still flickers, that the glyphs should be a little smaller than their background (and the 1x1 glyphs a little smaller too), and that active 2x1 / 4x1 tiles should stay glass with normal text and only a white glyph background with a blue glyph.

## D-050 Glass backdrop capture runs on its own thread with its own D3D11 device

- Date: 2026-12-30
- Status: accepted (owner request and theory: capture and upload on the UI thread can draw a frame with a half-updated backdrop; direct build; on top of D-049; audited once, audit findings fixed)
- Decision:
  - New `island::platform::DesktopCaptureWorker` (`Src/platform/.../screen_capture.*`): a capture thread with its own D3D11 device on the render adapter and its own DXGI Desktop Duplication of the monitor output. All capture, staging copy and readback run on that thread and never share the UI thread's D3D11 immediate context. The UI thread only uploads finished frames (`Renderer::set_backdrop`, one `CopyFromMemory` of the complete frame, before the paint).
  - Live path: the UI thread sets the rect list (`set_rects`), asks for a grab (`request`, non-blocking) and takes the newest finished batch (`take_latest`). A batch holds the frames for all visible windows from one desktop frame; `set_rects` drops frames for old rects, and a frame is applied only to windows whose capture rect still matches. Every window with the same rect gets the frame. So a painted frame always reads one complete captured snapshot, and the line, launcher and Control Panel stay in lockstep. The glass timer tick applies the batch that finished since the last tick and requests the next grab; the batch arrives one tick later. `update_backdrops_live` does not capture on the UI thread.
  - Prime path: prepare callbacks only prime a new or resized surface (`update_backdrop_for` when not primed). It calls `capture_sync`: the capture thread takes the next duplicated frame, or, when the desktop is static, a GDI snapshot of the rect (`capture_screen_rect` on the capture thread). The UI thread only waits for the result (up to 150 ms, typically a few ms) and uploads it. No capture code runs on the UI thread any more; the UI-thread GDI fallback in `update_backdrop_for` and in the tick tail is removed. Sync requests carry an id so a late result from a timed-out request is never taken for a newer one.
  - `active_` is set before `start()` wakes, so `update_glass_timer` right after `apply_capture_exclusion` always sees the live capture and picks the 16 ms timer. Access loss stops the capture thread; `active()` turns false and `apply_capture_exclusion` restarts the worker as before. `App::~App` stops the worker. The single-rect `DesktopCapture::capture_rect` and the unused batch geometry field are removed.
  - Verified with raw swapchain frame dumps (release build, 144 dpi, glass liquid, Control Panel open, analyzed off-tree; temporary dump code removed):
    - Moving test source (`anim_bands`, moving band pattern with a 25-frame cycle that logs every paint with its wall-clock time): 215 Control Panel frames, 99 with a decodable band edge. 0 frames where a glass tile disagreed with the blur-shadow row (same source frame in both), 0 backwards source steps. In the instrumented run, every rendered frame equalled the newest finished capture taken before it (median 10.5 ms from take to Present, max 45 ms), and the capture frame was taken ~10 ms after the previous tick.
    - Static desktop with a static striped window behind the flyout: the first Control Panel frame already shows the backdrop (worker-side GDI snapshot on a static desktop) and the shadow row keeps the stripe colors (red/blue range 340), 195 frames, no flat first frame.
    - Measured limit: the captured desktop image itself is about 250 ms behind a fast GDI source under the capture-excluded panel (same before this change; OS duplication path, not the thread split). The thread split removes capture and readback from the UI thread and makes each frame read one complete batch; it does not change that OS latency.
- Why: the owner said the Liquid Glass flicker is still there and asked to move the backdrop capture off the UI thread so every frame sees a complete backdrop, and to verify it with frame dumps.

## D-051 Control Panel flyout: glyph centering, instant toggles, open/close animation, hover and press feedback

- Date: 2026-12-31
- Status: accepted (owner B.I.P. interview: direct build in the repo; relaxes the "No motion on frequent actions" rule in `Docs/Design.md` for hover and press feedback on the Control Panel flyout)
- Decision:
  - Glyph padding: only the glyph inside the 40 DIP round glyph chips on 2x1 pills (Wi-Fi, Bluetooth, Nearby Sharing, Dark Mode, Focus and extension pills) is centered by its visible shape, so the gap left, right, top and bottom inside the chip is the same. `Renderer::draw_symbol_centered` measures the DirectWrite glyph outline bounds (ink bounds from `GetGlyphRunOutline(glyph_run->fontEmSize, ...)` through `InkBoundsCapture : IDWriteTextRenderer`, cached per glyph and size) and shifts the glyph by the difference to the box center. Chip size (40 DIP) and glyph size (28 DIP) do not change; 1x1 round tiles and other glyphs keep the plain centered draw.
  - Instant tiles: a toggle click shows the new state at once (Wi-Fi, Bluetooth, Focus; Dark Mode was already instant). Windows work runs on a persistent Control Panel worker thread: toggles go into an urgent queue ahead of normal refreshes, and atomic generation counters (`radio_seq_`, `focus_seq_`) drop stale refresh results. The slim accent progress bar stays at the bottom of the tile while the toggle is pending, then the tile takes the confirmed Windows state (with the SSID for Wi-Fi; Wi-Fi turned on shows `On` until the SSID arrives, and the worker re-reads the SSID a few times over about eight seconds after a toggle or refresh while Windows connects). On failure the tile flips back and the existing error line shows. Nearby Sharing (opening its settings page and reading its state) and Calculator also run on the worker thread, so no slow tile action blocks the UI; mute and the sliders use quick Core Audio calls directly.
  - Open and close: opening scales the whole flyout from 0.94 to 1.0 around the top center under the Control Panel slot and fades it in, for `clamp(theme.motion.medium_ms, 160, 280)` ms (200 ms default) with a quadratic ease-out. Closing fades out and shrinks toward the slot in 150 ms. A toggle during an animation reverses from the current on-screen value, and the duration is scaled by the remaining distance. Blur shadow, tiles and footer move as one through `Renderer::push_frame_effect` in Off, Blur and Liquid; the update and close flyout keeps its backdrop live while it animates. With Windows "show animations" off the flyout opens and closes instantly.
  - Hover and press (every clickable element of the flyout): hover fades in a highlight shade in about 150 ms with no movement; press scales the element to about 0.96 in about 100 ms and returns on release; the action fires on release, so pressing and dragging off cancels; the release return is a smooth ease-out without bounce. Values are exponential fades on the frame timer (hover tau 0.15/4 s, press-in tau 0.10/4 s, press-out tau 0.18/4 s, snap at 0.004), instant when system animations are off. Slider tiles do not shrink; the slider knob grows to about 1.1 while hovered or dragged. Inner buttons (media previous/play/next, Sound mute and output) keep the tile highlight and add a small highlight of their own; pressing scales only the button.
- Why: the owner asked for equal glyph padding inside the round glyph chips, no app freeze when a tile is clicked, an open and close animation for the Control Panel flyout, and hover and press feedback in the style of Apple's guidelines.

## D-052 Control Panel Liquid Glass flicker: sharp input sampled in its own texel space

- Date: 2026-12-31
- Status: accepted (owner bug report; direct build; normal `build/x64-debug` rebuilt and other liquid glass surfaces checked; committed on `main` after the owner confirmed the fix)
- Decision:
  - Root cause: `Src/ui/shaders/liquid_glass.hlsl` sampled input 1 (the sharp backdrop) with `coord` and `coord.zw` from `D2DGetInputCoordinate(0)` (the blurred effect input). Each Direct2D effect input has its own texel-space mapping and texel step, so the bevel, red and blue samples read the wrong region of the sharp backdrop and jumped between frames while the live backdrop updated. The owner reported it on the Control Panel.
  - Fix: the shader reads `sharp_coord = D2DGetInputCoordinate(1)` once and uses `sharp_coord.xy + offset * sharp_coord.zw` for all three input 1 samples (bent, red, blue). Input 0 keeps `D2DGetInputCoordinate(0)`.
  - Also fixed in `LiquidGlassEffect::MapOutputRectToInputRects`: the input margin is now `ceil(spread) + 2` pixels (was `ceil(spread / px_per_dip) + 2`). Direct2D transform rectangles and the shader's scene positions are in pixels, not DIPs; at 150 % DPI the old margin was 1.5 times too small for the rim displacement. At 100 % DPI the value is unchanged.
  - The renderer stays at the shared two-input effect and constants cache; no per-draw effects or renderer changes are needed.
  - Verified with raw Control Panel backbuffer frames (temporary read-only dump, removed afterward; frames matched by their numeric frame index, not file-name order) over a topmost 96 px random colored square grid, opening the flyout with a hotkey on a debug test build (`/W4 /WX`). Before: steady frames f8..f151 (144 frames, 143 transitions), 138 changed (mean absolute difference up to 14.07/255, 95th percentile up to 74). After: steady frames f12..f86 (75 frames, 74 transitions), 0 changed; float noise mean at most 3.1e-6/255, 95th percentile 0, at most 1/255 rounding on isolated pixels. Frames f4..f11 are the open animation and change by design (scale and fade). Composited steady frames (f8..f11 before, f12..f15 after) show the frosted glass aligned with the grid and the same output on consecutive frames. Blur mode was stable before the fix.
  - Follow-up (owner request): closed the owner's running instance (PID 60716), rebuilt the normal `build/x64-debug` target with the fix (`/W4 /WX` passes), and checked the other liquid glass surfaces at 144 dpi over the same random grid with a temporary read-only backbuffer dump (removed, then the target was rebuilt clean). Island line: one-line island window (1441 to 1467 x 45 px as content width changed) draws the frosted line over the grid with all items readable; of 129 same-size frame transitions, 123 show no glass change (max mean 0.012/255), 4 are sysmon text updates on the right, and 2 are small one-frame lower-edge changes after window resizes (220 px each, mean 0.66/255). App Launcher (1230x750 px): 193 of 193 plateau frame transitions identical (max difference 0). Settings window: opaque, one static frame, live preview strip draws the line in Liquid mode. Glass lab (visible window screen capture, 1200x900 px): tile, pill and panel show the frosted refraction and rims over the wallpaper. No warnings, errors or shader fallback in any log. Clean `--glass liquid` smoke runs for island, `--launcher` and `--settings` exit 0 with no warnings or errors.
- Why: the owner reported that only the Control Panel Liquid Glass background flickers and asked for a fix with a visual before/after check over a colored grid, without a commit until confirmation. Follow-up checked the other surfaces in the normal build. Still not checked: release build, the visible Control Panel on the real screen (excluded from screen capture, so it was checked through composited raw frames), other DPI values and the oldest iGPU.

## D-053 Quality of Life batch: Settings components pane, Wi-Fi / Bluetooth cards, battery icons, Sound output switcher, native Settings window and line feedback

- Date: 2026-12-31
- Status: accepted (owner B.I.P. interview and explicit start of build; direct build in the repo, uncommitted). Amends D-007 (Control Panel flyout and Settings window): the Settings window is a native standard window, the Menu bar pane keeps only preview and row settings, and a new Components pane holds per-component cards. Element cards (Wi-Fi, Bluetooth) are anchored panels under their line element and extend the flyout rule of D-046: one card at a time.
- Decision:
  - **Line:** the Control Panel slot default glyph is `E8A9` (View All). Battery uses the nine-step glyph sets `Battery1`–`Battery9` = E851–E859 (normal), `BatteryCharging1`–`BatteryCharging9` = E85B–E863 (charging only while Windows reports charging) and `BatterySaver1`–`BatterySaver9` = E864–E86C (Energy Saver); AC at 100 % shows `Full`. Power events update the battery at once (power-setting listener in the component). Value icons (battery levels empty/low/half/high/full/charging/ac, Sound, Media playing/paused/none, Weather states, Display low/medium/high, Wi-Fi, Bluetooth) carry a state in `Snapshot` and drive both the line glyph and the element cards. Line elements get a small hover highlight (about 150 ms fade, no movement) and press scale (about 0.94, eases back on release) driven by per-slot animated values in the app frame loop. Clock can be text-only through the generic `Icon / Text / Icon + text` setting.
  - **New components:** `wifi` (icon + SSID; `Wifi1`–`Wifi3` = E872/E873/E874, full `Wifi` = E701, off or disconnected `E871` dim) and `bluetooth` (icon only `E702`, dim when off or not connected), inserted before Control Panel in island, pill and bar, on by default. Layout files are version 5 (`textOnly` flag, `wifi`/`bluetooth` defaults with `iconOnly` for Bluetooth); older files migrate by inserting the two slots before `controlpanel` when it exists. `wifi` option `showSsid`, `bluetooth` option `showLabel`.
  - **Icon overrides:** `settings.json` version 3 adds `iconOverrides` (`component` -> `state` -> 4–5 hex digit codepoint). Overrides apply to the line and the Control Panel flyout through `ControlPanelHost::icon_override` and `ViewStyle::icon_overrides` (`render_chip::chip_symbol`). Settings > Components edits them with a searchable Segoe Fluent glyph picker (verified glyph table), a hex codepoint field, a preview and Reset.
  - **Wi-Fi / Bluetooth element cards:** anchored under the element, 320 DIP wide, one card at a time, glass in Blur/Liquid, header title left and radio toggle right, rows 32 DIP high + 2 DIP gap, scrolling list. Wi-Fi: signal glyph, name, lock, connected check mark; saved/open networks connect at once, a new secured network shows an inline password field and Connect button, wrong password shows the Windows error on the card, the current network offers Disconnect, the toggle switches the radio. Bluetooth: paired devices from WinRT; clicking an audio device connects or disconnects it through the undocumented `BluetoothSetServiceState` in `bthprops`, non-audio devices open `ms-settings:bluetooth`, `Add device` opens Bluetooth settings, the toggle switches the radio. Esc, a click outside, another element click or a toggle closes the card. Platform code: `Src/platform/win/src/wifi.cpp`, `bluetooth.cpp`, `audio_outputs.cpp` (IMMDevice enumeration and `IPolicyConfig::SetDefaultEndpoint` with a Vista fallback).
  - **Control Panel flyout:** Sound and Display 4x1 tiles keep title and slider; the left icon is the only icon on the left and shows state (Sound: mute `E74F`, low `E993`, medium `E994`, high `E767`; Display state alpha); the old right mute button and Display monitor icon are gone. Sound keeps its right output button (`E772`). Clicking it expands Sound in place to 4x4; the expanded state is temporary (not saved), toggled by the button, resets on flyout close and collapses on Esc. The list marks the current output, click sets the Windows default output, and falls back to `ms-settings:sound` when the API fails; it scrolls with the mouse wheel. The open/close animation scales around the Control Panel slot anchor instead of the window center (bug fix).
  - **Follow-up after owner testing:** element cards now show on click (the surface input overwrote the element card flag with "notes only", so the card state was open but the card was not drawn); the expanded Sound tile has no left glyph (title at the left edge, output button in the card header); the Sound transition is now an in-place morph instead of the blur/frost crossfade with scaling and a dark veil: the layout interpolates tile positions, the Sound tile grows downward from 4x1 to 4x4 with its squircle shape morphing from capsule to theme exponent, neighbours slide down, the footer moves with the panel, the window keeps the tall size until the collapse settles, and the content crossfades cleanly (slider with its left glyph fades out in the top 4x1 area, output list fades in, one output button slides to the header).
  - **Settings window:** native standard window (`WS_OVERLAPPEDWINDOW` frame and title bar, taskbar button and Alt+Tab, not always on top; content stays custom-drawn `island_ui`; follows light/dark through `DwmSetWindowAttribute`; resizable; title `Settings - <Pane>`). Menu bar pane keeps the read-only preview and row settings; the element list and preview editing are removed. Components pane has one card per component (title and enable toggle) with show/hide, order up/down, minimum width, `Icon / Text / Icon + text`, icon overrides per state and Reset component. Element settings apply to all three layouts together; layout order changes are written to island, pill and bar. Component options: Clock (format, showDate, showSeconds), Weather (units, showLocation, showFeelsLike, showCondition), Media (showArtist, progressBar, transport), Battery (percent, detail, lowThreshold 10/15/20/25/30 default 20), Sysmon (metrics, labels), Volume (showPercent, muteOnClick), World clock (cities, format, showDate), Timers (minutes, pomodoro), Notes (showLabel), Launcher (showLabel), Wi-Fi (showSsid), Bluetooth (showLabel). Layout section at the end: Add separator, separators with Remove, Reset layout.
  - **Tests / checks:** debug build with `/W4 /WX` passes; `ctest --preset x64-debug` passes; unit tests updated for settings version 3 (`iconOverrides`) and layout version 5 (`textOnly`, migrated `wifi`/`bluetooth`). Smoke runs with a temporary data directory (`--glass off --controlpanel`, then `--mode bar --settings`) exit cleanly with no warnings or errors and write version 5 layouts with `wifi`/`bluetooth` before `controlpanel` and `bluetooth` icon-only. Not verified live: hover/press animation feel, card clicks, real Wi-Fi connect / password / disconnect, real Bluetooth connect and radio toggles, glyph picker search, native Settings window visuals in light and dark.
- Why: owner Quality of Life requests.
