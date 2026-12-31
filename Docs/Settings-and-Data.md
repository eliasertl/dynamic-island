# Settings and Data

Status: refined in M4

## Two surfaces: Control Panel flyout and Settings window

The Control Panel flyout and the Settings window are different surfaces. Do not mix them.

| | Control Panel flyout | Settings window |
| --- | --- | --- |
| Opens from | The island or bar | Start menu, tray menu, or a gear button in the Control Panel flyout |
| Form | Control Panel flyout with quick toggles and widgets fixed to the saved layout (no edit mode, D-046) | Separate window, resizable, with panes |
| Holds | Quick toggles (Wi-Fi, Bluetooth, Night light, light/dark, airplane) and Control Panel widgets | Components, shortcuts, appearance, profiles, extension manager, updates, about (accounts join in M7) |
| Size | 4-column grid of 72 DIP modules, 340 DIP wide, height fits content (D-045) | Window; opaque in every glass mode, preview keeps glass (D-045) |
| State | Saved layout is read at start; `Settings` footer button opens Settings | Opens on the last used pane; window title shows the pane |

`Control Panel flyout` is the only flyout in the product. Always use that term, never "flyout" alone.

Settings window panes:

Tabs across the top, left to right (D-044):

1. **Components** - one card per built-in component (D-053): enable toggle, show/hide, order up/down, minimum width, `Icon / Text / Icon + text`, icon overrides per state (glyph picker), Reset component and the component options (see below). Element settings apply to island, pill and bar together. Ends with a Layout section (`Add separator`, separators with `Remove`, `Reset layout`).
2. **Menu bar** - read-only preview and row options for the active mode: row alignment, bar thickness and top/bottom padding, element spacing, icon and text size (D-053).
3. **Accounts** - Google OAuth client, IMAP/Gmail, ICS link, to-do, RSS, other online services. Setup steps live in `Docs/Setup-Accounts.md`. **Placeholder until M7**: the tab is listed and shows that accounts arrive in M7; no account is stored yet.
4. **Shortcuts** - launcher trigger key/combo and the Control Panel flyout hotkey.
5. **Appearance** - glass mode (`off`, `blur`, `liquid`), glass strength slider, theme, theme variant (`auto`, `light`, `dark`), mode, bar notification position, profiles, export/import. Per-monitor placement arrives with M5 (the pane says so).
6. **Extensions** - extension manager: install, enable/disable, permissions, remove, errors.
7. **Updates** - version, latest release notes and the Update button (manual check only).
8. **About** - version, license, project link, performance overlay toggle, `Start with Windows` toggle, safe mode status.

Settings window behaviour (M4):

