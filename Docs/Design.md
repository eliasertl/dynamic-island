# Design

Status: refined in M3 - refined further in the milestone that implements each surface

This is the binding design guide for every surface of dynamic-island. Where the Apple HIG notes in `Agents/Research/apple-hig.md` differ from this file (for example, the three glass modes), this file wins. Numbers in this file are binding unless a later decision in `Agents/Decisions.md` changes them.

## Principles

- Calm, quiet, out of the way. The island and bar show what changed and stay hidden otherwise.
- One look on every surface: squircles, concentric radii, the same glass setting and the same theme tokens.
- State is never carried by color or motion alone. Every state has a symbol, a label or both.
- Nothing polls when idle. Surfaces redraw only when their content changes.
- Windows system settings are followed: dark/light mode, high contrast, "show animations".

## Squircles and concentric radii

- Every rounded shape in our surfaces is a superellipse squircle with continuous curvature, never a plain circular arc. This covers the island, bar, dock, panels, Control Panel flyout, notification cards, widgets, buttons, toggles and icon masks.
- True circles are allowed only for dots (status dots, badges, page dots) and radial gauges.
- Inner shapes are concentric with their container: inner radius = outer radius - padding.
- Corner radius comes from theme tokens (see `Docs/Theming.md`), not from hard-coded numbers in components.
- The squircle, its concentric radius math and the clipping mask live in `island_ui` (target `island_ui`, folder `Src/ui/`). The hook has its own small copy of the same math because it must not depend on `island_ui`.
- Icon masks clip app icons to a squircle with the same curvature.

## Harmonic grid and desktop grid

- Spacing uses a harmonic scale: 4, 8, 12, 16, 24, 32 px at 100 % scale. Every gap, padding and margin uses a step from this scale. Values scale with DPI.
- Desktop widgets read the live Explorer desktop grid at runtime: icon size, spacing and DPI. One widget cell equals one desktop grid cell. A widget snaps cell for cell and never covers half a cell.
- Control Panel widgets and every other widget grid snap to the same cell size and gaps as the desktop grid.
- When the desktop grid changes (icon size setting, resolution, DPI, monitor), the grid is re-read and widgets re-snap.

## Glass modes and scope

One setting, `glass mode`, in Settings > Appearance, with three values. Every surface follows it.

| Mode | Look | Cost |
| --- | --- | --- |
| `off` | Flat theme fill. No blur, no refraction. | No GPU effect. Always available. |
| `blur` | Basic frosted blur plus tint. | Blur only. |
| `liquid` | Blur + lens refraction near the rim + directional edge highlight and inner shadow. Two variants: `regular` for text-heavy surfaces, `clear` only over rich media. | Blur + one refraction shader pass. |

- Glass sits only on the functional layer: island, bar, dock, the Control Panel flyout, menus, notifications and widget containers. Glass never sits inside content (no glass cards inside a glass panel).
- `off` is the forced fallback. It must meet the performance budget in `Docs/Performance.md` while animating.
- `blur` and `liquid` must stay at 60 FPS minimum while animating and inside the idle budgets. While idle, glass follows desktop changes at 30 FPS or more and slows to a 2 s check when the desktop is static (D-024).
- `liquid` bends the backdrop inside a bevel band along the squircle rim (strongest at the edge, smoothly zero at the inner edge of the band; the flat interior stays unbent), shows refracted detail in the band fading into the frosted regular blur toward the center, and adds a bright soft specular rim that follows the silhouette from the top-left (light wraps around the sides, a cooler darker inner edge and soft inner shadow sit on the far side), subtle colour dispersion only inside the band, and a slightly deeper bend and softer shadow on larger shapes. If the `liquid` shader cannot be loaded, `liquid` falls back to the `blur` look (blur plus tint) and logs the reason once.
- Glass strength and tint are theme tokens.
- The `clear` variant of `liquid` is allowed only over media (for example the media player area). Text-heavy surfaces always use `regular` or `off`.

## Motion

- Short and purposeful. Motion explains where something came from or where it went.
- Interruptible: a new state can interrupt an animation at any point without a jump.
- Never the only signal for a state change (pair it with a shape, symbol or label).
- No motion on frequent actions (hover, typing, scrolling, tray icon changes).
- Layout changes animate (move, resize, expand, collapse).
- Respect the Windows "show animations" setting. When it is off, switch instantly.
- No endless decorative loops.
- Target 60 FPS minimum on integrated graphics. Only animate what is visible.

