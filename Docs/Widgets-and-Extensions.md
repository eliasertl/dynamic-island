# Widgets and Extensions

Status: draft for M0 - refined in the milestone that implements it

A widget is a self-contained visual unit with live data. An extension is an installable add-on the user adds later. Components and extensions can both provide widgets.

## Extension types

| Type | What it adds |
| --- | --- |
| Component | A new component with its own widgets and actions. |
| Control Panel widget | A widget of its own type for the Control Panel flyout. |
| Desktop widget | A widget that lives on the desktop below normal windows (M8). |
| Notification adapter | Reads notifications from an app that does not use Windows toasts, or adds deeper handling for an app that does. |
| Launcher actions | Actions for the launcher, optionally bound to apps. |
| App support | Deeper control for an app (for example Spotify, or more OBS/VLC control). |

Built-in components are never extensions. See `Docs/Glossary.md`.

## Manifest

Every extension and every widget has a JSON manifest. The manifest is validated before anything loads.

Draft fields (final names are fixed in M4, when the loader exists):

| Field | Purpose |
| --- | --- |
| `schemaVersion` | Manifest schema version (integer). |
| `id` | Stable reverse-DNS id, for example `com.example.clock`. Unique in the install. |
| `name`, `description`, `author` | Shown in the extension manager. |
| `version` | Extension version (SemVer). |
| `apiVersion` | Host API version the extension targets. A mismatch refuses to load with a clear error. |
| `type` | One of the extension types above. |
| `entry` | `{"kind": "lua", "file": "main.lua"}` or `{"kind": "native", "file": "plugin.dll", "abi": 1}`. |
| `sizes` | Widget sizes: `small`, `medium`, `large`, only those that add value. |
| `permissions` | Requested permissions (see below). |
| `dataSources` | Declared sources: type (`http`, `cli`, `file`, `api`) and name. |
| `actions` | Declared actions: id, title, optional subtitle, icon. |
| `settings` | Simple settings schema shown in the Settings window. |

A bad manifest shows a clear error naming the file, the field and the problem. The extension does not load; other extensions keep working.

## Lua path (JSON manifest + optional Lua 5.4)

- Lua 5.4 is embedded. No `os`, `io`, `package`, `debug`, `dofile`, `loadfile`, `load` or FFI.
- The sandbox exposes only the host API table: widget drawing, data sources, actions, settings and logging.
- Memory limit per extension and a per-call instruction limit: a slow or runaway script is stopped and reported; it never blocks a frame.
- No direct network, file or process access. Network goes through host data sources (HTTP) with timeouts. File access is limited to the extension's own folder, read-only, if the permission is granted.
- Widget drawing uses the host's squircle, token and layout primitives. A script cannot draw raw pixels outside its rectangle.
- Errors in a Lua widget show an error state inside the widget and log the error. They do not crash the app.
- Example and API notes live in `Sdk/lua/`.

## Native path (versioned C ABI)

- A native DLL with a versioned C ABI. The header lives in `Sdk/cpp/`. The placeholder sample plugin lives in `Sdk/cpp/`.
- Only plain C types cross the boundary: integers, pointers, UTF-8 strings, opaque handles. No C++ classes, no STL, no exceptions.
- The ABI has a numeric version. The host refuses a DLL with a different ABI version and reports it.
- Host allocates and frees strings and buffers; the plugin never frees host memory. Plugin memory is freed by the plugin.
- Calls into the plugin happen on the UI thread only when the API says so (draw). Everything else runs on worker threads.
- Host provides the same widgets, data sources, actions and permissions as the Lua path.
- A native DLL runs in the app process with the user's rights. The extension manager shows that clearly before enabling it. Safe mode never loads extensions.

## Data sources

- Types: `http` (via WinHTTP), `cli` (spawn a declared program, capture output), `file` (declared file), `api` (host-provided, for example media or battery).
- Every source has a timeout. Draft defaults: 5 s connect, 10 s total for HTTP; 10 s per CLI call. They are fixed in M4.
- Sources run off the UI thread. Results are cached and delivered as events. No polling when the widget is hidden or idle.
- A source fails with a message that the widget can show. Retry uses backoff and stops while the widget is hidden.
- The manifest declares which programs may be run with `cli`. A cli source runs only a declared program, with no shell.

## Permissions

- Permissions are declared in the manifest and shown to the user when the extension is installed or enabled.
- Permission groups (draft): `network`, `files.extension`, `files.user`, `clipboard.read`, `notifications.send`, `calendar`, `media`, `settings.read`.
- A call that needs a missing permission fails with a clear error. The extension keeps running without that feature.
- The user can revoke a permission in the extension manager; the extension reloads without it.

## Actions

- Every action has an id, a short verb title, an optional subtitle, an icon and a run function.
- The action registry (`Src/launcher/` in M3, used by widgets from M4) lists actions from components and extensions.
- An action that fails returns an error message. It never crashes the host.
- Up to 10 shortcuts per app and up to 4 quick actions are the launcher's limits (`Docs/Launcher.md`).

## Install, update and remove

- An extension is a folder or a zip with a manifest at its root.
- Install from the Settings window extension manager: choose a folder or zip. The manifest is validated; permissions are shown; the user confirms.
- Installed extensions live in `%APPDATA%\dynamic-island\extensions\<id>\`. A zip is unpacked there. Nothing runs from the zip.
- Update: install over the same id after validation. Remove: unload, then delete the folder; user settings for the extension are kept unless the user removes them too.
- Extensions are never downloaded or enabled silently.

## Open questions

- Final manifest field names and API version number. Owner: M4.
- Exact memory and instruction limits for Lua. Owner: M4.
- Whether extensions can be disabled per profile (planned: yes). Owner: M4.