- Native standard window (`WS_OVERLAPPEDWINDOW` frame and title bar, taskbar button, Alt+Tab, not always on top; D-053), resizable, content drawn by `island_ui`, follows light/dark, default 860x600 DIP client size, centered on the primary monitor when it first opens. Closing (X or Esc) hides it; the app keeps running.
- Title shows the pane ("Settings - Appearance"). Tabs sit across the top in a horizontal strip that scrolls sideways when the window is narrow; the last used pane is stored in `settings.json` as `lastPane` and reopened next time. Keyboard: Tab and Shift+Tab move focus, arrows change segmented controls and sliders, Enter activates, Esc closes an edit field first and then the window; focus rings are always visible.
- Live preview strip under the tabs: the real surface (bar, island or pill) drawn by the real renderer with the real components, tokens and glass, scaled to fit the strip. Drag an element to reorder it (the real surface updates at once and a drop indicator marks the target), drag it past the strip edge to hide it, drag it back or click its chip under the strip to show it, click an element to select it and show its options under the strip. In a left-aligned bar, dragging across the middle moves the element to the left or right group and orders it by visual position (D-046). Changes apply and save at once (no Apply button); rows use harmonic spacing, theme tokens and one accent colour; content scrolls with fading edges; hits outside the visible scroll band are ignored.
- Components pane (D-053): one card per built-in component with title and enable toggle; per card show/hide, order up/down, minimum width, `Icon / Text / Icon + text`, icon overrides per state (searchable Segoe Fluent glyph picker with hex codepoint entry, preview and Reset) and Reset component. Options cycle fixed choices and are stored in `componentOptions`: clock (`format`, `showDate`, `showSeconds`), weather (`units`, `showLocation`, `showFeelsLike`, `showCondition`), media (`showArtist`, `progressBar`, `transport`), battery (`percent`, `detail`, `lowThreshold` 10/15/20/25/30 default 20), sysmon (`metrics`, `labels`), volume (`showPercent`, `muteOnClick`), worldclock (`cities`, `format`, `showDate`), timers (`minutes`, `pomodoro`), notes/launcher/bluetooth (`showLabel`), wifi (`showSsid`). Changing an option restarts the affected component. Icon overrides are stored in `settings.json` version 3 as `iconOverrides` (`component` -> `state` -> 4–5 hex digit codepoint) and apply to the line and the Control Panel flyout.
- Shortcuts pane: text fields for `launcherTrigger` and `flyoutTrigger`. Enter confirms, Esc cancels; an unparseable value is rejected (a warning is logged, no inline message), the old value stays and the field falls back to it. The flyout trigger needs a key with modifiers (for example `Ctrl+Alt+C`); the app registers it with `RegisterHotKey`.
- Appearance pane: glass mode, glass strength slider, theme previous/next picker (themes folder and shipped themes) with colour swatches, theme variant `Auto`/`Light`/`Dark`, mode island/pill/bar, bar notification position center/left/right, profile pills with New/Rename/Duplicate/Delete, Export and Import buttons. Delete asks for confirmation; deleting the active profile switches to `default` first, then removes the old profile.
- Menu bar pane (D-053): read-only preview and row settings: row alignment (Left/Centre/Right, bar only; island and pill keep the row centred), bar thickness (20 to 56 px at 100 %), top and bottom padding (0 to 16 px at 100 %), element spacing (4, 8, 12 or 16 px), icon size (12, 16 or 20 px) and text size (11 to 14 px, 0 = theme). The element list and preview editing are removed; element order, show/hide, label mode and minimum width live in the Components pane. Layout files are version 5 (`textOnly`, `wifi` and `bluetooth` before `controlpanel`; older files migrate). Element changes apply to all three layout files (`island`, `pill`, `bar`) together. Every change saves at once.
- Extensions pane: Install (pick a `.zip` or a folder by picking its `manifest.json`), cards with name, version, type, author, description, per-extension error, permission chips (click to revoke or grant), Enable/Disable and Remove (asks first).
- Updates pane: `Check for updates` button, result message, release version and date, notes rendered as minimal Markdown (headings, bullets, paragraphs, code), `Update` button only when the installer asset exists, otherwise `No installer is available for this release.`
- About pane: version, MIT license, project link text, safe mode status (shown as off until M5), the performance overlay toggle and the `Start with Windows` toggle (`autostart`).
- Components pane rows: option cycle buttons (for example `Format: 24h`) sit left of the toggle; the whole row is focusable and the slider/row controls show readouts.
- UI redesign (D-044): the old left sidebar is gone; the window uses tabs, the live preview strip, titled sections with per-row descriptions and harmonic spacing. Changes still save immediately to `settings.json` and `layouts\<mode>.json`. Hidden elements stay listed in the Menu bar pane. The old direct edit mode on the surface itself (`E`, the `--edit` flag and its toolbar/drag/resize shortcuts) is removed (D-046); all layout editing happens in Settings > Menu bar and the preview strip.

Rules:

- Opens on the last used pane. Window title shows the pane ("Settings - Appearance").
- Few settings with good defaults.
- Task options sit in the task: a component option lives in that component's settings section. A widget option lives on the widget.
- Follow Windows system settings (dark mode, contrast, animations).

## Data directory

