# Lua widget examples

This folder holds the sandboxed Lua sample for dynamic-island widgets. Install
`clock-sample/` from the Settings window (Settings > Extensions > Install folder), then enable
it. The sample is not installed automatically.

## Manifest

A Lua widget is a folder with `manifest.json` and the script named in `entry.file`
(`schemaVersion: 1`, `apiVersion: 1`, `type: "controlPanelWidget"`, `entry: {"kind": "lua",
"file": "main.lua"}`). See `Docs/Widgets-and-Extensions.md` for every field.

## Sandbox

- Only these Lua libraries are open: base (without `dofile`, `loadfile`, `load` and `require`),
  `table`, `string` (without `string.dump`), `math` and `utf8`.
- No `os`, `io`, `package`, `debug` or `coroutine`. No file, network or process access.
- Limits: 16 MB of memory and 10,000,000 instructions per call. A limit stops the call and puts
  the widget in an error state; three instruction limit hits in a row disable the script until
  the extension is enabled again.
- Errors show inside the widget and go to the log. They never crash the app.

## Host API

| Call | What it does |
| --- | --- |
| `island.set{ title=, value=, detail=, symbol=, on=, slider= }` | Sets what the tile shows. `symbol` is a UTF-8 glyph or a name: `wifi`, `bluetooth`, `airplane`, `dark`, `focus`, `nightlight`, `media`, `clock`, `notes`, `timers`, `launcher`, `settings`, `calculator`, `camera`, `snip`, `volume`, `brightness`, `extension`. |
| `island.log(text)` | Writes a line to the app log. |
| `island.data(name)` | Last result of the declared data source `name` (empty string until it arrives). |
| `island.error(name)` | Error text of the data source `name` (empty when it worked). |
| `island.clock()` | Local time as `HH:MM`. |
| `island.setting(key)` | Current value of a setting declared in the manifest. |

## Script functions (all optional)

- `refresh()` runs after the script loads and when data source results arrive.
- `click()` runs when the tile is clicked.
- `slider(value)` runs while a slider drags (`value` is 0 to 1).
- `action(id)` runs a declared manifest action. Unknown ids are rejected by the host.

## Data sources

Data sources are declared in the manifest and filled by the host on a worker thread:

- `http` needs the `network` permission and a `url` (`http://` or `https://`).
- `file` needs the `files.extension` permission and a relative `path` inside the extension folder.
- `cli` runs one declared `program` with optional `args` (no shell, 10 s timeout, 64 KB output cap).
- `api` provides `volume` and `brightness` as text.

Results are read-only and capped at 64 KB. Errors land in `island.error(name)` and the log.
