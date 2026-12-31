# Roadmap

Milestones M0 to M8. This file is binding for scope, version and done criteria.

## How sessions work

- A session starts with `Implement Milestone Mx: <title>`. `<title>` is the text after the dash in the milestone heading below (for example `Implement Milestone M3: Launcher and Windows key`).
- The agent works only on that milestone unless the user says otherwise, and reads `AGENTS.md`, this file, `Agents/Memory.md` and `Agents/Decisions.md` first.
- A milestone is done only when every box in its checklist is ticked. Before a release, every box must pass and the reviewer agent must have no open findings.
- At the end of the session, update `Agents/Memory.md`, `Agents/Decisions.md` (if a decision changed) and the affected docs.

## Milestone overview

| Milestone | Version | Release |
| --- | --- | --- |
| M0 Repo basis and agent docs | 0.1.0 | no |
| M1 Core shell and renderer | 0.1.1 | yes |
| M2 Island and bar modes + base components | 0.1.2 | yes |
| M3 Launcher and Windows key | 0.1.3 | yes |
| M4 Flyout, Settings window, widget runtime | 0.1.4 | yes |
| M5 Dock | 0.2.0 | yes |
| M6 Notifications | 0.3.0 | yes |
| M7 Online components and accounts | 0.4.0 | yes |
| M8 Desktop widgets, polish, installer | 0.5.0 | yes |

---

## M0 Repo basis and agent docs

- Version: 0.1.0
- Goal: write the repository basis, the agent documentation and the product docs, and make the folder skeleton.
- Scope:
  - Skeleton for every folder in `Docs/Repo-Layout.md`.
  - `README.md`, `LICENSE` (MIT), `VERSION`, `.gitignore`, `.editorconfig`, `.clang-format`.
  - `AGENTS.md`, `AGENTS.local.md` (local only, ignored), `Agents/Decisions.md`, `Agents/Memory.md`, `Agents/Roadmap.md`, `Agents/Research/*.md`.
  - All 15 `Docs/*.md` files, including `Docs/Design.md` and `Docs/Performance.md`.
  - `git init` and one initial commit.
- Done criteria:
  - [x] Every folder and file in the plan exists; every doc is filled; no empty sections.
  - [x] `AGENTS.local.md` exists locally, is ignored, and no inspiration URL is in a tracked file.
  - [x] `Docs/Design.md` and `Agents/Research/apple-hig.md` exist; Roadmap.md has M0-M8 with checklists; Memory.md says M0 done, M1 next.
  - [x] One initial commit (plus at most one small review-fix commit); `git status` is clean; no CI workflow; no tag, push or release.
- Release: no.

## M1 Core shell and renderer

- Version: 0.1.1
- Goal: the first runnable app: build system, `island_ui` window, glass modes, config and theme loading, and the first release.
- Scope:
  - CMake/vcpkg setup (no CI), presets, version header from `VERSION`.
  - `island_ui` D2D/DComp window with the squircle primitive and grid layout.
  - Config and theme load with glass modes (Off, Blur, Liquid Glass) and hot reload.
  - Single instance, autostart, performance overlay, CLI skeleton.
  - A few high-value tests.
  - First release: tag `v0.1.1`, GitHub release with `dynamic-island-0.1.1-win-x64.zip`.
- Done criteria:
  - [x] Configure, build and `ctest` pass locally with MSVC and vcpkg; no CI workflow exists.
  - [x] `dynamic-island.exe` starts once (double start focuses the first), registers autostart, shows an `island_ui` window with a squircle test shape, switches all three glass modes live, and reloads the theme without restart.
  - [x] Performance overlay shows FPS, frame time, CPU, RAM and GPU; glass mode Off stays under GPU 1 % while animating; idle state has no redraws.
  - [x] CLI skeleton prints the version from `VERSION`; `Tests/` holds a few high-value tests only.
- Release: yes.

## M2 Island and bar modes + base components

