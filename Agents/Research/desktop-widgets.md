# Desktop Widgets

Research notes for M8 (and the grid read in M2). Reference mod: see AGENTS.local.md.

## What we know

- Desktop widgets are live surfaces below normal windows, on top of the Explorer desktop and its icons, on the live Explorer shortcut grid.
- The desktop icons are hosted in `SysListView32` inside `SHELLDLL_DefView` inside a `WorkerW`/`Progman` window. The live grid (icon size, spacing, DPI) can be read from that ListView (`LVM_GETITEMPOSITION`, `LVM_GETITEMSPACING`, `LVM_GETITEMRECT`, or the `BIF_ICONSPACING` / `FOLDER` settings via `SHGetSetSettings` / `IShellView`). Verify exact reads in M2 for the grid tokens and in M8 for snapping.
- "Below normal windows, above the desktop icons": options:
  - A top-level window placed just above `SHELLDLL_DefView` in the z-order and kept there by a WinEvent hook / `SetWindowPos` on foreground changes.
  - Drawing inside a `WorkerW` behind the icon ListView (behind icons, not what we want).
  - A child of `Progman`/`WorkerW` painted behind the ListView (behind icons too).
  - Raising above the icon ListView and having the ListView ignore our region (click-through via `WS_EX_TRANSPARENT` except on widgets).
- Click-through: `WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE` and hit-testing via `WM_NCHITTEST` returning `HTTRANSPARENT` outside widget rectangles. Desktop icon selection rectangle and rubber-band selection should still work.
- Snap: one widget cell equals one desktop grid cell. Read icon size and spacing at runtime, react to `WM_SETTINGCHANGE` (`SPI_SETICONMETRICS`, `SPI_SETWORKAREA`), display changes and DPI changes.
- "Show desktop" (`Win+D`) and "Peek" minimize or hide windows; Explorer raises the desktop above normal windows in some flows. Our widgets must stay attached to the desktop layer.

## What to verify (M8)

1. Z-order technique that survives Explorer restart, task view, virtual desktop switch and show-desktop.
2. How the desktop grid is read reliably on 22H2+ (icon size, spacing, padding, DPI, per monitor) and how it changes live.
3. Hit-testing and input: clicking a widget must not deselect icons, and rubber-band selection must not start on a widget.
4. Per-monitor grids and DPI changes; coordinates in the right space.
5. Interaction with the desktop context menu and wallpaper (`WorkerW` changes with dynamic wallpapers).
6. Whether hooks into Explorer are needed (avoid if possible; prefer z-order and WinEvents from the app process).
7. Performance: widgets on the desktop are always visible; idle redraw rules must hold (no redraws when nothing changes).

## Constraints

- M8 or later. Do not build before M8.
- Snap cell for cell to the live desktop grid; no half cells.
- Squircles everywhere, same tokens and glass mode as other surfaces.
- Widgets live below normal windows and never steal input outside their own rectangles.
- No polling; event-driven updates.
- Safe mode: desktop widgets are off in safe mode (no extensions loaded).

## Sources

- Microsoft Learn: `SysListView32` / `LVM_GETITEMSPACING`, `LVM_GETITEMPOSITION`, `WM_NCHITTEST`, `HTTRANSPARENT`, `SetWindowPos`, `WM_SETTINGCHANGE`, per-monitor DPI awareness.
- Microsoft Learn: desktop window classes (`Progman`, `WorkerW`, `SHELLDLL_DefView`) and "show desktop" behavior.
- Raymond Chen, "The Old New Thing" (public blog): z-order and desktop window articles.
- Reference mod: see AGENTS.local.md.
