# Glossary

Status: refined in M1

Terms used across the repository. Use these words exactly.

| Term | Meaning |
| --- | --- |
| component | A built-in feature that ships with the app (for example clock, media, sysmon). Components can be disabled. Built-ins are never called extensions. |
| extension | An installable add-on the user adds later: new components, notification adapters, launcher actions, Control Panel widgets, desktop widgets or deeper app support. |
| widget | A self-contained visual unit with its own data source that shows live information. Comes as a built-in component or a Control Panel widget, and as desktop widgets later. |
| island mode | The Dynamic Island look: a compact pill at the top centre that expands and changes shape for notifications and activity and floats over windows. |
| pill mode | The same pill as island mode, but it reserves its strip at the top edge so maximized windows stop below it. |
| bar mode | A full-width top bar look. Notifications drop down below the bar at centre, left or right. |
| dock | Our taskbar replacement. Drawn inside `explorer.exe` by `island-hook.dll`. |
| hook DLL | `island-hook.dll`, loaded into `explorer.exe` of the same user. Hides the taskbar, draws the dock and keeps tray icons. |
| Control Panel flyout | The panel that opens from the island or bar. Holds quick toggles and rearrangeable widgets. This is the only flyout; never call it "flyout" alone. |
| Settings window | The separate window for components, accounts, shortcuts, appearance, profiles, extensions, updates and about. |
| profile | A named set of settings (layout, theme, enabled components) that can be switched and exported/imported. |
| theme | A JSON file of design tokens (colors, radii, spacing, glass tint and strength). Hot-reloads. |
| action | Something a component or extension can do, exposed to the launcher and to widgets. |
| adapter | A per-app notification or data connector for an app that does not use Windows toasts or has no standard interface. |
| shelf | The file shelf / drop zone for dragging files onto the island or bar. |
| data source | Where a widget or component gets live data: Windows API, HTTP, CLI, file or extension code. |
| safe mode | The start mode after a crash: the app runs without the hook and without extensions until the user turns them back on. |
| squircle | A superellipse with continuous curvature. Every rounded shape in our UI is a squircle, never a plain circular arc. |
| desktop grid | The live Explorer desktop shortcut grid: icon size, spacing and DPI. Widgets snap to it cell for cell. |
| glass mode | One setting with three values: `off`, `blur`, `liquid` (Liquid Glass). |
| live activity | A compact ongoing-task display (download, transfer, timer, recording, media) with compact, minimal and expanded forms. |
| sparse MSIX | A signed package with package identity that runs an unpackaged exe and gives it access to WinRT APIs that need identity (notifications). |
| Win+key tap | Pressing and releasing the Windows key alone. Opens the launcher. Win+key combinations still go to Windows. |
