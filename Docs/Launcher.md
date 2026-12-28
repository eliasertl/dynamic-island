# Launcher

Status: draft for M0 - refined in the milestone that implements it

The launcher is the full-screen overlay that opens when the user taps the Windows key. It searches apps, files, settings and actions, and it shows quick actions and shortcuts.

## Trigger

- A tap of the Windows key (press and release without another key) opens the launcher.
- Win+key combinations still go to Windows unchanged (for example Win+E, Win+D, Win+Left).
- The trigger key or combo is rebindable in Settings > Shortcuts.
- Detection uses a low-level keyboard hook with a short tap window and checks that no other key was pressed while Win was down. The hook only observes; it never swallows a combination. See `Agents/Research/launcher-and-input.md`.
- The launcher overlay opens on the monitor with focus. Esc closes it. Typing selects the search place at once.

## Search

- One search place. No second search box.
- The scope is shown (for example "Apps", "Files", "Settings", "Actions", "All").
- Empty query: recent searches, with a clear-history option.
- Results are grouped or ranked in one list with a visible type label per result.

Providers (M3):

| Provider | Source |
| --- | --- |
| Apps | Win32 shortcuts (Start menu, App Paths) and packaged apps (package/AppUserModelID enumeration) |
| Files | Recent files and a file-name search over indexed locations (scope and index source fixed in M3) |
| Settings | The app's own settings panes and Windows settings pages |
| Actions | The action registry: components and extensions |

Ranking (draft, fixed in M3):

- Exact and prefix name matches first, then word-prefix matches, then fuzzy matches.
- Usage history boosts an app or action but never beats an exact match.
- Results appear as providers answer; a slow provider never delays the others.

## Actions and shortcuts

- The action registry is owned by `Src/launcher/` (target `island_launcher`). Components and extensions register actions with an id, title, optional subtitle, icon and run function.
- Every component and extension can expose actions to the launcher. An action has an id, a short verb title, an optional subtitle, an icon and a run function.
- An app shows up to 10 shortcuts.
- An app shows up to 4 quick actions on its entry (for example "New window", "New private window").
- Order: most useful first, then most used (by history).
- The icon belongs to the action. The app name or an emoji is never the icon.
- Launcher shortcuts follow the design rules in `Docs/Design.md`.

## Actions on the open launcher

- Enter runs the selected result. Ctrl+Enter runs it as a second action where one exists (for example "Open as administrator").
- Actions from the selected result are shown in a small side strip or under the result, not in a context menu with shortcuts.
- Running an action that fails shows the error in the launcher.

## Open questions

- File search index source and scope (Windows Search index vs. own index). Owner: M3.
- Rebind syntax and conflicts with Windows keys. Owner: M3.
- Whether the overlay dims the desktop or keeps it sharp. Owner: M3 (first visual review).