- Version: 0.1.2
- Goal: both modes with the design language applied, the edit system, and the base offline components.
- Scope:
  - Island, pill and bar modes show the same one line: bar full width, island a content-sized pill that reserves its strip at the top edge, pill the same pill that floats (no reserved space); notifications and the launcher drop below the line as a card (bar at centre, left or right as chosen).
  - Layout and edit system: move and resize components, save, hot reload.
  - Design language applied: squircles, concentric radii, status items, live activities for timers and media.
  - Components: clock/calendar, media, sysmon, volume + brightness, battery, notes, timers, world clock, weather, layout helper, launcher (basic).
- Done criteria:
  - [x] Island, pill and bar modes switch; island and bar keep maximized windows below their strip (top app bar), pill floats; all modes show one line of components; notifications and the launcher drop below the line as a card.
  - [x] Edit mode moves and resizes components; the layout is saved and hot-reloads.
  - [x] Every M2 component works with real data; timers and media show a live activity; status items are icon-first and compact.
  - [x] All surfaces use squircles and concentric radii; all three glass modes work; animations hold 60 FPS on integrated graphics.
  - [x] Idle bar mode meets CPU < 0.5 %, RAM < 150 MB, GPU < 2 %.
- Release: yes.

## M3 Launcher and Windows key

- Version: 0.1.3
- Goal: the launcher overlay with tap-Win trigger, search and the action registry.
- Scope:
  - Tap-Win detection, rebinding, Win+key pass-through.
  - Search providers: Win32 and packaged apps, files, settings, component actions.
  - Actions registry; shortcuts per app and quick actions.
- Done criteria:
  - [x] Tap Win opens the launcher; Win+key combos still go to Windows; the trigger key/combo can be rebound.
  - [x] Search finds Win32 and packaged apps, files, settings and component actions; recent searches can be cleared.
  - [x] Components with actions expose them; an app shows up to 10 shortcuts and up to 4 quick actions.
- Release: yes.

## M4 Flyout, Settings window, widget runtime

- Version: 0.1.4
- Goal: Control Panel flyout, the Settings window, the widget/extension runtime and the Update panel.
- Scope:
  - Control Panel flyout with rearrangeable, grid-snapped widgets.
  - Settings window (Components, Shortcuts, Appearance, Extensions, Updates, About; the Accounts pane stays hidden until M7).
  - Lua + native plugins, extension manager, profiles, export/import.
  - Update panel with the Update button (manual-only checks: the user clicks `Check for updates`; nothing runs at startup or on a timer; the installer is offered and started only on click when the release has one).
- Done criteria:
  - [x] The Control Panel flyout opens from the island or bar; widgets rearrange and snap to the desktop grid cell size and gaps; toggle widgets show symbol, title, value and a tinted on-state.
  - [x] The Settings window opens on the last pane and its title shows the pane; profiles, export/import and the extension manager work. (Accounts pane hidden until M7; only `controlPanelWidget` extensions run as flyout tiles.)
  - [x] A sandboxed Lua widget and the native C ABI sample extension load, run and can be removed; a bad manifest shows a clear error.
  - [x] The Update panel shows the latest release notes and version; the Update button downloads and starts `dynamic-island-Setup-<version>.exe` when the release has one, and otherwise says that no installer is available; checks run only on click (manual only, no startup or daily check, D-042); nothing installs silently.
  - Live check 2026-12-30 (release 0.1.4, real desktop, details in `Docs/Testing.md`): flyout and its `Control Panel` slot toggle, `Ctrl+Alt+C`, all Settings panes, last-pane restore, X/Esc close, profiles New/switch/Rename/Duplicate/Export/Import, Lua sample install + enable + tile, and the live update check work (latest version, v0.1.3 notes). Liquid glass look checked in `--glass liquid` (dark frosted panel, layout matches the reference). Not yet exercised live: flyout drag rearrange and snap, permission revoke, extension Remove and zip install, the native sample, profile Delete, pane changes for glass/theme/mode/bar position, window resize, and the Update download button (no installer asset exists yet).
