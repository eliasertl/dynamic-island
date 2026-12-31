# Architecture

Status: refined in M3 - refined further in the milestones that implement each target

This file describes how the app is put together. Milestones M1 to M8 implement it. Target names, the dependency rule and the process model are binding.

## Process model

dynamic-island has two main processes and one optional helper:

| Process | What it does |
| --- | --- |
| `dynamic-island.exe` | Owns all UI outside the dock, all components, the launcher, notifications, widgets, extensions, settings and the HTTP API. Starts and stops the injector, runs the watchdog and the tray icon. |
| `island-hook.dll` (inside `explorer.exe`) | Hides the Windows taskbar and draws the dock on every monitor. Reads layout, theme and icon data from the app. Stays small. |
| `dynamic-island-cli.exe` | Small command-line client. Sends notifications and commands over the local IPC. |

Why two processes:

- The dock must live in `explorer.exe` to replace the taskbar and keep tray icons working.
- Explorer can crash or restart. The app must survive that and restore the taskbar.
- The UI must never be blocked by Explorer and the hook must never crash the app.

The hook is injected into `explorer.exe` of the same user with no admin rights. The injection method is an open question (see `Agents/Research/win11-shell-hook.md`).

## Targets and dependency rule

M1 builds `island_core`, `island_platform`, `island_ui`, `dynamic-island.exe`, `dynamic-island-cli.exe` and `island_tests`. M2 adds `island_shell` (island, pill and bar surface geometry, slot placement, layout animation) and `island_components` (built-in M2 components). M3 adds `island_launcher` (Win-key tap detection hook, rebindable trigger, action registry, search providers, ranking, launcher history). M4 adds `island_widgets` (manifest, sandboxed Lua host, native C ABI host, extension manager, update check/download) and the two sample extension DLL targets. The other targets are added with their milestone.

