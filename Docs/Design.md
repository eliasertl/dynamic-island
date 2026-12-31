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
- Other widget grids snap to the live desktop grid. The Control Panel flyout uses fixed macOS Control Center metrics instead (D-045): 4 columns of 72 DIP modules, 8 DIP gaps, a 14 DIP inset and a 340 DIP wide panel; DPI scaling comes from the window renderer.
- When the desktop grid changes (icon size setting, resolution, DPI, monitor), the grid is re-read and widgets re-snap.

## Glass modes and scope

One setting, `glass mode`, in Settings > Appearance, with three values. Every surface follows it, with two fixed exceptions (D-045): in `liquid` mode the bar uses plain `blur`, and the Settings window itself is always opaque.

| Mode | Look | Cost |
| --- | --- | --- |
| `off` | Flat theme fill. No blur, no refraction. | No GPU effect. Always available. |
| `blur` | Basic frosted blur plus tint. | Blur only. |
| `liquid` | Blur + lens refraction near the rim + directional edge highlight and inner shadow. Two variants: `regular` for text-heavy surfaces, `clear` only over rich media. | Blur + one refraction shader pass. |

- In `liquid` mode the bar (bar mode only) uses plain `blur`: desktop blur plus tint, no liquid shader, no edge refraction and no bright rim. Island and pill keep `liquid` in that mode, and the bar preview in Settings follows the same rule.
- Glass sits only on the functional layer: island, bar, dock, the Control Panel flyout, menus, notifications and widget containers. Glass never sits inside content (no glass cards inside a glass panel); the only glass inside Settings is the preview strip's own surface.
- `off` is the forced fallback. It must meet the performance budget in `Docs/Performance.md` while animating.
- `blur` and `liquid` must stay at 60 FPS minimum while animating and inside the idle budgets. While idle, glass follows desktop changes at 30 FPS or more and slows to a 2 s check when the desktop is static (D-024).
- `liquid` bends the backdrop inside a bevel band along the squircle rim (strongest at the edge, smoothly zero at the inner edge of the band; the flat interior stays unbent), shows refracted detail in the band fading into the frosted regular blur toward the center, and adds a bright soft specular rim that follows the silhouette from the top-left (light wraps around the sides, a cooler darker inner edge and soft inner shadow sit on the far side), subtle colour dispersion only inside the band, and a slightly deeper bend and softer shadow on larger shapes. If the `liquid` shader cannot be loaded, `liquid` falls back to the `blur` look (blur plus tint) and logs the reason once.
- Glass strength and tint are theme tokens.
- The `clear` variant of `liquid` is allowed only over media (for example the media player area). Text-heavy surfaces always use `regular` or `off`.

## Motion

- Short and purposeful. Motion explains where something came from or where it went.
- Interruptible: a new state can interrupt an animation at any point without a jump.
- Never the only signal for a state change (pair it with a shape, symbol or label).
- No motion on frequent actions (typing, scrolling, tray icon changes). Hover and press feedback on the Control Panel flyout (D-051) and on the line elements (D-053) is the exception: hover fades a highlight in about 150 ms without moving anything; press scales the element to about 0.96 on the flyout and about 0.94 on the line in about 100 ms and eases back on release without bounce; the action fires on release.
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

The Control Panel flyout holds quick toggles and widgets on the saved layout; `Edit Controls` in the footer enters the flyout edit mode (D-048; the bar, island and pill have no direct edit mode, D-046).

- Each widget shows a symbol, a title and a value.
- On-state is tinted with the theme accent. There is a distinct symbol for on and off.
- State changes animate (short, interruptible).
- An action with duration (for example connecting to Wi-Fi) shows a progress animation while it runs.
- Widgets sit on the saved 4-column grid and layout from `layouts\controlpanel.json`; edit mode is flyout-only (`Edit Controls`, D-048) and the bar, island and pill have no drag or edit (D-046).

