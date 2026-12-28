# Inspiration Analysis

Reference mod: see AGENTS.local.md. This file only describes it in general terms. Every internal detail below is marked "verify" until we read the reference source ourselves in the milestone that needs it. The mod loader, the mod repository and the mod author are not named in tracked files.

## What we know

- The reference is a C++ mod for a Windows mod loader that turns the Windows 11 taskbar into a macOS-style island and dock. It is distributed as a single source file (verify exact structure).
- The island runs in its own process, not inside `explorer.exe`. (verify)
- The dock runs inside `explorer.exe`, injected by the mod loader. (verify)
- It restyles and hides the real taskbar instead of only drawing on top. It hooks taskbar window procedures and paints over the taskbar area. (verify)
- It uses window and taskbar events (WinEvent hooks, subclassing, taskbar messages) instead of polling timers. (verify)
- It keeps the real tray icons by watching taskbar messages and moving/re-parenting the tray area instead of re-implementing tray icons. (verify)

## Features it has

- Island with a shelf for files.
- Lyrics display.
- Timer.
- Progress indicators (downloads/transfers).
- Tray icons.
- Notifier (notification display).
- Shortcut keys.
- (verify the full list and each behavior against the source in `AGENTS.local.md`)

## What we take, what we do differently

- Take: two-location model (island in a normal process, dock in `explorer.exe`), event-driven updates, tray kept from the real taskbar.
- Different: we ship a standalone app with its own installer (no mod loader), our own `island_ui` toolkit on D2D/DComp, a notification replacement based on `UserNotificationListener` with the user's consent, Lua/native extensions, themes, settings, and a watchdog with safe mode.
- Lyrics are not in our product (see `Docs/Components.md`, "Not in the product").

## What to verify

- Exact injection method the reference and its loader use into `explorer.exe`, and whether it needs admin rights.
- Which taskbar windows and messages it hooks.
- How it handles Explorer restarts and unhooking.
- How it draws the island (renderer, blur technique).
- How the tray area is preserved.
- Whether any of its code is reused. The license must allow it and the reuse must be recorded in `Agents/Decisions.md`. Default: we write our own code.

## Constraints

- The reference URL must never appear in a tracked file. Use "reference mod: see AGENTS.local.md".
- Do not name the reference's loader, repository or author in tracked files.
- No code is copied from the reference unless its license allows it and a decision records it.
- Our own product rules win over the reference behavior (for example, we never fall back to native Windows banners).

## Sources

- Public sources: none for the reference itself. Related public Windows topics are listed in `win11-shell-hook.md`, `notifications.md` and `desktop-widgets.md`.
