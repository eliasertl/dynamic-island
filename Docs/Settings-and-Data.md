# Settings and Data

Status: refined in M4

## Two surfaces: Control Panel flyout and Settings window

The Control Panel flyout and the Settings window are different surfaces. Do not mix them.

| | Control Panel flyout | Settings window |
| --- | --- | --- |
| Opens from | The island or bar | Start menu, tray menu, or a gear button in the Control Panel flyout |
| Form | Control Panel flyout with quick toggles and rearrangeable widgets | Separate window, resizable, with panes |
| Holds | Quick toggles (Wi-Fi, Bluetooth, Night light, light/dark, airplane) and Control Panel widgets | Components, shortcuts, appearance, profiles, extension manager, updates, about (accounts join in M7) |
| Size | Grid of cells snapped to the desktop grid | Window |
| State | Rearrange by drag; layout is saved | Opens on the last used pane; window title shows the pane |

`Control Panel flyout` is the only flyout in the product. Always use that term, never "flyout" alone.

Settings window panes:

1. **Components** - enable/disable built-in components and their options (see below). The notification consent status is shown here.
2. **Accounts** - Google OAuth client, IMAP/Gmail, ICS link, to-do, RSS, other online services. Setup steps live in `Docs/Setup-Accounts.md`. **Hidden until M7**; the pane is not in the pane list yet.
3. **Shortcuts** - launcher trigger key/combo and the Control Panel flyout hotkey.
4. **Appearance** - glass mode (`off`, `blur`, `liquid`), glass strength slider, theme, mode, bar notification position, profiles, export/import. Per-monitor placement arrives with M5 (the pane says so). Dark/light follows Windows.
5. **Extensions** - extension manager: install, enable/disable, permissions, remove, errors.
6. **Updates** - version, latest release notes and the Update button (manual check only).
7. **About** - version, license, project link, performance overlay toggle, safe mode status.

Settings window behaviour (M4):

- Separate resizable `island_ui` window (edge resize, `WS_THICKFRAME`), default 860x600 DIP, centered on the primary monitor when it first opens. Closing (X or Esc) hides it; the app keeps running.
- Title shows the pane ("Settings - Appearance"). The left side lists the panes; the last used pane is stored in `settings.json` as `lastPane` and reopened next time.
- Components pane: one row per built-in component with a toggle, plus option buttons that cycle fixed choices (clock `format` 24h/12h, weather `units` c/f, sysmon `metrics` presets, worldclock `cities` presets of up to three cities, timers `minutes` 1 to 60). Options are stored in `componentOptions` and restart the affected component.
- Shortcuts pane: text fields for `launcherTrigger` and `flyoutTrigger`. Enter confirms, Esc cancels; an unparseable value is rejected (a warning is logged, no inline message), the old value stays and the field falls back to it. The flyout trigger needs a key with modifiers (for example `Ctrl+Alt+C`); the app registers it with `RegisterHotKey`.
- Appearance pane: glass mode, glass strength slider, theme previous/next picker (themes folder and shipped themes), mode island/pill/bar, bar notification position center/left/right, profile pills with New/Rename/Duplicate/Delete, Export and Import buttons.
- Extensions pane: Install (pick a `.zip` or a folder by picking its `manifest.json`), cards with name, version, type, author, description, per-extension error, permission chips (click to revoke or grant), Enable/Disable and Remove (asks first).
- Updates pane: `Check for updates` button, result message, release version and date, notes rendered as minimal Markdown (headings, bullets, paragraphs, code), `Update` button only when the installer asset exists, otherwise `No installer is available for this release.`
- About pane: version, MIT license, project link text, safe mode status (shown as off until M5) and the performance overlay toggle.

Rules:

- Opens on the last used pane. Window title shows the pane ("Settings - Appearance").
- Few settings with good defaults.
- Task options sit in the task: a component option lives in that component's settings section. A widget option lives on the widget.
- Follow Windows system settings (dark mode, contrast, animations).

## Data directory

`%APPDATA%\dynamic-island\`

| Path | Content |
| --- | --- |
| `settings.json` | App settings: mode (island/pill/bar), glass mode, theme, bar notification position, launcher and flyout triggers, enabled components, component options, extensions, last Settings pane, active profile, glass strength. |
| `layouts\` | Layouts for island, pill, bar, dock and the Control Panel flyout. `layouts\island.json`, `layouts\pill.json` and `layouts\bar.json`: each component slot has `id`, `x`, `y`, `width`, `height` in DIPs and an optional `anchor` (`left` or `right`). `layouts\controlpanel.json` (M4, version 1): `tiles` array with `id`, `col`, `row`, `w`, `h` in grid cells (4 columns, 7 default rows, up to 12 rows with extension widgets). |
| `themes\` | User theme JSON files. |
| `profiles\<name>\` | Saved profile snapshots: `settings.json`, `layouts\*.json`, `themes\*.json`. |
| `extensions\<id>\` | Installed extensions (manifest, entry script or DLL, assets). Off until enabled in Settings. |
| `widgets\` | Widget configuration and saved widget state. |
| `history.json` | Notification history. |
| `notes\` | Notes and scratchpad data (`notes\notes.json`). |
| `launcher.json` | Launcher history: `version` (1), `recentSearches` (up to 8, newest first) and `usage` (entry id to count). Cleared with the launcher's Clear button. |
| `accounts.json` | Account metadata only (no secrets: provider, account label, scopes, token reference). |

`settings.json` holds: `version` (1), `mode` (`island`/`pill`/`bar`), `glassMode` (`off`/`blur`/`liquid`), `theme` (theme name), `autostart` (default true), `performanceOverlay` (default false), `barNotificationPosition` (`center`/`left`/`right`, default `center`), `launcherTrigger` (key or combo, default `Win`, syntax in `Docs/Launcher.md`), `flyoutTrigger` (key plus modifiers, default `Ctrl+Alt+C`), `components` (object of component id to on/off; a missing component is on), `componentOptions` (object: component id -> key -> string value, for example `{"clock": {"format": "12h"}, "weather": {"units": "f"}, "timers": {"minutes": "10"}}`), `extensions` (object: extension id -> true for enabled; a missing extension is off), `extensionPermissions` (object: extension id -> permission -> `false` for revoked; a missing entry is granted), `lastPane` (last Settings pane, default `Appearance`), `activeProfile` (default `default`) and `glassStrength` (number, `-1` or missing uses the theme token, otherwise 0 to 1). Missing fields fall back to defaults. An unknown version or bad JSON is rejected; the app logs the error and keeps the last good settings (defaults on start). An empty `flyoutTrigger`, a non-string option value, a non-boolean extension entry, an `activeProfile` with path separators and a `glassStrength` outside -1..1 are rejected. Changes to the file, to `themes\<name>.json`, `layouts\<mode>.json` and `layouts\controlpanel.json` hot-reload without restart; a broken theme or layout keeps the last good one (a broken Control Panel layout falls back to the default tiles). An unparseable trigger text logs a warning and keeps the old trigger (`Win` for the launcher). Settings can be changed in the Settings window (M4) or by editing the files; `M` still cycles the mode and `E` toggles edit mode. `island` and `bar` reserve a strip at the top edge through the Windows app bar API (30 DIP for island, 28 DIP for bar); `pill` reserves nothing and floats over windows. Layout files are version 3 (one-line row); older or broken layouts are replaced by the defaults.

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
- Create snapshots the live files to a new name; rename renames the folder (and updates `activeProfile` when it was the active one); duplicate copies a snapshot to a new name; delete removes a snapshot. `default` and the active profile cannot be deleted or renamed.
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