## Control Panel flyout (M4)

- Opens from the compact `Control Panel` line slot in island, pill and bar, or with the default hotkey `Ctrl+Alt+C` (rebindable in Settings > Shortcuts). It is a separate topmost window anchored under the line slot, clamped to the monitor, with the glass setting (off, blur, liquid); in Blur and Liquid the background is a blur shadow that blurs the desktop behind the flyout and fades out 12 DIP on all four sides before and after the outermost tiles, with no liquid lens, panel shape, tint or rim, while Off keeps the solid theme panel (D-046). The mask gradients span the panel rect in layer coordinates with an identity mask transform, so the blur-shadow panel is opaque in the center and fades only at the 12 DIP edges (D-047 fix). Esc, a click outside or the toggle closes it.
- Grid (D-045, macOS Control Center scale): 4 columns of 72 DIP modules with 8 DIP gaps and a 14 DIP inset, so the panel is 340 DIP wide at 100 %. In Blur and Liquid, inactive tiles and the footer `Settings` button are glass through the current glass mode (`draw_squircle_glass`), flat theme panels in Off; On tiles stay solid white with blue ink and unavailable or error tiles stay flat (D-046). Shapes (D-046, D-047, D-048): every tile uses one absolute corner radius of 36 DIP (half of a 72 DIP module), clamped to half the shorter side: 1x1 tiles are true circles (exponent 2), 2x1 pills (Wi-Fi, Bluetooth, Nearby Sharing, Dark Mode, Focus) are capsules, and the 2x2 Media tile and 4x1 sliders (Display, Sound) keep 36 DIP corners with the theme exponent (extension 1x1 tiles are circles); the panel itself has no shape in Blur/Liquid because the background is the blur shadow. Extension widgets are 1x1. The grid is 4 x 7 cells by default; extension tiles add rows below row 7 up to 12 rows. The flyout always fits its content height with no scrollbar (340 x 630 DIP for the default 14 tiles at 100 %); taller layouts clamp to the monitor work area and the flyout keeps an 8 DIP edge gap.
- Default tiles (D-044, D-047, like the Control Center reference, on our Windows data): rows 1 to 3 left are Wi-Fi (SSID or `Off`), Bluetooth (`On`/`Off`) and Nearby Sharing (`Receiving`/`Off`/`On`) pills; right is the 2x2 Media tile (36 DIP corners, D-048): 48 DIP rounded track artwork from the Windows media session thumbnail top-left (fallback accent note tile), full track title, muted artist, and a plain glyph-only previous/play-pause/next row; it sits above the round Apps (launcher) and Layout (Windows snap layouts) tiles. Row 4: Dark Mode and Focus pills. Row 5: Display slider (real brightness) with a dim sun on the left and a bright sun on the right. Row 6: Sound slider (real volume) with the mute button as the only left icon (state glyphs: mute `E74F`, low `E993`, medium `E994`, high `E767`) and a round output button on the right (`E772`). Display shows a dim sun on the left whose state alpha follows brightness, with no right monitor icon. Clicking the Sound output button expands Sound in place to 4x4 (temporary, not saved, resets on close, Esc collapses) and clicking an output sets the Windows default output (`IPolicyConfig`, fallback `ms-settings:sound`) (D-053). The transition is an in-place morph of about 200 ms: the tile grows downward from 4x1 to 4x4 and its neighbours slide down, the slider with its left glyph fades out in the top 4x1 area while the output list fades in, and the output button moves from the slider row to the card header; there is no scaling and no dark veil. In the output list the left glyph is gone: the title `Sound` sits on the left and the output button on the right. Neither slider shows percent, `Muted` or `Unavailable` text. Row 7: round Notes, Timers, Calculator and World clock tiles (glyph only). Bottom row: one centered `Settings` pill; it opens the Settings window and closes the flyout (D-046).
- Toggles show symbol, title and value (`On`/`Off` or a detail such as the network name); Windows APIs that are not available keep the tile and glyphs dimmed and the Display slider shows an empty track instead of text. 1x1 utility tiles show only a centered glyph with no label (D-047). Symbol and title or value always carry the meaning; colour is never the only signal. Hover, pressed, keyboard focus, disabled and error states are visible; transitions are short and interruptible and respect the system animation setting.
- Motion and feedback (D-051): the glyph in a 40 DIP round glyph chip on a 2x1 pill is centered by its visible shape, so the gap left, right, top and bottom inside the chip is the same (chip and glyph sizes stay). Tile clicks react at once: Wi-Fi, Bluetooth, Focus and the other toggles show the new state immediately, keep the slim accent progress bar at the bottom of the tile until Windows confirms, then remove the bar (or flip back and show the error line); Wi-Fi turned on shows `On` until the network name arrives. The flyout opens by scaling from 0.94 to 1.0 around its top anchor under the Control Panel slot (the slot x position in window coordinates, clamped to the flyout width; D-053 bug fix so the growth does not come from a moving window center) and fading in (about 200 ms, ease-out); it closes by fading out and shrinking toward the same anchor (150 ms); blur shadow, tiles and footer move as one in every glass mode; a toggle during an animation reverses from the current state; with Windows "show animations" off it switches instantly. Hover fades a highlight shade in about 150 ms with no movement. Press scales the clicked element to about 0.96 in about 100 ms and eases back on release without bounce; the action fires on release, so pressing and dragging off cancels. Slider tiles do not shrink, and the slider knob grows to about 1.1 while hovered or dragged. Inner buttons (media previous/play/next, Sound mute and output) keep the tile highlight and add a small highlight of their own; pressing scales only the button.
- Sizes and colours (D-045, D-047, D-048, D-049): 40 DIP round icon chips with 28 DIP glyphs, 13 DIP semibold titles, 11 DIP values, 12 DIP footer labels, a centered round-tile glyph of 32 DIP (no label), 48 DIP media artwork with 14 DIP rounded corners, a 13 DIP semibold full track title and 11 DIP muted artist, plain glyph-only transport controls (34 DIP hit boxes, 19 DIP previous/next, 23 DIP play/pause), slider end glyphs 18 to 22 DIP with a 32 DIP round output button on Sound, and a 6 DIP slider track with a 14 DIP knob. Modules follow the glass setting: flat translucent theme-neutral gray in Off, and glass tiles in Blur/Liquid for inactive and active tiles alike (D-046, D-049). Active (On) tiles keep normal text and only show a white glyph background with a blue glyph; Dark Mode follows `themeVariant`.
- Edit mode (D-046, D-048): the flyout footer shows `Settings` and `Edit Controls`; edit mode shows `Reset`, `Settings` and `Done`. In edit mode every tile gets an accent outline frame, a 24 DIP `-` remove button and a `2x1` / `4x1` resize button on resizable pills, tiles drag to move with the existing snap/swap/free-slot rules, a two-column `Add tile` gallery lists tiles that are not on the grid, `Delete` removes and `R` resizes the focused tile, and Esc or `Done` leaves edit mode. Every change saves `layouts\controlpanel.json` and relayouts the flyout. Edit mode exists on the Control Panel flyout only. Tile errors show on a line below the footer that grows the window. `layouts\controlpanel.json` (version 2) is still read at start and a broken file falls back to the defaults; extensions join a new default layout only. Older version 1 files migrate as before. Older version 1 files migrate: `launcher` becomes `apps`, `clock` becomes `worldclock`, the dropped tiles (Airplane, Night light, Snipping Tool, Camera, Settings) are removed, known tiles keep their old cell when the canonical size fits, and unknown extension tiles are kept.
- Tile actions: Wi-Fi and Bluetooth toggle the Windows radios, Nearby Sharing opens its Windows settings page (or shows an error), Dark Mode toggles the app colour variant (Settings > Appearance, `themeVariant`), Focus toggles a Windows focus session, Apps opens the launcher, Layout sends Win+Z for the Windows snap layouts, Notes opens the notes card, Timers starts the timers component, Calculator opens `calc.exe` and World clock shows a notification with the world clock snapshot.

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

