# Repo Layout

Status: refined in M4

This file maps every folder in the repository and says who owns it. Every folder exists from M0. Empty folders hold a `.gitkeep` file until the first real file lands.

## Tree

```
dynamic-island/
  AGENTS.md                 committed agent guide
  AGENTS.local.md           LOCAL ONLY - gitignored, never committed
  README.md  LICENSE  .gitignore  .editorconfig  .clang-format  VERSION
  CMake/                    CMake helpers, version header template, vcpkg triplet overlay
  Src/
    app/                    exe entry: startup, single instance, autostart, watchdog, tray; launcher,
                            Control Panel flyout (control_panel.*) and Settings window (settings_window.*)
    core/                   config, paths, logging, JSON helpers, events, version, profiles (profiles.*)
    platform/win/           Win32/COM wrappers: D2D/DComp, DWM, shell, WinHTTP, credentials, WinEvent
    ui/                     island_ui toolkit: windows, renderer, layout, animation, controls, effects
    shell/                  island mode, bar mode, dock client, notification overlay, Control Panel
                            flyout grid model (control_panel.*)
    components/             one folder per built-in component (clock, media, sysmon, volume, tray,
                            clipboard, battery, obs, vlc, weather, notes, timers, layout, calendar,
                            inbox, rss, todo, shelf, sensors, worldclock, toggles, focus, recording,
                            transfers, nowplaying, launcher)
    widgets/                manifest, data sources (HTTP/CLI/file/API), sandboxed Lua host, native C ABI
                            host, extension manager, permissions, update check/download (M4)
    notifications/          listener adapter, suppression, own API, adapters, history
    launcher/               Win-key tap detection, search providers, ranking, actions
    ipc/                    protocol, named pipe, shared memory
  Hook/                     island-hook.dll source: injection entry, taskbar hooks, dock drawing
  Injector/                 injection library used by the app
  Sdk/
    lua/                    Lua widget sample (clock-sample) + API notes; not pre-installed
    cpp/                    C ABI header (island_extension.h) + native sample plugin; not pre-installed
  Cli/                      dynamic-island-cli source
  Packaging/msix/           sparse package manifest + assets (identity for notifications)
  Packaging/installer/      installer script (M8)
  Tools/                    bump-version.py, format.sh, benchmark scripts
  Tests/                    unit/ integration/ fixtures/
  Assets/                   icons, fonts, default themes, placeholders
  Agents/
    Decisions.md  Memory.md  Roadmap.md
    Research/               inspiration-analysis.md win11-shell-hook.md notifications.md
                            rendering-and-glass.md widgets-and-extensions.md
                            launcher-and-input.md desktop-widgets.md accounts-and-updates.md
                            apple-hig.md
  Docs/
    Architecture.md Repo-Layout.md Design.md Components.md Widgets-and-Extensions.md
    Notifications.md Launcher.md Theming.md Settings-and-Data.md Performance.md Build.md
    Testing.md Releases.md Setup-Accounts.md Glossary.md
  Scripts/                  dev helper scripts
```

## Ownership rules

- One target owns each folder. `Src/core` builds `island_core` (including profiles in `Src/core/profiles.*`), `Src/platform` builds `island_platform`, `Src/ui` builds `island_ui`, `Src/shell` builds `island_shell` (surface geometry and the Control Panel grid model), `Src/components` builds `island_components` (one folder per built-in component, including `controlpanel`), `Src/launcher` builds `island_launcher` (M3: trigger, key hook, action registry, search providers, ranking, history), `Src/widgets` builds `island_widgets` (M4: manifest, Lua/native hosts, extension manager, updates), `Src/ipc` builds `island_ipc`. `Src/notifications` builds its lib with M6. `Src/app` builds `dynamic-island.exe` (entry, launcher window, Control Panel flyout, Settings window). `Hook/` builds `island-hook.dll` and `island_hook_core`. `Injector/` builds the injection library. `Cli/` builds `dynamic-island-cli.exe`. The two sample extension DLLs (`island_sample_extension`, `island_bad_abi_extension`) build from `Sdk/cpp/sample-extension/` and `Tests/fixtures/native-bad-abi/` into `build/<preset>/samples/`.
- The dependency rule from `Docs/Architecture.md` is binding: `core` depends on nothing internal, `platform` on `core`, `ui` on `core` + `platform`, feature libs on `core` + `platform` + `ui`, `app` wires everything, and `Hook/` never depends on `ui` or feature libs.
- `Src/shell/` holds surfaces only. Business logic for a component lives in `Src/components/<name>/`.
- `Src/components/<name>/` owns one built-in component. A component folder does not depend on another component folder. Shared helpers go in `core`, `platform` or `ui`.
- `Hook/` and `Injector/` are security-sensitive. Keep them small. No feature logic and no third-party parser in `Hook/`.
- `Tests/unit/` mirrors the target folder it tests. `Tests/fixtures/` holds small sample data (configs, manifests, theme JSON). `Tests/integration/` holds multi-target tests only.
- `Agents/` holds process memory, decisions, roadmap and research notes. `Docs/` holds binding product and engineering documentation.
- `Docs/Design.md`, `Docs/Architecture.md` and `Docs/Performance.md` are binding. A change to a binding rule needs a new entry in `Agents/Decisions.md` and the owner's agreement.
- `Assets/` holds only files that ship or seed the app (icons, fonts, default themes, placeholders). No user data.
- `Tools/` and `Scripts/` hold local development helpers. They never run in CI, because there is no CI.

## What is never committed

- `AGENTS.local.md` (local notes, inspiration link).
- `.freebuff/` (editor state).
- Build output (`build/`, `out/`, `vcpkg_installed/`, `.vs/`, `*.user`).
- Secrets (`*.pem`, `*.key`, `.env`, anything from a credential store).
- Logs.

`.gitignore` enforces this list. `git ls-files` must never show `AGENTS.local.md`.