- M4 UI redesign (owner prompt, D-043; supersedes this checklist where they differ):
  - [x] Phase 1: Liquid Glass like Apple's with the `--glass-lab` test shapes, side-by-side comparison rounds and owner approval (approved 2026-12-30).
  - [x] Phase 2: Control Panel flyout (Apple Control Center look, all tiles working on Windows, Edit Controls mode and saved layout).
  - [x] Phase 3: Settings window (tabs across the top, live preview strip with drag reorder, visual polish, new Menu bar pane).
  - [x] Phase 4: Menu bar editing for bar, island and pill (reorder, resize, show/hide, separators, icon-only per element, bar thickness/padding, element spacing/size, row alignment; migration and tests).
  - [x] Phase 5: docs, decisions, memory, tests, final review by a fresh reviewer agent (2026-12-30; fixes in `7f47222`).
  - [x] Follow-up (D-045, commits `1bd333b`, `1884640`, `54c279c`): macOS Control Center restyle of the Control Panel flyout (340 DIP wide, 72 DIP modules, 32/18 DIP corners, 13/11 DIP type, white active tiles with blue foreground, Settings footer button), opaque Settings window with a glass preview over a synthetic backdrop, and blur-only bar in Liquid Glass mode; review fixes for 24 DIP hit targets, height clamp and cleanup.
  - [x] Follow-up (D-046, commit `0582fc1`): blur-shadow Control Center background fading on all sides with liquid glass tiles (1x1 circle, 2x1 capsule, 2x2/4x1 rounded), direct edit removed on bar/island/pill and in the Control Panel (footer has one Settings button, errors on a line below it), Settings preview drag to the right of the bar fixed, Components text overlap fixed, Settings audit fixes (profile delete, autostart toggle, scroll hit clamping, visual-order arrows); audit fix `d5b8e61` rebuilds split-bar order from all displayed slots for both drag and arrows and caches the blur-shadow mask brushes.
  - [x] Follow-up (D-047, commits `3afe0ff`, `b49cfe9`): blur-shadow background restored (mask gradients span the panel rect with an identity transform); larger Control Center glyphs (40 DIP chips, 22 DIP glyphs, glyph-only 1x1 tiles, larger transport and slider glyphs); 2x2 and 4x1 corners 32 and 28 DIP; 2x1 pills match the reference; Media tile with SMTC track artwork, full title, muted artist and plain glyph transport controls; Display/Sound sliders without value text, with larger end glyphs, Sound mute glyph and round output button. Audit follow-up: one-lock `media_state()`, thumbnail retry when missing, single artwork cache key with `evict_icon`, mute hit box clear of the knob.
  - [ ] Follow-up (D-048): Control Center tiles share one 36 DIP absolute corner radius, 2x1 / 4x1 glyph chips are true circles, 1x1 glyphs are 40 DIP like the chip background, `Edit Controls` / `Done`, `Reset`, drag, resize, remove and the `Add tile` gallery return on the Control Panel flyout only; Liquid Glass background flicker checked in raw frames without a reproduced fault (open question to the owner).
  - [ ] Follow-up (D-049): Control Center chip glyphs 28 DIP and 1x1 glyphs 32 DIP, active 2x1/4x1 tiles stay glass with normal text and a white glyph chip with a blue glyph, live glass timer 16 ms and restarted when the flyout opens.
  - [ ] Follow-up (D-050): glass backdrop capture on a capture thread with its own D3D11 device and duplication; complete-frame batches taken on the glass tick, prepare only primes (worker-side GDI snapshot on a static desktop, no capture on the UI thread); verified with frame dumps (no torn frames, every frame equals the newest finished capture, first flyout frame glass on a static desktop).
  - [x] Follow-up (D-051): Control Panel flyout polish — glyphs in the 40 DIP round glyph chips centered by visible ink, instant toggle tiles (optimistic flip, slim accent progress bar until Windows confirms, Wi-Fi `On` until SSID), open/close scale-fade from the Control Panel slot (about 200 ms open, 150 ms close, reversible, instant when animations are off, one transform for blur shadow, tiles and footer), and hover/press feedback (hover shade fade without movement, 0.96 press scale with activation on release, 1.1 slider knob while hovered or dragged, own highlight and scale for inner buttons).