- Native standard window (D-053): `WS_OVERLAPPEDWINDOW` frame and title bar, taskbar button and Alt+Tab entry, not always on top, resizable; content stays custom-drawn `island_ui`, follows light/dark (`DwmSetWindowAttribute`), default 860x600 DIP client size, centered on the primary monitor when it first opens. The content is always opaque in every glass mode (D-045); the preview strip draws its glass over a synthetic wallpaper-like backdrop generated in the app.
- A 46 DIP title band holds `Settings - <Pane>` on the left and a close button (rounded square with an X glyph) on the right. Closing hides the window; the app keeps running.
- Left side: a rounded sidebar panel with the pane list (one 34 DIP rounded row per pane, accent fill for the active pane). The content area to the right scrolls with the mouse wheel and shows a thin scrollbar when the content is taller than the window.
- Rows: label on the left (190 DIP column), control on the right. Controls: pill buttons (28 DIP), segmented controls (28 DIP), toggles (40x22 DIP track with knob and `On`/`Off` text), sliders (accent fill, knob dot), text fields (focus shows an accent underline and a caret), cards for extension entries.
- Destructive or overwriting actions ask first with a Windows message box; errors appear inline (extensions, updates) or in a message box (profile/zip operations).
- Profiles appear as selectable pills with New, Duplicate, Rename and Delete buttons and Export/Import below; the selected pill is the active profile.

