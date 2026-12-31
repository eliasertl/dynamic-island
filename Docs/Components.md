# Components

Status: refined in M4 - online components and device components stay draft until their milestone

Components are built-in features that ship with the app. Each one has a folder in `Src/components/<name>/` and can be disabled in Settings > Components. A built-in is a component, never an extension.

"Where it shows" uses these surface names: island, bar, dock, Control Panel flyout, Settings window, launcher overlay, live activity, desktop widget.

## Built-in components

| Component (folder) | What it does | Where it shows | Data source | Milestone | Default |
| --- | --- | --- | --- | --- | --- |
| Clock (`clock`) | Clock and calendar date | Island, bar, Control Panel widget | System time and calendar | M2 | on |
| Media (`media`) | Media control: play/pause, next/previous, now playing summary | Island, bar, live activity, Control Panel widget | Windows media sessions (SMTC, C++/WinRT) | M2 | on |
| System monitor (`sysmon`) | CPU, RAM, GPU, network and disk use | Bar, Control Panel widget | Windows performance counters and OS APIs | M2 | on |
| Volume (`volume`) | Volume and brightness sliders | Bar, Control Panel flyout, Control Panel widget | Core Audio, display brightness (DDC/CI or OS API) | M2 | on |
| Tray (`tray`) | Tray icons and their menus | Dock (inside Explorer) | Taskbar message watching in the hook | M5 | on |
| Clipboard history (`clipboard`) | Clipboard history list and paste | Island, bar, Control Panel widget | Windows clipboard change events | M7 | on |
| Battery (`battery`) | Battery level, charging state, time left | Island, bar, Control Panel widget | System power status API | M2 | on |
| OBS (`obs`) | OBS status: recording, streaming, scene | Island status, Control Panel widget | OBS WebSocket | M7 | off until configured |
| VLC (`vlc`) | VLC status: playing item, position, transport | Island, Control Panel widget | VLC HTTP interface | M7 | off until configured |
| Weather (`weather`) | Current weather and short forecast | Island, bar, Control Panel widget | HTTP weather service (provider chosen in M2) | M2 | on |
| Notes (`notes`) | Notes, scratchpad and quick notes | Island, bar, Control Panel widget | Local JSON file in `%APPDATA%` | M2 | on |
| Timers (`timers`) | Timer, stopwatch and pomodoro | Island live activity, bar, Control Panel widget | Local timers (event-driven) | M2 | on |
| Layout (`layout`) | Window layout helper: snap the active window into zones | Bar, launcher actions | Win32 window and monitor APIs | M2 | on |
| Google Calendar (`calendar`) | Two-way Google Calendar: agenda, add, edit, delete, push back | Island, bar, Control Panel widget, launcher actions | Google Calendar API with user OAuth client | M7 | off until configured |
| Inbox (`inbox`) | One configured Gmail/IMAP inbox: unread count and latest mails | Island, bar, Control Panel widget | IMAP (app password or OAuth) | M7 | off until configured |
| RSS (`rss`) | RSS/news feed | Control Panel widget | HTTP feed fetch (event-driven refresh) | M7 | off until configured |
| To-do (`todo`) | To-do sync | Control Panel widget | Microsoft To Do (Graph) or Todoist API | M7 | off until configured |
| Shelf (`shelf`) | File shelf and drop zone for drag and drop | Island, bar | Files dragged by the user | M7 | on |
| Sensors (`sensors`) | Hardware sensors and speed test | Control Panel widget | OS/vendor sensor sources; HTTP speed test (see open questions) | M7 | off |
| World clock (`worldclock`) | World clock and countdown | Control Panel widget, bar | Time zone data and local timers | M2 | on |
| Quick toggles (`toggles`) | Wi-Fi, Bluetooth, Night light, light/dark, airplane | Control Panel flyout, bar status items | Windows settings APIs (C++/WinRT) | M7 | on |
| Focus (`focus`) | Focus / Do Not Disturb state and control | Control Panel flyout, bar status | Windows focus session API | M6 | on |
| Recording (`recording`) | Screen-recording indicator | Island status, bar status | Screen capture detection (see `Agents/Research/notifications.md` and Windows capture APIs) | M7 | on |
| Transfers (`transfers`) | Downloads and transfer progress | Island live activity, Control Panel widget | Own HTTP downloads, CLI/HTTP notifications, extension-reported transfers | M7 | on |
| Now playing (`nowplaying`) | Now playing details and audio output switcher | Island, bar, Control Panel flyout | Media sessions (SMTC) and Core Audio | M7 | on |
| Launcher (`launcher`) | App launcher overlay with search and actions | Launcher overlay | Win32 apps, packaged apps, files, settings, action registry | M2 basic, M3 full | on |
| Control Panel (`controlpanel`) | The `Control Panel` line slot (glyph E8A9): clicking it (or `Ctrl+Alt+C`) toggles the Control Panel flyout | Island, pill, bar | Built-in app feature (flyout is in `Src/app/control_panel.*` and `Src/shell/control_panel.*`) | M4 | on |
| Wi-Fi (`wifi`) | Wi-Fi icon and SSID; clicking opens the anchored Wi-Fi card (networks, password field, disconnect, radio toggle) | Island, pill, bar | Windows WLAN API and WinRT radios (`Src/platform/win/src/wifi.cpp`) | M4 | on |
| Bluetooth (`bluetooth`) | Bluetooth icon (dim when off or not connected); clicking opens the anchored Bluetooth card (paired devices, connect/disconnect, Add device, radio toggle) | Island, pill, bar | WinRT paired devices and `BluetoothSetServiceState` (`Src/platform/win/src/bluetooth.cpp`) | M4 | on |