## Status items

Status items are Wi-Fi, Bluetooth, battery and similar compact indicators.

- Icon first, compact, with a state symbol for on and off.
- Essential items get space first. When space is short, less important items collapse into an overflow menu.
- Details open in a menu or a small anchored panel, not inline.
- One status item is one compact target. The minimum target size is a theme token (draft value: 24 px at 100 % scale).

## Control Panel widgets

The Control Panel flyout holds quick toggles and rearrangeable widgets of their own types (see `Docs/Settings-and-Data.md`).

- Each widget shows a symbol, a title and a value.
- On-state is tinted with the theme accent. There is a distinct symbol for on and off.
- State changes animate (short, interruptible).
- An action with duration (for example connecting to Wi-Fi) shows a progress animation while it runs.
- Widgets snap to the desktop grid cell size and gaps and can be rearranged by drag.

## Control Panel flyout (M4)

- Opens from the compact `Control Panel` line slot in island, pill and bar, or with the default hotkey `Ctrl+Alt+C` (rebindable in Settings > Shortcuts). It is a separate topmost window anchored under the line slot, clamped to the monitor, with the glass setting (off, blur, liquid) and a live backdrop; Esc, a click outside or the toggle closes it.
- Grid: 4 columns of cells, cell size and gap taken from the live desktop shortcut grid, 8 DIP padding inside the panel. Tiles are 1x1 (toggles and utilities, round), 2x1 (Wi-Fi), 2x2 (Media) or 4x1 (Display and Sound sliders); extension widget tiles are 1x1. The default tiles fill 7 rows; extension tiles add rows below row 7 up to 12 rows.
- Default tiles (like the Control Center reference, on our Windows data): Wi-Fi (2x1), Media (2x2) with previous/play-pause/next, Bluetooth, Airplane, Focus, Dark mode, Night light, Display slider (real brightness), Sound slider (real volume), then a utility row (Snipping Tool, Calculator, Clock, Camera) and a row with our own features (Timers, Notes, Launcher, Settings).
- Toggles show symbol, title and value (`On`/`Off` or a detail such as the network name); Windows APIs that are not available show `Unavailable`. Utility tiles show a centered symbol and label.
- Bottom pill button `Edit Controls` switches to rearrange mode and its label becomes `Done`. In rearrange mode a tile can be dragged: it snaps to the nearest cell, swaps with an equal-size tile when that tile fits at the old place, and otherwise snaps to the nearest free spot. The layout saves to `layouts\controlpanel.json` when the drag ends and hot-reloads; a broken file falls back to the default tiles.
- The `Settings` tile (gear) opens the Settings window; `Notes`, `Launcher` and `Timers` open those features.

## Live activities

Live activities are ongoing tasks: downloads, transfers, timers, recording, media and extension-provided tasks.

- Three forms: compact, minimal and expanded.
- In the current M2 one-line surfaces: component states (media, timers) show inline in their slots; no attached or detached activity shapes are used.
- Start only for tasks with a clear beginning and end, with a duration under 8 hours.
- Update only on change. No per-second polling when nothing changes.
- End at once when the task is done (no lingering "done" state).
- At most one main action (for example Cancel or Open). No sensitive data.

## Notifications

- Short title, clear body. The title should fit on one line at the theme's notification text size (a design goal, not a hard limit; long titles truncate with an ellipsis).
- Actions do real work. Destructive actions are last and shown in red.
- No duplicates: a repeated notification for the same item updates the shown card.
- No sensitive data in previews; message bodies are shown as generic text until revealed.
- Priority levels: `passive` (no alert, stays in history), `active` (default), `time-sensitive` (shown over DND unless the user blocks it), `critical` (always shown; reserved for alarms and similar).
- Focus / Do Not Disturb holds alerts back. Held notifications collect in history and show when Focus ends.
- All modes: the notification drops below the line as a card, centered under the pill in island and pill modes, and at the chosen position below the bar in bar mode.
- Bar mode: the notification drops down below the bar at centre, left or right, as chosen in Settings.
- Details: `Docs/Notifications.md`.

