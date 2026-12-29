# Settings and Data

Status: refined in M3

## Two surfaces: Control Panel flyout and Settings window

The Control Panel flyout and the Settings window are different surfaces. Do not mix them.

| | Control Panel flyout | Settings window |
| --- | --- | --- |
| Opens from | The island or bar | Start menu, tray menu, or a gear button in the Control Panel flyout |
| Form | Control Panel flyout with quick toggles and rearrangeable widgets | Separate window, resizable, with panes |
| Holds | Quick toggles (Wi-Fi, Bluetooth, Night light, light/dark, airplane) and Control Panel widgets | Components, accounts, shortcuts, appearance, profiles, extension manager, updates, about |
| Size | Grid of cells snapped to the desktop grid | Window |
| State | Rearrange by drag; layout is saved | Opens on the last used pane; window title shows the pane |

`Control Panel flyout` is the only flyout in the product. Always use that term, never "flyout" alone.

Settings window panes:

1. **Components** - enable/disable built-in components and open each component's options. The notification consent status is shown here.
2. **Accounts** - Google OAuth client, IMAP/Gmail, ICS link, to-do, RSS, other online services. Setup steps live in `Docs/Setup-Accounts.md`.
3. **Shortcuts** - launcher trigger key/combo, shortcuts for components and actions.
4. **Appearance** - glass mode (`off`, `blur`, `liquid`), glass strength slider, theme, dark/light, multi-monitor placement, primary monitor.
5. **Extensions** - extension manager: install, enable/disable, permissions, remove, errors.
6. **Updates** - version, latest release notes and the Update button.
7. **About** - version, license, links, performance overlay toggle, safe mode status.

Rules:

- Opens on the last used pane. Window title shows the pane ("Settings - Appearance").
- Few settings with good defaults.
- Task options sit in the task: a component option lives in that component's settings section. A widget option lives on the widget.
- Follow Windows system settings (dark mode, contrast, animations).

## Data directory

`%APPDATA%\dynamic-island\`

| Path | Content |
| --- | --- |
| `settings.json` | App settings: mode (island/pill/bar), glass mode, theme, bar notification position, launcher trigger, monitor settings, enabled components. |
| `layouts\` | Layouts for island, bar, dock and Control Panel flyout. M2 writes `layouts\island.json` and `layouts\bar.json`: each component slot has `id`, `x`, `y`, `width`, `height` in DIPs and an optional `anchor` (`left` or `right`). |
| `themes\` | User theme JSON files. |
| `profiles\` | Saved profiles. |
| `extensions\<id>\` | Installed extensions. |
| `widgets\` | Widget configuration and saved widget state. |
| `history.json` | Notification history. |
| `notes\` | Notes and scratchpad data (`notes\notes.json`). |
| `launcher.json` | Launcher history: `version` (1), `recentSearches` (up to 8, newest first) and `usage` (entry id to count). Cleared with the launcher's Clear button. |
| `accounts.json` | Account metadata only (no secrets: provider, account label, scopes, token reference). |

`settings.json` holds: `version` (1), `mode` (`island`/`pill`/`bar`), `glassMode` (`off`/`blur`/`liquid`), `theme` (theme name), `autostart` (default true), `performanceOverlay` (default false), `barNotificationPosition` (`center`/`left`/`right`, default `center`), `launcherTrigger` (key or combo, default `Win`, syntax in `Docs/Launcher.md`) and `components` (object of component id to on/off; a missing component is on). Missing fields fall back to defaults. An unknown version or bad JSON is rejected; the app logs the error and keeps the last good settings (defaults on start). Changes to the file, to `themes\<name>.json` and to `layouts\<mode>.json` hot-reload without restart; a broken theme or layout keeps the last good one. A `launcherTrigger` that is not empty text is rejected; an unparseable trigger text logs a warning and the launcher uses `Win`. M3 still has no Settings window, so the values are changed with keys (`M` cycles mode island -> pill -> bar, `E` edit mode), local flags (`--mode`, `--glass`, `--launcher`, `--launcher-query`), or by editing the files; the trigger is rebound by editing `launcherTrigger` (Settings > Shortcuts comes in M4). `island` and `bar` reserve a strip at the top edge through the Windows app bar API (30 DIP for island, 28 DIP for bar); `pill` reserves nothing and floats over windows. Layout files are version 3 (one-line row); older or broken layouts are replaced by the defaults.

`%LOCALAPPDATA%\dynamic-island\`

| Path | Content |
| --- | --- |
| `logs\` | Rolling log files (spdlog). |
| `cache\` | Weather, feed and icon caches (`cache\weather.json` in M2), safe to delete. |
| `api-token` | Token for the local HTTP notification API (draft location, fixed in M6). |
| `crash-flag` | Marker that makes the next start enter safe mode. |

Secrets: Windows Credential Manager only. Tokens (OAuth access and refresh tokens, IMAP app passwords) are stored under a `dynamic-island` target prefix. They are never written to JSON files and never committed.

## Profiles

- A profile is a named set of settings: layout, theme, enabled components, mode and monitor placement.
- Profiles can be switched, created, renamed, duplicated and deleted in Settings.
- The active profile is stored in `settings.json`.
- Extensions can be disabled per profile.
- Accounts and secrets are not part of a profile and are never exported.

## Export and import

- Export writes a zip: settings, layout, theme, profile and component settings.
- Secrets, OAuth tokens and account credentials are never exported. After import the user reconnects accounts.
- Import validates every file and reports a clear error for a bad or unknown version. Unknown newer fields are kept or rejected with a clear message (fixed in M4).
- Import never overwrites the current data without a confirmation.

## Update button

- Lives in Settings > Updates.
- Shows the latest GitHub release of `eliasertl/dynamic-island`: version, notes and date.
- Clicking Update downloads and starts `dynamic-island-Setup-<version>.exe` from that release.
- If the release has no installer asset, the panel shows the notes and says that no installer is available. The portable zip is never offered by the Update button.
- Checks run on demand (always available), once at startup and at most once a day.
- Nothing installs silently. The user clicks Update; the installer starts and the user finishes it.
- The update flow and versioning rules are in `Docs/Releases.md`.

## Safe mode

- After a crash, the next start runs without the hook and without extensions.
- Settings shows a clear banner: safe mode is on, with buttons to turn the hook and extensions back on.
- Turning them back on clears the crash flag. The user is told what will happen.
