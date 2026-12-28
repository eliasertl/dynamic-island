# Components

Status: draft for M0 - refined in the milestone that implements it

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

## Rules for components

- One component folder owns one component. A component folder never depends on another component folder.
- A component registers its widgets, status items, actions and live activity sources through the app's component registry in `Src/app/`. The registry is wired in M2.
- Every component can expose actions to the launcher. An action has a short verb title, an optional subtitle, an icon and a run function.
- Every component can be disabled. A disabled component unregisters its widgets, status items, actions and data sources and stops its background work.
- A component shows data only when it has real data. It never shows made-up values.
- A failing data source shows a clear error and retries with backoff. It never blocks the UI thread.