Notes:

- "Default" is the initial state for a new install. Defaults are confirmed with the first run of each component in its milestone.
- A component that needs an account or a third-party app starts off until the user configures it. Missing credentials show the steps from `Docs/Setup-Accounts.md`.
- The launcher is listed in the table because it has a folder, but it is a core surface. Its quick actions and shortcuts come from the action registry (`Docs/Launcher.md`).

## Not in the product

These are out of scope. Do not build them, and do not add them to the component list:

- Microsoft 365 calendar and mail.
- GitHub notifications.
- Per-app volume mixer.
- Audio visualizer and lyrics.

## M2 implementation notes

- Clock and world clock update at minute boundaries. World clock uses the C++20 time zone database (Tokyo, London, New York); missing time zone data shows a clear error.
- Media reads Windows media sessions (SMTC, C++/WinRT) with event subscriptions only (no polling). Play/pause, next and previous use the session transport controls. The media item is a normal slot in the one-line row: it shows the playing track (with progress bar), a paused track, or `Media` when there is no session. `live_activity()` is true only while a session is playing; the one-line surface shows all slots inline, so no separate live activity surface is used. `MediaComponent::media_state()` returns the session state, title, artist and cached thumbnail bytes (cached per title and artist, retried while missing, pointer kept while the bytes match) in one locked read for the Control Panel media tile (D-047).
- System monitor samples once per second while enabled (CPU and RAM from OS APIs, GPU and disk from PDH counters, network from `GetIfTable2`) and redraws only when a value changes.
- Volume and brightness read the default playback endpoint and the primary monitor. Volume changes arrive through `IAudioEndpointVolumeCallback`; brightness is read on start and after changes.
- Battery uses `GetSystemPowerStatus` and updates every 30 s.
- Notes are stored in `%APPDATA%\dynamic-island\notes\notes.json`. Typing edits the note when the notes component has focus.
- Timers: timer (5 min), stopwatch and pomodoro (25 min). A running or paused timer is a live activity. Keys when focused: `1` timer, `2` stopwatch, `3` pomodoro, `Space` start/pause, `r` reset.
- Weather uses Open-Meteo (no API key) with the user's public IP for location, cached in `%LOCALAPPDATA%\dynamic-island\cache\weather.json`, refreshed every 30 min, with retry backoff and a clear error when offline.
- Layout helper snaps the active window into zones (left/right halves, quarters, maximize) and exposes those as actions. It remembers the last non-self foreground window through a WinEvent hook, so actions work while the island or bar has focus.
- Launcher (M3): the `Apps` slot toggles the centered launcher window in every mode; a tap of Windows (or the rebound trigger key/combo) also opens it. The window is 820x500 DIP, dark glass, with the search field at the top and the result list below (D-040). It searches Win32 apps, packaged apps, recent and scanned files, Windows settings pages and the actions of all enabled components (layout zones, volume/brightness). The launcher component itself has no actions; the full launcher lives in `island_launcher` (`Src/launcher/`) and is documented in `Docs/Launcher.md`. The search field always appears focused (magnifier icon, accent caret after the text, placeholder only when empty, thin separator below; no scope label or accent underline).
- Notes: the slot always shows the label `Notes` (it does not change to the note text). It does nothing on its own: clicking it opens a notes flyout (148 DIP card below the line) with a focused text field (accent caret and underline) where you type. Clicking the slot again or `Esc` closes the flyout; the note is saved as you type. `Enter` starts a new line.
- Modes: all three modes show the same one line of components (clock, weather, media, notes, Apps, timers, Layout, volume, battery, sysmon, worldclock; disabled components are hidden). Only the width and look of the line differ: `bar` is a solid full-width strip across the top; `island` is a centered pill (height 30 DIP) sized to its content; `pill` is the same centered pill. `island` and `bar` reserve their strip at the top edge (top app bar) so maximized windows stop below the line; `pill` floats over windows and reserves no space. Island and pill are flush with the top edge with square top corners and round bottom corners. The pill is always one line; a notification or the notes flyout drops below the line as a 360 DIP card (the window widens around it in island/pill) and animates open and closed: the card grows out of the line and shrinks back into it while its content stays drawn. The launcher is a separate centered 820x500 DIP window (D-040). Flyout cards open centered under their own widget (the notes flyout under `Notes`); the card is clamped to the monitor with an 8 DIP gap on each side (the same gap as between the line and the card), so a widget at the left or right screen edge never clips its card. The pill stays centered on the monitor while the window grows around pill and card. A newly opened card starts collapsed at its own position and grows straight down from under its widget (it does not slide in from the pill center or from the last card's place); only a card replacing another open card transitions between the two. Notifications keep the bar position setting (bar) or center under the pill (island/pill). Live activity states show inline inside their slots. In normal display the line is packed to the content width of each enabled item with equal 4 DIP gaps, so spacing between items looks the same. The layout file supplies the item order and an optional `minWidth` per slot (set by edit-mode resize). Edit mode (`E`) draws the layout slots with drag and resize handles: dragging left/right changes the item order, dragging the bottom-right handle sets the item's minimum width, and `y` and height stay on the line. On release the row is tidied (8 DIP side padding, 4 DIP gaps) and saved.
- Status items render icon first with a compact value. The battery shows one inline line (icon, percent, remaining time or state) with no progress bar. Components are mouse only: no `Tab` focus cycle and no focus highlight. Every component renders through theme tokens and squircles; corner radii come from the theme radius tokens, and the island notification content uses the concentric radius (outer minus the 8 DIP content inset).
- Surface shapes: the pill (island and pill) is flush with the top edge and has square top corners with round bottom corners, because the shape is drawn one radius above the window top and the window clips the top corners. The bar is a solid full-width strip with no corner radius.

## M4 component notes

- `wifi` and `bluetooth` (folders `wifi`, `bluetooth`, D-053): inserted before Control Panel in the default layouts for island, pill and bar. `wifi` renders an icon (`Wifi` E701 when connected, `Wifi1`–`Wifi3` = E872–E874 by signal level, `Wifi` E871 dim when off/disconnected) plus the SSID (`showSsid`, default on). `bluetooth` is icon-only by default (`iconOnly`), glyph E702, dim when off or not connected (`showLabel` option). Clicking either line element opens its anchored card (320 DIP wide, one card at a time, glass in Blur/Liquid); Esc, a click outside, another element click or a toggle closes it. Layout version 5 adds `textOnly` and these two slots; older layout files migrate by inserting them before `controlpanel`.
- `battery` (D-053): nine-step glyph sets `Battery1`–`Battery9` = E851–E859 (normal), `BatteryCharging1`–`BatteryCharging9` = E85B–E863 (only while charging), `BatterySaver1`–`BatterySaver9` = E864–E86C (Energy Saver); AC at 100 % shows `Full`. Options: `percent` (default on), `detail` (default on), `lowThreshold` 10/15/20/25/30 (default 20). Power events update the icon immediately. Icons are mapped by `Snapshot` state and can be overridden in `settings.json` `iconOverrides` (Settings > Components glyph picker); overrides apply to the line and the Control Panel flyout.
- `controlpanel` (folder `controlpanel`): renders as a normal chip with glyph E8A9 and the text `Control Panel`. It is in the default layouts for island, pill and bar. Clicking the slot toggles the Control Panel flyout (the `controlpanel` branch in `App::on_mouse_down`); the flyout itself is documented in `Docs/Design.md`. The flyout's Settings tile opens the Settings window, Notes opens the notes card, Launcher opens the launcher window and Timers activates the timer default. Disabling the component removes the slot; the flyout hotkey still works.
- Component options live in `settings.json` as `componentOptions` and are edited in Settings > Components with cycle buttons (`ComponentServices::options`):
  - `clock`: `format` = `24h` (default) or `12h`.
  - `weather`: `units` = `c` (default) or `f`.
  - `sysmon`: `metrics` = comma list of `cpu`, `ram`, `gpu`, `disk`, `net` (default `cpu,ram,gpu`; Settings offers presets).
  - `worldclock`: `cities` = comma list of up to three of `tokyo`, `london`, `new-york`, `berlin`, `paris`, `sydney`, `los-angeles`, `utc` (default `tokyo,london,new-york`; Settings offers presets).
  - `timers`: `minutes` = default timer length 1 to 180 (default `5`; Settings offers 1, 3, 5, 10, 15, 30, 60) and `pomodoro` (default `25`).
  - `clock`: `showDate` and `showSeconds` (`on`/`off`). `weather`: `showLocation`, `showFeelsLike`, `showCondition`. `media`: `showArtist`, `progressBar`, `transport`. `sysmon`: `labels`. `volume`: `showPercent`, `muteOnClick`. `worldclock`: `format`, `showDate`. `notes`, `launcher`, `bluetooth`: `showLabel`. `wifi`: `showSsid`. (D-053)
  Changing an option saves the setting and restarts the affected components. Unknown option values fall back to the defaults inside the component.

## Rules for components

- One component folder owns one component. A component folder never depends on another component folder.
- A component registers its widgets, status items, actions and live activity sources through the app's component registry in `Src/app/`. The registry is wired in M2.
- Every component can expose actions to the launcher. An action has a short verb title, an optional subtitle, an icon and a run function.
- Every component can be disabled. A disabled component unregisters its widgets, status items, actions and data sources and stops its background work.
- A component shows data only when it has real data. It never shows made-up values.
- A failing data source shows a clear error and retries with backoff. It never blocks the UI thread.