- Release: yes.

## M5 Dock

- Version: 0.2.0
- Goal: replace the Windows taskbar with the dock inside Explorer, with tray icons, watchdog, safe mode and multi-monitor.
- Scope:
  - Injector, `island-hook.dll`, taskbar replacement, squircle dock drawing, tray icons.
  - Watchdog and restore, safe mode, multi-monitor with the primary monitor setting.
- Done criteria:
  - [ ] With the dock on, the Explorer taskbar is hidden and the dock is drawn inside Explorer; same user, no admin rights.
  - [ ] Tray icons show and respond; stopping the hook or restarting Explorer brings the taskbar back; a hook crash makes the watchdog restore Explorer; the next start after a crash enters safe mode (no hook, no extensions).
  - [ ] The dock works per monitor and follows the primary monitor setting.
- Release: yes.

## M6 Notifications

- Version: 0.3.0
- Goal: real notification replacement end to end.
- Scope:
  - Sparse MSIX identity, listener, banner suppression, own API (CLI, local HTTP, plugins), adapters, history.
  - Priority levels, island/bar placement, Focus/DND.
- Done criteria:
  - [ ] The sparse MSIX identity registers and the one-time consent flow runs.
  - [ ] A toast from a test app appears in the island or below the bar and not as a native banner; the Windows copy clears at once; the Windows notification center is hidden by policy.
  - [ ] CLI, local HTTP and plugin notifications appear; actions work; history keeps unread items; DND holds alerts back; passive, active, time-sensitive and critical levels behave as described in `Docs/Design.md`.
  - [ ] With the app off, toasts stay in Windows history; the app never falls back to Windows toast banners.
- Release: yes.

## M7 Online components and accounts

- Version: 0.4.0
- Goal: the online and device-facing components with user-owned accounts.
- Scope:
  - Google Calendar two-way, IMAP inbox, RSS, to-do, shelf, clipboard history, downloads/transfers, quick toggles, recording indicator, sensors, OBS/VLC, now playing + output switcher.
- Done criteria:
  - [ ] Every online component works with user-owned credentials only; no secret is in the repo; missing credentials show the setup steps from `Docs/Setup-Accounts.md`.
  - [ ] Google Calendar add, edit and delete push back; IMAP shows unread count and latest mails; RSS keeps read state; to-do sync works both ways.
  - [ ] Clipboard history, shelf drag and drop, transfer live activity, quick toggles, recording indicator, sensors and OBS/VLC work with real data.
  - [ ] Network or service failures show a clear error and retry without blocking the UI.
- Release: yes.

## M8 Desktop widgets, polish, installer

- Version: 0.5.0
- Goal: desktop widgets on the live desktop grid, theme packs, the installer, update hardening and the final performance pass.
- Scope:
  - Desktop widget grid below normal windows on the live Explorer shortcut grid; multi-monitor.
  - Theme packs, installer (`dynamic-island-Setup-<version>.exe`), uninstall, portable zip.
  - Update hardening, final performance pass.
- Done criteria:
  - [ ] Desktop widgets sit below normal windows and snap cell for cell to the live Explorer shortcut grid; multi-monitor works.
  - [ ] `dynamic-island-Setup-<version>.exe` installs, starts the app, registers autostart and the MSIX identity; uninstall removes it cleanly; the portable zip runs when unpacked by hand.
  - [ ] The Update button finds, downloads and runs the installer asset; startup and daily checks work; nothing installs silently.
  - [ ] Final performance pass meets every number in the budget; theme packs load; no CI workflow exists.
- Release: yes.