| Target | Kind | Owns |
| --- | --- | --- |
| `island_core` | static lib | Config, paths, logging, JSON helpers, events, version, profiles, theme token model. Depends on no internal target. |
| `island_platform` | static lib | Win32/COM wrappers: D2D/DComp devices, DWM, shell, WinHTTP, Credential Manager, WinEvent hooks, tray. Depends on `island_core`. |
| `island_ui` | static lib | `island_ui` toolkit: window, renderer, layout, animation, controls, effects (squircle, blur, refraction). Depends on `island_core` and `island_platform`. |
| `island_shell` | static lib | Surface geometry for island, pill and bar modes, component slot placement, notification card placement, surface layout animation. Depends on `island_core`, `island_platform`, `island_ui`. |
| `island_components` | static lib | Built-in components from `Src/components/<name>/` (M2: clock, media, sysmon, volume, battery, notes, timers, worldclock, weather, layout, launcher). Depends on `island_core`, `island_platform`, `island_ui`. |
| `island_ipc` | static lib | Protocol, named-pipe transport, shared memory. Depends on `island_core`. |
| `island_widgets` | static lib | Manifest parsing/validation, extension manager (`extensions\<id>\`), data sources (HTTP/CLI/file/API, off the UI thread), sandboxed Lua host, native C ABI host, permissions, release parsing and installer download (M4). Depends on `island_ui` (and `unofficial::lua::lua`). |
| `island_notifications` | static lib | Listener adapter, suppression, own API, adapters, history. Depends on `island_core`, `island_platform`, `island_ui`. |
| `island_launcher` | static lib | Win-key tap detection, search providers, ranking, actions. Depends on `island_core`, `island_platform`, `island_ui`. |
| `island_hook_core` | static lib | Hook logic that can be tested outside Explorer: taskbar hooks, dock model, tray model. Depends on `island_core`, `island_platform` only. |
| `dynamic-island.exe` | exe | App entry: startup, single instance, autostart, watchdog, tray. Wires all libs and features together. |
| `island-hook.dll` | dll | Injection entry, taskbar hooks, dock drawing. Uses `island_hook_core` and `island_ipc`. Must not depend on `island_ui` or feature libs. |
| `dynamic-island-cli.exe` | exe | CLI skeleton in M1, notification and command client later. Uses `island_ipc`. |
| sample extension | dll/zip | Native C ABI sample in `Sdk/cpp/`, Lua sample in `Sdk/lua/`. |
| tests | exe | Catch2 v3 tests, run with `ctest`. |

Dependency rule:

- `core` depends on nothing internal.
- `platform` depends on `core`.
- `ui` depends on `core` + `platform`.
- Feature libs depend on `core`, `platform`, `ui`.
- `app` wires everything.
- `hook` must not depend on `ui` or feature libs. It stays small and safe.

## Rendering

All UI uses the same rendering stack: Direct2D 1.3, DirectWrite, WIC and DirectComposition. There is no XAML, no WinUI and no WebView2. In the app this stack is our own retained UI toolkit `island_ui`, used for every app surface including the Settings window. The dock inside Explorer uses its own compact D2D/DComp code and does not link `island_ui` (see D-002).

- Every window is a DComp visual tree on a D2D device context.
- The top surface window only takes mouse input on its drawn elements (D-038): the window region is the union of the line surface, the open card and the performance overlay panel. Clicks in the rest of the window pass through to the window below, for example the close button of a maximized window. The launcher is a separate centered window (820x500 DIP) with its own composition surface and frame effect (D-040).
- Every rounded shape is drawn by the squircle primitive: a superellipse with continuous curvature. True circles are only for dots and radial gauges.
- Layout is computed from theme tokens and the harmonic grid. Widgets read the live desktop shortcut grid.
- Animations run on a frame clock. The clock stops when nothing visible moves. Hidden or idle surfaces schedule no redraws.
- Only dirty regions are redrawn.
- Glass is one setting with three modes: `off`, `blur`, `liquid`. `off` draws a flat theme fill and needs no GPU effect. See `Docs/Design.md` and `Agents/Research/rendering-and-glass.md`.
- Live glass backdrop (D-022, D-024, D-050): `blur` and `liquid` capture the desktop behind the surface with DXGI Desktop Duplication. Capture and readback run on a dedicated capture thread with its own D3D11 device and duplication (`DesktopCaptureWorker`); the UI thread only requests a grab, takes the finished batch (one complete desktop frame for all visible windows) and uploads it before the paint, so a frame never reads a half-updated backdrop. The capture adds a padding ring so the blur is uniform at the edges, and the window is excluded from captures while live capture is active. `blur` draws a Direct2D Gaussian blur over the backdrop with the theme tint.
- `liquid` glass (D-025): the blurred padded backdrop feeds a custom Direct2D effect (`LiquidGlassEffect`, `ID2D1EffectImpl` + `ID2D1DrawTransform`) with one pixel shader compiled at build time by `fxc` into embedded bytecode in `island_ui` (see `Docs/Build.md`). The shader refracts the backdrop from the squircle distance field across the whole shape (strongest at the rim, zero at the center), adds a slight red/blue chromatic split, a small saturation lift, the theme tint, a directional rim highlight and a thin inner shadow. There is no DisplacementMap and no CPU displacement map. The shader samples each effect input in its own texel space (`D2DGetInputCoordinate(0)` for the blurred backdrop and `(1)` for the sharp backdrop, D-052), and the input margin requested in `MapOutputRectToInputRects` is in pixels. Shader constants are cached and only sent when they change; the effect updates the shader constant buffer only when the constants changed. If the effect or shader cannot be used, `liquid` falls back to the `blur` look (blur plus tint) and logs the reason once. If capture or exclusion fails, glass falls back to a flat fill plus tint. While idle, a 30 FPS check follows desktop changes and slows to every 2 s when the desktop is static.

See `Docs/Performance.md` for the binding budget.

## Surfaces

| Surface | Owner | Milestone |
| --- | --- | --- |
| Top line (bar / island pill / floating pill) | `Src/shell/` | M2 (done) |
| Top bar | `Src/shell/` | M2 (done) |
| Notification overlay (below the bar in bar mode) | `Src/shell/` | M2 (basic, done), M6 (full) |
| Launcher overlay (centered 820x500 DIP window) | `Src/launcher/` + `Src/app/` | M3 (done, D-040) |
| Control Panel flyout (topmost window anchored under the line slot) | `Src/shell/` (grid model) + `Src/app/` (window) | M4 (done) |
| Settings window (resizable 860x600 DIP window) | `Src/app/` (`settings_window.*`) | M4 (done) |
| Dock (inside Explorer) | `Hook/` | M5 |
| Desktop widgets (below normal windows) | `Src/shell/`, `Src/widgets/` | M8 |

## Component model (M2)

- `island::components::Component` lives in `Src/components/include/island/components/component.hpp`. A component returns a `Snapshot` (symbol, value, detail, compact, progress), exposes `next_tick_ms()` for its own timed updates (0 means event-driven only), and renders itself through `island_ui::Renderer` with theme tokens.
- The app owns the component list and services (data path, cache path, thread-safe redraw callback). Disabled components are stopped and unregistered; enabling starts them again.
- The app runs one component timer at the earliest due time across enabled components plus the notification expiry. Each component redraws only when its shown text changes.
- All modes show one line of component slots. Island and pill are the same pill sized to the layout row; bar is the full-width strip. Live activity states (media, timers) show inline in their slots; notifications and the notes flyout drop below the line as cards, while the launcher opens as a separate centered window.
- The island and bar surfaces use the primary monitor in M2. Per-monitor placement for island and bar is planned with multi-monitor work before the dock milestone.

## Launcher (M3)

- `island_launcher` owns the low-level keyboard hook (`KeyTriggerHook`, `TapDetector`), the rebindable trigger text (default `Win`, a 400 ms tap window), the action registry, the search providers (Win32 and packaged apps, recent and scanned files, Windows settings pages), ranking and `launcher.json` history.
- The app opens the centered launcher window from the `Apps` slot or from the hook (via a posted window message), attaches to the foreground thread to take focus and runs the search. It is a second `island::ui::Window` (`DynamicIslandLauncherWindow`) with its own renderer and composition surface: fixed 820x500 DIP, centered on the monitor of the foreground window, always dark glass with the theme panel radius, about 200 ms fade and slight scale, click-outside close on focus loss (D-040). It has its own live capture backdrop via the shared `DesktopCapture` and is excluded from capture in blur/liquid. The app scan runs on a worker thread at startup (and when the launcher opens after 60 s); the file scan runs on a worker thread on open. Both post results back to the UI, so a slow provider never delays the others. `Src/app/` owns the window rendering and input. Shell icons load on a separate worker thread (`App` icon loader) and are drawn with `Renderer::draw_icon` (D-039).
- Provider limits: an app has one main entry plus up to 10 shortcut entries and up to 4 quick actions; caps are enforced while entries are built and by `cap_entry`. File entries use the resolved target path as id so Recent and scanned files dedupe.
- `launcherTrigger` is stored in `settings.json` and hot-reloads; the app validates it with `parse_trigger` and falls back to `Win` with a warning on bad input.

## Control Panel and Settings window (M4)

- `island_shell` (`Src/shell/control_panel.*`) owns the flyout grid model: tile struct, default tiles, `layouts\controlpanel.json` parse/load/save, overlap/fit checks, free-slot search, drag move with swap or nearest free spot, cell/clamping helpers and grid size (4 columns, 7 default rows, up to 12 rows with extension tiles).
- The app (`Src/app/control_panel.*`, class `island::app::ControlPanel`) owns the flyout state and painting: radio/Focus/Night light/Dark mode on a worker thread (WinRT), brightness and volume through the platform APIs, media state from the media component, extension tiles through host callbacks, utility launches (`ShellExecuteW` / `shell:AppsFolder`), slider drags, the blur-shadow/glass background, glass tiles and the single footer `Settings` button (D-046: edit/rearrange mode removed; the saved layout file is still read, errors show on a line below the footer). The Control Panel decodes and caches the media component's SMTC thumbnail artwork from `MediaComponent::media_state()` (WIC, 128 px cover crop) and draws it through `Renderer::draw_icon` with a rounded squircle mask and a single cache key (`Renderer::evict_icon`); `kMessageRedraw` refreshes the media state while the flyout is open (D-047). The blur-shadow layer mask gradients are built over the panel rect in layer coordinates with an identity mask transform (D-047). `App` owns the flyout `island_ui::Window` (`DynamicIslandControlPanelWindow`), anchors it under the `controlpanel` line slot and clamps it to the monitor. `Ctrl+Alt+C` is registered on the main window with `RegisterHotKey` (`WM_HOTKEY`); the trigger text is validated with `launcher::parse_trigger` and must contain a key plus modifiers.
- `Src/app/settings_window.*` (`island::app::SettingsWindow`) is the custom-drawn Settings content: panes list, title band, controls (buttons, segmented controls, toggles, sliders, text fields), scrolling with clip and scrollbar, hit testing. `App` owns the resizable `DynamicIslandSettingsWindow`, builds `SettingsData` on each paint from live state and receives `SettingsActions` callbacks. All four windows (line, launcher, Control Panel, Settings) share the capture exclusion and the live backdrop (`App::backdrop_targets`/`update_backdrops_live`: one capture batch per glass tick from the capture thread, applied and uploaded before the paint, D-050).
- `Window::create(..., resizable)` adds `WS_THICKFRAME`; `WM_NCCALCSIZE` returns 0 and `WM_NCHITTEST` reports a 6 px resize border, and `Callbacks::close_requested` lets WM_CLOSE hide a window instead of destroying it. `Renderer` gains `push_clip`/`pop_clip` and wrapped text.
- Profiles and export/import live in `island_core` (`Src/core/profiles.*`). Extension runtimes are owned by `App`: `ExtensionManager` scans `extensions\<id>\`, `reload_extension_runtimes` loads enabled `controlPanelWidget` manifests (Lua or native) and applies `extensionPermissions`; runtime notifications are posted to the UI thread (`kMessageExtensions`). Update checks and downloads run on a worker thread (`kMessageUpdate`) and the installer is started with `ShellExecuteW` only after the user clicks Update.
- Local flags `--controlpanel` and `--settings` open the flyout or the Settings window for smoke runs.

## Lifecycle

Startup order of `dynamic-island.exe`:

1. Single-instance check (named mutex per user session). A second start focuses the running window and exits.
2. Load `settings.json` and the active profile, theme and layouts. Missing files fall back to defaults; bad files log an error and fall back.
3. Read and clear the crash flag. If it was set, enter safe mode: no hook and no extensions for this run.
4. Register autostart if the setting says so.
5. Start the IPC server (named pipe, shared memory) and the local HTTP server.
6. Start the tray icon and the surfaces (island or bar, overlays).
7. Start the watchdog, then the injector if the dock is enabled and the app is not in safe mode.
8. Start the launcher input hook (with the rebound trigger), the notification listener (if consented and registered) and the enabled components and extensions.

Shutdown order (reverse):

1. Stop extensions and components; stop the notification listener.
2. Stop the launcher input hook and join the launcher file scan thread.
3. Send `unhook` to the hook and wait for the reply; stop the watchdog.
4. Verify the taskbar is visible; restore it or restart Explorer only if it is not.
5. Remove the tray icon, stop the HTTP server, flush and close the IPC server, save settings, exit.

The hook writes the crash flag before attaching detours and clears it on clean exit. A crash of the hook alone does not set safe mode; the app sets the flag when the watchdog had to restore Explorer.

## Hook, injector, watchdog and safe mode

- `Injector/` is a library used by the app process. It injects `island-hook.dll` into `explorer.exe` of the same user.
- `Hook/` holds `island-hook.dll`. It detours taskbar window procedures with MinHook, hides the taskbar, draws the dock and keeps tray icons by watching taskbar messages.
- The hook gets layout, theme, icon and tray data from the app over IPC. See below.
- The app sends a heartbeat to the hook. If the hook stops answering, or the pipe breaks, the watchdog removes the hook (or restarts Explorer when it does not answer) so the real taskbar returns.
- The hook writes a crash marker before a risky step and clears it on clean exit. If the marker is set on the next app start, the app enters safe mode: it starts without the hook and without extensions. The user turns them back on in Settings.
- Stopping the hook, or an Explorer restart, must always bring the real taskbar back. The hook never patches Explorer on disk.

## IPC

- Named pipe per user session (name fixed in `island_ipc`). Framed messages with a protocol version, a message type and a payload (JSON for control, binary for layout and icon bitmaps).
- Shared memory for large, frequently read data: dock layout, theme tokens, icon bitmaps, tray state.
- The pipe carries requests, replies and events. The hook and the CLI are clients. The app is the server.
- A loopback HTTP server (`cpp-httplib`, bound to `127.0.0.1` with a random port and a token) serves the local notification API and the OAuth loopback redirect. It is not the IPC channel for internal processes.
- The protocol is versioned. A version mismatch refuses the connection with a clear error.

## Notifications

- `UserNotificationListener` reads all Windows app toasts. It needs package identity (a sparse MSIX) and a one-time user consent.
- Per app, the app turns off native banners, reads the toast and clears the Windows copy at once.
- The Windows notification center is hidden by policy.
- Apps that do not use Windows toasts use our own API (CLI, local HTTP, plugins) or a per-app adapter.
- If the app is not running, nothing intercepts toasts: they stay in Windows history as a safety net. The app never falls back to Windows toast banners for its own notifications.
- Details: `Docs/Notifications.md`.

## Widgets and extensions runtime

- One manifest format (JSON, schema version 1, host API version 1). Two authoring paths: JSON manifest plus sandboxed Lua (vcpkg resolves Lua 5.5.1, guarded for 5.5), or a native C ABI v1 DLL (`Sdk/cpp/island_extension.h`).
- The runtime lives in `island_widgets` and runs in the app process. Native plugins are loaded only after the user enables them; safe mode (M5) skips all extensions. In M4 only `controlPanelWidget` extensions are loaded and shown as flyout tiles; other types are managed but not run.
- Lua limits: no `os`/`io`/`package`/`debug`/`load`/`dofile`/`loadfile`/coroutines; 16 MB memory cap; 10M instructions per call through a debug hook; a limit hit becomes a widget error state and 3 consecutive hits disable the widget.
- Data sources (HTTP, CLI, file, API) have timeouts and run off the UI thread; CLI runs only the declared program with no shell.
- Permissions are declared, shown on install/enable and revocable; revocations are stored in `settings.extensionPermissions`.
- Components expose actions to the launcher through one action registry; extension actions are not registered yet.
- Details: `Docs/Widgets-and-Extensions.md`.

## Multi-monitor

- The island and the dock run per monitor. The launcher overlay opens on the monitor with focus (see `Docs/Launcher.md`). The Settings window opens on the primary monitor or the monitor with focus, per setting.
- The Settings window has a primary monitor setting.
- Desktop widgets (M8) snap to the live desktop grid of each monitor.

## Data, logs and secrets

- Config and data: `%APPDATA%\dynamic-island` (`settings.json`, layouts, themes, profiles, manifests).
- Logs: `%LOCALAPPDATA%\dynamic-island\logs`.
- Secrets: Windows Credential Manager. Never in files, never in the repo.
- Details: `Docs/Settings-and-Data.md`.

## Open questions

Recorded here so the milestone that owns them resolves or cites them:

1. Injection method into `explorer.exe` with no admin rights (AppInit, SetWindowsHookEx, thread creation with `CreateRemoteThread` + `LoadLibrary`, or a shell extension). Owner: M5.
2. Cheaper `liquid` effect graph and screenshot-friendly capture for `blur` and `liquid` (downscaled blur, custom shaders for the island and bar, Windows Graphics Capture with a per-session display exclusion list on build 26100+). Live DXGI capture is in place (D-022). Owner: M2.
3. How `island-hook.dll` draws the dock without `island_ui` (own compact D2D/DComp code that shares only the squircle math and theme tokens). Owner: M5.
4. Tray icon ownership between the hook and the app. Owner: M5.
5. Sparse MSIX identity and how it is registered before M8 has an installer. Owner: M6.