## Widgets

- Sizes: small, medium and large. A component offers only the sizes that each add value.
- Clear density. Text is never smaller than 11 px (at 100 % scale).
- Padding is 16 px from the widget edge; 11 px for tight groups (at 100 % scale).
- Content animates up to 2 s after an update, then stops.
- Reading-order alignment: the primary value aligns with the widget grid, labels align to the same start edge.
- See `Docs/Widgets-and-Extensions.md` for the manifest and data rules.

## Menus and context menus

- Short verb labels ("Open", "Hide", "Copy link").
- Most used items first.
- About three groups at most, separated by dividers. One submenu level at most.
- Context menus hide unavailable items. Normal menus (for example in the bar or a menu button) show unavailable items dimmed.
- No keyboard shortcuts in context menus. Menus opened from a menu button show shortcuts.
- Destructive items are last, in red.
- Built from `island_ui` squircle shapes, so every corner is a squircle and the glass mode applies.

## Launcher shortcuts

- Up to 10 shortcuts per app.
- Up to 4 quick actions per app, shown in the row's right-click menu (D-040).
- Each action has a short verb title and an optional subtitle (for example "New private window" / "Chrome").
- Each action has its own icon. The app name or an emoji is never the icon.
- Predictable order: most useful first, then most used (by history).
- Details: `Docs/Launcher.md`.

## Settings

- The Settings window opens on the last used pane.
- The window title shows the current pane ("Settings - Appearance").
- Few settings with good defaults. The common case needs no setup.
- Task options sit in the task: an option that belongs to a component lives in that component's settings section, an option that belongs to a widget lives on the widget.
- Follow Windows system settings: dark mode, contrast, animations.
- One pane per area: Components, Accounts (hidden until M7), Shortcuts, Appearance (glass mode, glass strength, theme, mode, bar notification position, profiles, export/import), Extensions, Updates, About.

Settings window layout (M4):

- Separate resizable window, default 860x600 DIP, centered on the primary monitor when it first opens; edge resize with the standard sizing border; the glass setting applies and it gets a live backdrop like the other windows.
- The whole window is a glass panel with the theme panel radius. A 46 DIP title band holds `Settings - <Pane>` on the left and a close button (rounded square with an X glyph) on the right. Closing hides the window; the app keeps running.
- Left side: a rounded sidebar panel with the pane list (one 34 DIP rounded row per pane, accent fill for the active pane). The content area to the right scrolls with the mouse wheel and shows a thin scrollbar when the content is taller than the window.
- Rows: label on the left (190 DIP column), control on the right. Controls: pill buttons (28 DIP), segmented controls (28 DIP), toggles (40x22 DIP track with knob and `On`/`Off` text), sliders (accent fill, knob dot), text fields (focus shows an accent underline and a caret), cards for extension entries.
- Destructive or overwriting actions ask first with a Windows message box; errors appear inline (extensions, updates) or in a message box (profile/zip operations).
- Profiles appear as selectable pills with New, Duplicate, Rename and Delete buttons and Export/Import below; the selected pill is the active profile.

## Drag and drop

- Translucent drag image that follows the pointer.
- Highlight the valid target; show no target when the drop is not valid.
- On a failed drop, animate back or fade out.
- A count badge when many items are dragged.
- Progress for slow transfers (as a live activity).
- Undo where possible.

## Search (launcher)

- One search place. There is no second search box.
- The launcher is a centered dark window, 820x500 DIP, wider than tall, on the monitor with the active window (D-040). The search field is at the top and the result list is below it. The field holds only a magnifier icon, the query text with a caret and the placeholder when empty; there is no scope label and no accent underline.
- Recent searches are shown when the query is empty, with a clickable `Clear` option.
- Results rank apps, files, settings and actions in one list with visible type labels; the selected row has a blue rounded highlight and shows no quick action chips.
- Right-clicking a result row opens a dark quick action menu at the pointer.
- Running an action that fails shows the error on the left of the footer instead of closing the window.
- Key hints sit at the right of the footer: `Select` `Enter`, `Secondary` `Ctrl+Enter`, `Close` `Esc`.
- Details: `Docs/Launcher.md`.
