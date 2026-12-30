# Widgets and Extensions

Status: refined in M4 (runtime implemented in `island_widgets`; other extension types run in their milestones)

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

Fields (v1, implemented in `Src/widgets/src/manifest.cpp`):

| Field | Purpose |
| --- | --- |
| `schemaVersion` | Manifest schema version (must be 1). |
| `id` | Stable reverse-DNS id, for example `com.example.clock`. Unique in the install. |
| `name`, `description`, `author` | Shown in the extension manager. |
| `version` | Extension version (SemVer). |
| `apiVersion` | Host API version the extension targets (must be 1). A mismatch refuses to load with a clear error. |
| `type` | One of the extension types above. |
| `entry` | `{"kind": "lua", "file": "main.lua"}` or `{"kind": "native", "file": "plugin.dll", "abi": 1}`. |
| `sizes` | Widget sizes: `small`, `medium`, `large`, only those that add value. |
| `permissions` | Requested permissions (see below). |
| `dataSources` | Declared sources: type (`http`, `cli`, `file`, `api`) and name. |
| `actions` | Declared actions: id, title, optional subtitle, icon. |
| `settings` | Simple settings schema shown in the Settings window. |

A bad manifest shows a clear error naming the file, the field and the problem. The extension does not load; other extensions keep working. In the extension manager, a folder with a bad manifest is listed with its error and cannot be enabled.

## Lua path (JSON manifest + sandboxed Lua)

- Lua is embedded through vcpkg, which resolves Lua 5.5.1 (the plan said 5.4; the code guards 5.5 differences with `#if LUA_VERSION_NUM >= 505`). No `os`, `io`, `package`, `debug`, `load`, `dofile`, `loadfile`, coroutines or FFI.
- The sandbox exposes only the host API table: widget state, data sources, actions, settings and logging.
- Memory limit per extension: 16 MB. Per-call instruction limit: 10M instructions through a debug hook. A limit hit stops the call and puts the widget into an error state (reported, logged, never blocks a frame). Three consecutive limit hits disable the widget.
- No direct network, file or process access. Network goes through host data sources (HTTP) with timeouts. File access is limited to the extension's own folder, read-only, if the permission is granted.
- Widget drawing uses the host's tile: the host draws the tile (symbol, title, value, detail, tinted on-state, error state) from the widget state the script sets. A script cannot draw raw pixels outside its rectangle.
- Errors in a Lua widget show an error state inside the widget and log the error. They do not crash the app.
- Example and API notes live in `Sdk/lua/` (`Sdk/lua/clock-sample` is a working sample; it is not pre-installed).

## Native path (versioned C ABI)

- A native DLL with a versioned C ABI (version 1, `abi` field in `entry`). The header is `Sdk/cpp/island_extension.h`; the sample plugin is `Sdk/cpp/sample-extension/` (built as `plugin.dll` next to its manifest; not pre-installed).
- Only plain C types cross the boundary: integers, pointers, UTF-8 strings, opaque handles. No C++ classes, no STL, no exceptions.
- The ABI has a numeric version. The host refuses a DLL with a different ABI version and reports it.
- Host allocates and frees strings and buffers; the plugin never frees host memory. Plugin memory is freed by the plugin.
- Calls into the plugin happen on the UI thread only when the API says so (draw). Everything else runs on worker threads.
- Host provides the same widgets, data sources, actions and permissions as the Lua path.
- A native DLL runs in the app process with the user's rights. The extension manager shows that clearly before enabling it. Safe mode never loads extensions.

## Data sources

- Types: `http` (via WinHTTP), `cli` (spawn a declared program, capture output), `file` (declared file), `api` (host-provided, for example media or battery).
- Limits (M4): HTTP 5 s connect and 10 s total; CLI 10 s timeout, declared program only, no shell, output cap 64 KB; file reads are capped; `http_download` enforces a minimum and maximum size.
- Sources run off the UI thread. Results are cached and delivered as events through a posted window message. No polling when the widget is hidden or idle.
- A source fails with a message that the widget can show. Retry uses backoff and stops while the widget is hidden.
- The manifest declares which programs may be run with `cli`. A cli source runs only a declared program, with no shell.

## Permissions

- Permissions are declared in the manifest and shown to the user when the extension is installed or enabled (permission chips on the extension card in Settings > Extensions).
- Permission groups: `network`, `files.extension`, `files.user`, `clipboard.read`, `notifications.send`, `calendar`, `media`, `settings.read`.
- A call that needs a missing permission fails with a clear error. The extension keeps running without that feature.
- The user can revoke or grant a permission in the extension manager; the change is saved in `settings.json` (`extensionPermissions`, only revoked entries are stored) and the extension reloads its data without it.

## Actions

- Every action has an id, a short verb title, an optional subtitle, an icon and a run function.
- The action registry (`Src/launcher/`) lists actions from components; extension actions and launcher actions join in a later milestone (not wired in M4).
- An action that fails returns an error message. It never crashes the host.
- Up to 10 shortcuts per app and up to 4 quick actions are the launcher's limits (`Docs/Launcher.md`).

## Install, update and remove

- An extension is a folder or a zip with a manifest at its root.
- Install from Settings > Extensions > Install: pick a `.zip` or a folder by picking its `manifest.json`. The manifest is validated before anything is written; a `.zip` is unpacked with `tar.exe` into `%APPDATA%\dynamic-island\extensions\<id>\` (nothing runs from the zip). Installing over the same id replaces the folder.
- Installed extensions are listed in the manager with name, version, type, author, description, error (if any) and permission chips. New extensions start off; Enable loads the runtime (for `controlPanelWidget` types), Disable and Remove unload it first; Remove asks for confirmation and deletes the folder. Extension settings are kept unless the user removes them too.
- A disabled or removed extension drops out of the Control Panel flyout. The manager calls `ExtensionManager::scan()` and shows bad manifests with their error.
- Extensions are never downloaded or enabled silently. Safe mode (M5) skips all extensions.

## M4 implementation status

- Loaded in the app: `controlPanelWidget` extensions. Their tile is added to the Control Panel layout at the first free cell (extension rows grow the grid up to 12 rows) and shows title, value, detail, tinted on-state and the error state; clicking calls the widget's `click`. Other types (`component`, `desktopWidget`, `notificationAdapter`, `launcherActions`, `appSupport`) are validated, installed, listed and removable, but not executed yet.
- The extension manager path is `%APPDATA%\dynamic-island\extensions`; the samples in `Sdk/lua/clock-sample` and `Sdk/cpp/sample-extension` stay in the repo and are installed from there.
- Tests cover manifest validation, the Lua sandbox limits, the native ABI check, install/remove, and release parsing/Markdown. Unit tests run the sample Lua widget and the native sample plugin.

## Resolved in M4

- Manifest field names and API version: schema version 1, host API version 1, native ABI version 1 (tables above).
- Lua limits: 16 MB memory, 10M instructions per call through a debug hook, 3 consecutive limit hits disable the widget, no coroutines.
- Per-profile extension state: the `extensions` map in `settings.json` is part of the profile snapshot, so extensions can be enabled or disabled per profile.