`%APPDATA%\dynamic-island\`

| Path | Content |
| --- | --- |
| `settings.json` | App settings (version 3): mode (island/pill/bar), glass mode, theme, bar notification position, launcher and flyout triggers, enabled components, component options, icon overrides, extensions, last Settings pane, active profile, glass strength. |
| `layouts\` | Layouts for island, pill, bar, dock and the Control Panel flyout. `layouts\island.json`, `layouts\pill.json` and `layouts\bar.json` (version 4, D-044): each component slot has `id`, `x`, `y`, `width`, `height` in DIPs and optional `anchor` (`left` or `right`), `minWidth`, `hidden`, `iconOnly`, `separator`; the layout adds `rowAlign` (`left`/`center`/`right`, default `left`), `barHeight` (20 to 56, default 28), `barPadding` (0 to 16, default 0), `rowGap` (0 to 24, default 4), `iconSize` (8 to 28, default 14) and `textSize` (0 to 24, 0 = theme). Version 1 to 3 files migrate with defaults equal to the old look (old slots keep their order; `x`/`width` are rewritten to the packed row when the layout is arranged). `layouts\controlpanel.json` (M4, version 2, D-044): `tiles` array with `id`, `col`, `row`, `w`, `h` in grid cells (4 columns, 7 default rows, up to 12 rows with extension widgets). Version 1 files migrate: `launcher` becomes `apps`, `clock` becomes `worldclock`, the removed tiles (Airplane, Night light, Snipping Tool, Camera, Settings) are dropped, the new default tiles fill the gaps, known tiles move to their old cell when the canonical size fits there and unknown extension tiles are kept. Each layout slot in `island.json`, `pill.json` and `bar.json` also accepts optional `minWidth`, `hidden`, `iconOnly` and `separator` (separators cannot be hidden or icon-only). Extension tiles join a new default Control Panel layout only; a removed tile stays removed and can be added back from the gallery. |
| `themes\` | User theme JSON files. |
| `profiles\<name>\` | Saved profile snapshots: `settings.json`, `layouts\*.json`, `themes\*.json`. |
| `extensions\<id>\` | Installed extensions (manifest, entry script or DLL, assets). Off until enabled in Settings. |
| `widgets\` | Widget configuration and saved widget state. |
| `history.json` | Notification history. |
| `notes\` | Notes and scratchpad data (`notes\notes.json`). |
| `launcher.json` | Launcher history: `version` (1), `recentSearches` (up to 8, newest first) and `usage` (entry id to count). Cleared with the launcher's Clear button. |
| `accounts.json` | Account metadata only (no secrets: provider, account label, scopes, token reference). |

`settings.json` holds: `version` (2; version 1 files migrate to 2), `mode` (`island`/`pill`/`bar`), `glassMode` (`off`/`blur`/`liquid`), `theme` (theme name), `themeVariant` (`auto`/`light`/`dark`, default `auto`; the Dark Mode tile writes `light`/`dark`), `autostart` (default true), `performanceOverlay` (default false), `barNotificationPosition` (`center`/`left`/`right`, default `center`), `launcherTrigger` (key or combo, default `Win`, syntax in `Docs/Launcher.md`), `flyoutTrigger` (key plus modifiers, default `Ctrl+Alt+C`), `components` (object of component id to on/off; a missing component is on), `componentOptions` (object: component id -> key -> string value, for example `{"clock": {"format": "12h"}, "weather": {"units": "f"}, "timers": {"minutes": "10"}}`), `extensions` (object: extension id -> true for enabled; a missing extension is off), `extensionPermissions` (object: extension id -> permission -> `false` for revoked; a missing entry is granted), `lastPane` (last Settings pane, default `Appearance`), `activeProfile` (default `default`) and `glassStrength` (number, `-1` or missing uses the theme token, otherwise 0 to 1). Missing fields fall back to defaults. An unknown version or bad JSON is rejected; the app logs the error and keeps the last good settings (defaults on start). An empty `flyoutTrigger`, a non-string option value, a non-boolean extension entry, an `activeProfile` with path separators and a `glassStrength` outside -1..1 are rejected. Changes to the file, to `themes\<name>.json`, `layouts\<mode>.json` and `layouts\controlpanel.json` hot-reload without restart; a broken theme or layout keeps the last good one (a broken Control Panel layout falls back to the default tiles). An unparseable trigger text logs a warning and keeps the old trigger (`Win` for the launcher). Settings can be changed in the Settings window (M4) or by editing the files; `M` still cycles the mode. Direct edit mode is removed (D-046). `island` and `bar` reserve a strip at the top edge through the Windows app bar API (30 DIP for island; bar height plus two times the bar padding for bar, 28 DIP default); `pill` reserves nothing and floats over windows. Layout files are version 4; versions 1 to 3 migrate by defaults, and a broken or unknown-version file keeps the last good layout and logs the error. An invalid `themeVariant` is rejected.

`%LOCALAPPDATA%\dynamic-island\`

| Path | Content |
| --- | --- |
| `logs\` | Rolling log files (spdlog). |
| `cache\` | Weather, feed and icon caches (`cache\weather.json` in M2), safe to delete. |
| `api-token` | Token for the local HTTP notification API (draft location, fixed in M6). |
| `updates\` | Downloaded installers (`dynamic-island-Setup-<version>.exe`), written only when the user clicks Update. |
| `crash-flag` | Marker that makes the next start enter safe mode. |

Secrets: Windows Credential Manager only. Tokens (OAuth access and refresh tokens, IMAP app passwords) are stored under a `dynamic-island` target prefix. They are never written to JSON files and never committed.

## Profiles

M4 model (`island::core` in `Src/core/profiles.*`):

- A profile is a named snapshot of the data root: `settings.json`, `layouts\*.json` and `themes\*.json`, stored in `profiles\<name>\`. The snapshot includes layout, theme, enabled components, component options, extensions and mode.
- `default` is the live root files; it gets a snapshot folder when the first switch away from it happens. `profiles\` also lists any other valid profile folder.
- Profile names: 1 to 40 characters, letters, digits, space, `-` and `_`.
- Switching to another profile first snapshots the live files into the outgoing profile's folder (`profiles\<current>\`, including `default`), then restores the target's snapshot into the data root and writes `activeProfile`.
- Create snapshots the live files to a new name; rename renames the folder (and updates `activeProfile` when it was the active one); duplicate copies a snapshot to a new name; delete removes a snapshot. `default` cannot be deleted or renamed; the active profile cannot be deleted in core, so Settings asks for confirmation and switches to `default` before deleting it (the active profile can be renamed).
- Profiles can be switched, created, renamed, duplicated and deleted in Settings > Appearance. A profile switch reloads settings, layouts and theme.
- Accounts and secrets are not part of a profile and are never exported.

## Export and import

- Export writes a stored (uncompressed) zip: `settings.json`, `layouts\*.json`, `themes\*.json` and the active profile's snapshot (under `profiles\<name>\`). Import rejects compressed zip entries with a clear error.
- Secrets, OAuth tokens and account credentials are never exported. After import the user reconnects accounts.
- Import first validates every file (`inspect_profile_zip`): settings version, layout versions and theme files. A bad or unknown version returns a clear error and nothing is written.
- Import never overwrites the current data without a confirmation dialog; the dialog names the profile in the zip.
- Import restores settings, layouts, themes and the saved profile snapshot. The local `activeProfile` name is kept.
- In the app: Export and Import live in Settings > Appearance next to Profiles, using the system file dialogs.

## Update button

- Lives in Settings > Updates.
- Shows the latest GitHub release of `eliasertl/dynamic-island`: version, date and notes (rendered as minimal Markdown: headings, bullets, paragraphs, code blocks; inline `**` and backticks are stripped).
- Checks are **manual only** (D-042): a check runs only when the user clicks `Check for updates`. There is no startup check and no daily or timer check.
- `Update` appears only when the release has the asset `dynamic-island-Setup-<version>.exe`. Clicking it downloads the installer to `%LOCALAPPDATA%\dynamic-island\updates\`, checks that the file is at least 100 KB, then starts it with `ShellExecuteW`.
- If the release has no installer asset, the panel shows the notes and says `No installer is available for this release.` The portable zip is never offered by the Update button. Before M8, releases carry the portable zip only, so this message is the normal state.
- Network and download errors are shown in the pane and do not block the Settings window. Nothing is shown outside the settings click; there are no update popups.
- Nothing installs silently. The user clicks Update; the installer starts and the user finishes it.
- The update flow and versioning rules are in `Docs/Releases.md`.

## Safe mode

- After a crash, the next start runs without the hook and without extensions.
- Settings shows a clear banner: safe mode is on, with buttons to turn the hook and extensions back on.
- Turning them back on clears the crash flag. The user is told what will happen.