Settings window layout (M4 redesign, D-044):

- Calm single window with the tabs across the top in a horizontal strip: Components, Menu bar, Accounts, Shortcuts, Appearance, Extensions, Updates, About. The strip scrolls sideways when the window is narrow. The title reads `Settings - <Pane>`; the window opens on the last pane.
- Live preview strip below the tabs: shows the real line surface (bar, island or pill) drawn by the real renderer with the real components, tokens and glass at the same proportions, scaled to fit the strip. Its tray is an opaque raised surface; the surface itself keeps the chosen glass mode (the bar preview uses plain blur in Liquid mode) and draws it over the synthetic wallpaper-like backdrop. Drag an element to reorder it (the real surface updates at once), drag it past the strip edge to hide it, drag it back (or click its chip under the strip) to show it, and click an element to select it and see its options under the strip (icon only, hide, minimum width, move, remove for separators).
- Tab content sits below in titled sections with one short description per row and the control at the right: toggles, sliders with readouts, segmented controls, dropdowns, colour swatches, text fields and buttons. Changes apply and save at once; there is no Apply button. Spacing follows the harmonic scale, colours come from the theme tokens, and there is one accent colour. Content scrolls with fading edges at the top and bottom.
- Keyboard: Tab and Shift+Tab move through controls, arrow keys change segmented controls and sliders, Enter activates, Esc closes an edit field first and then the window. Focus is always visible.
- Appearance adds the theme variant choice Auto / Light / Dark (`themeVariant`, the Dark Mode tile follows it).
- Menu bar pane (D-053): read-only live preview and row options (row alignment left/centre/right, bar thickness, top and bottom padding in px at 100 %, element spacing 4/8/12/16, icon size and text size from harmonic steps). The element list and preview editing are removed. The bar preview includes bar thickness and top and bottom padding. Components pane (D-053): one card per component with title and enable toggle; per card show/hide, order up/down, minimum width, `Icon / Text / Icon + text`, icon overrides per state (searchable Segoe Fluent glyph picker, hex codepoint field, preview, Reset) and component options; per-element settings apply to island, pill and bar together. A Layout section at the end of the pane has `Add separator`, separators with `Remove` and `Reset layout`.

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
