# Launcher

Status: implemented in M3; centered window redesigned after M3 (D-040)

The launcher searches apps, files, settings and component actions, and it shows quick actions and shortcuts. It opens as a centered dark window, wider than tall, with the search field at the top and the result list below, like SOL (D-040). Tapping the Windows key opens it from anywhere.

## Trigger

- A tap of the Windows key (press and release without another key) opens or closes the launcher.
- Win+key combinations still go to Windows unchanged (for example Win+E, Win+D, Win+Left). For the Win-alone trigger the hook swallows the Win key-down and the key-up of a tap, so Windows never sees the tap: the Start menu does not open and the Win modifier never stays held. If another key arrives while Win is held, the hook swallows that key-down and replays the Win key-down with that key through `SendInput` (in one ordered call), so Win+key combinations still reach Windows. The real key-up and the real Win key-up then pass through normally (D-037).
- The trigger key or combo is rebindable in `settings.json` with `launcherTrigger`: `Win` (default) or a combo such as `Ctrl+Space`, `Alt+Space`, `Alt+Shift+K`. Modifiers are `Ctrl`, `Alt`, `Shift`, `Win`; the key is a letter, digit, `F1`-`F24`, `Space`, `Enter`, `Tab`, `Escape`, `Backspace`, `Delete`, arrows, `Home`, `End`, `PageUp`, `PageDown`, `Insert`, `CapsLock`, `PrintScreen`, `Pause`, `ScrollLock` or `` ` ``. A bare non-modifier key is rejected unless it is a function key (`F1`-`F24`), so a letter cannot open the launcher while typing. An invalid value logs a warning and falls back to `Win`. Combo triggers are only observed, never swallowed.
- Detection uses a low-level keyboard hook (`WH_KEYBOARD_LL`) with a 400 ms tap window. It marks a combination as soon as any other key or modifier is pressed while the trigger is down. Injected key events are ignored (the hook's own combo replay included). See `Agents/Research/launcher-and-input.md`.

## Window

- The launcher is a separate topmost window, fixed 820x500 DIP, wider than tall. It replaces the old card under the `Apps` slot in every mode. The bar, island and pill stay unchanged; notifications and the notes flyout stay cards under the line.
- It is centered on the monitor of the foreground window at open time (fallback: primary monitor), uses that monitor's DPI and is clamped to the monitor. Its top edge stays below the top line.
- It opens from the `Apps` slot, the Win trigger, or the local flags `--launcher` and `--launcher-query <text>`. It takes focus so typing goes to the search field (the window attaches to the foreground thread before it switches the foreground, so this also works from the hook). The query starts empty.
- `Esc`, a click outside the window (it loses focus), or a successful action closes it. Closing with `Esc` or a successful action returns focus to the window that had focus before, when it still exists. A click outside leaves focus on the clicked window.
- Surface: always the dark color variant, drawn as a squircle with the theme panel radius. The glass setting applies: `off` is a flat dark fill, `blur` and `liquid` use the live desktop backdrop. On the main window's monitor one captured desktop frame per glass tick feeds both the top line and the launcher; on another monitor the launcher uses a static snapshot. The window is excluded from capture in blur/liquid. If exclusion or capture fails, glass falls back to a flat dark tint.
- Motion: about 200 ms fade and a slight scale (0.94 to 1) around the center, using the theme's medium motion (clamped 160 to 280 ms) with a quadratic ease-out. It opens and closes instantly when system animations are off.

## Layout

- Search field (top 64 DIP): a small magnifier glyph on the left, the query text with an accent caret, and the placeholder `Search apps, files, settings and actions` only when the query is empty. A thin separator line spans the window below it. There is no scope label and no accent underline.
- Empty query: `Recent searches` with a clickable `Clear` (shown whenever history has entries) and up to 8 recent-search rows. Clicking a recent search fills the query. `Clear` empties recent searches and usage.
- Results below the search field: one ranked list, 9 visible rows (40 DIP each), selected row kept visible. Rows show an 18x18 DIP icon on the left, the title, an optional muted subtitle, and a muted type label (`App`, `File`, `Setting`, `Action`) at the right. The selected row has a blue rounded highlight using the theme accent. Quick action chips are gone.
- Scrolling: `Up`/`Down` move the selection and scroll the list; the mouse wheel scrolls the list and keeps the selected row visible.
- Footer (bottom 36 DIP): a failed action shows its error on the left; key hints sit on the right with key caps: `Select` `Enter`, `Secondary` `Ctrl+Enter`, `Close` `Esc`.

## Search

- One search place. No second search box.
- The scope label of M3 is no longer shown; the search still ranks and filters across all providers.

Providers (M3):

| Provider | Source |
| --- | --- |
| Apps | Win32 shortcuts (user and common Start menu `.lnk`, grouped by target: one main entry plus up to 10 shortcut entries), `App Paths` in the registry, and packaged apps from `shell:AppsFolder` launched with `IApplicationActivationManager`. |
| Files | Recent files from the Windows Recent folder (newest first, up to 60) and a file-name search over Desktop, Documents and Downloads (depth 2, up to 300 files). Both the app scan (at startup and again when the launcher opens after 60 s) and the file scan run on worker threads and post results to the UI; a slow provider never delays the others. |
| Settings | Windows settings pages (`ms-settings:` URIs). The app's own Settings panes join with the Settings window in M4. |
| Actions | The action registry: actions exposed by enabled components and, later, extensions. |

## Icons

- App and file rows show the real shell icon: extracted with `IShellItemImageFactory` from the shortcut (`.lnk`), executable, file path or `shell:AppsFolder\<AUMID>` for packaged apps, decoded to a 32x32 premultiplied BGRA image and drawn in an 18x18 DIP icon slot of the row.
- Settings and component action rows keep their Segoe Fluent Icons glyph. A row shows its type glyph while its icon loads and keeps it when no icon can be loaded.
- Icons load on a worker thread (`App` icon loader) with a pending queue, so no shell call runs on the UI thread. The app caches the decoded image by icon source and the renderer caches the Direct2D bitmap (`Renderer::draw_icon`). Icons for the top 40 results are requested when the result list changes; drawn rows request theirs on demand.

Ranking:

- Exact, then prefix name matches, then word-prefix matches, then substring and fuzzy (subsequence) matches.
- Subtitle matches count only in the lowest (fuzzy) tier, so generic subtitles (`App`, `File`, `Recent`, `Settings`) never outrank title matches.
- Usage history boosts an app or action but never beats a better match quality; it breaks ties inside one quality step.

## Actions and shortcuts

- The action registry lives in `island_launcher` (`Src/launcher/`). Components register their actions with an id, title, optional subtitle, icon glyph and run function. The app rebuilds the registry from enabled components when the launcher opens and when components change.
- Every enabled component with actions exposes them (layout helper zones, volume and brightness).
- An app shows up to 10 shortcuts (additional Start Menu shortcuts for the same target).
- An app shows up to 4 quick actions on its entry (for example `Open`, `Open file location`, `Run as administrator`). The dispatcher caps both lists at 10 and 4.
- Order: most useful first, then most used (by history).
- The icon belongs to the action. The app name or an emoji is never the icon.
- Launcher shortcuts follow the design rules in `Docs/Design.md`.

## Actions on the open launcher

- `Enter` runs the selected result. `Ctrl+Enter` runs its secondary action where one exists (for example `Run as administrator`). A click on a row runs it.
- Right-click a result row with quick actions to open a small dark menu at the pointer listing its quick actions. Clicking an item runs it; on success the launcher closes, on failure the error shows in the footer. `Esc` closes the menu first (a second `Esc` closes the launcher). A click beside the menu closes it without running the row under it. Typing closes the menu and edits the query.
- Running an action that fails shows the error on the left of the footer instead of closing the window.

## Files and data

- `%APPDATA%\dynamic-island\launcher.json` holds recent searches (up to 8) and usage counts per entry id. `Clear` in the empty-query view clears both and saves the file. History is recorded only after an action runs successfully.
- Duplicate result ids (for example a file in Recent and in Desktop) appear once; file entries use the resolved target path as id.

## Resolved open questions

- File search index source and scope: own recent-file list plus a bounded file-name scan of Desktop, Documents and Downloads (no Windows Search index).
- Rebind syntax and conflicts with Windows keys: `Settings > Shortcuts` in M4 edits `launcherTrigger`; the syntax is above. Conflicts with Windows shortcuts are advisory only, because Windows shortcuts cannot be enumerated reliably.
- Overlay dimming: the launcher is a centered dark window over the sharp desktop; there is no full-screen dim (D-040).
- Scope label: removed in D-040; the search field is minimal like SOL. Scope text remains a ranking helper in `island_launcher` (`scope_label`), not a visible UI element.
