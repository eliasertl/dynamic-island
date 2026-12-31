# dynamic-island

A standalone Windows 11 app that draws a macOS-style Dynamic Island or a top bar, with a launcher, a Control Panel flyout and a Settings window. It is written in C++20 and rendered with Direct2D and DirectComposition.

## Overview

dynamic-island sits at the top of the screen. It shows a compact line of live components and system controls, and gives fast access to apps and settings.

- **Three surface modes:** `island` (a content-sized pill that reserves a strip at the top edge), `pill` (the same pill that floats over windows) and `bar` (a full-width top bar). All show one line of components.
- **Launcher:** tap the Windows key to open a centered search window for apps, files, settings and component actions.
- **Control Panel flyout:** click the Control Panel slot or press `Ctrl+Alt+C` to open the Control Panel flyout with Wi-Fi, Bluetooth, media, sound, display, dark mode and more. The Sound tile expands to a list of playback outputs (click sets the Windows default output). Tiles can be rearranged, resized and removed in Edit Controls mode.
- **Settings window:** a native window to change the mode, glass, theme, components and their options, icon overrides, menu bar row settings, shortcuts, profiles, extensions and updates. Profiles can be exported and imported.
- **Glass modes:** `Off` (flat theme fill, no GPU effect), `Blur` (frosted blur and tint) and `Liquid Glass` (blur plus lens refraction and rim highlight). All three modes are available on every surface.
- **Built-in components:** clock, media controls, system monitor, volume and brightness, battery, weather, notes, timers, world clock, window layout helper, the launcher, Wi-Fi and Bluetooth. Wi-Fi and Bluetooth line elements open anchored cards with networks or paired devices.
- **Extensions:** sandboxed Lua widgets and native C ABI extensions, with manifests, permissions and an extension manager. A Lua sample and a native sample are in `Sdk/`.

### Status

Work in progress. The source tree is version `0.1.4`; the latest public release is [`v0.1.3`](https://github.com/eliasertl/dynamic-island/releases/tag/v0.1.3).

Not built yet:

- the dock that replaces the Windows taskbar,
- full notification replacement (the app does not replace Windows notifications yet),
- online components and accounts (calendar, inbox, RSS, To-do, OBS, VLC and others),
- desktop widgets and the installer.

## Tech stack

- **Language:** C++20 on MSVC v143 (compiler 19.40 or newer), `/W4 /WX` and `/permissive-`.
- **Platform:** Windows 11 22H2 or newer (build 22621+), Windows SDK 10.0.26100 or newer.
- **Build:** CMake 3.28+, Ninja Multi-Config, vcpkg manifest mode.
- **Rendering and UI:** the own retained toolkit `island_ui` on Direct2D 1.3, DirectWrite, WIC and DirectComposition. No XAML, WinUI or WebView2. The Liquid Glass pixel shader is compiled at build time with `fxc`.
- **System integration:** Win32, C++/WinRT, DXGI Desktop Duplication, Core Audio, SMTC media sessions and the Windows app bar API.
- **Dependencies (vcpkg manifest):** `nlohmann/json`, `spdlog`, `Catch2 v3` and `Lua 5.4`. Everything else uses Windows SDK and OS APIs.

## Quick start

Requirements: Windows 11 22H2+, Visual Studio 2022 with the v143 toolset (compiler 19.40 or newer), Windows SDK 10.0.26100+, CMake 3.28+, Ninja, and a local vcpkg clone with `VCPKG_ROOT` set.

Run from an x64 Native Tools Command Prompt for Visual Studio, with a real `ninja.exe` first on `PATH`:

```powershell
cmake --preset x64-debug
cmake --build --preset x64-debug
ctest --preset x64-debug
```

The app is `build/x64-debug/Debug/dynamic-island.exe`. Use `x64-release` for a release build. The build copies `Assets/` next to the exe. Tests use Catch2 v3 through `ctest`.

Local overrides and flags: `ISLAND_DATA_DIR` and `ISLAND_LOG_DIR` change the data and log folders. Useful flags: `--glass off|blur|liquid`, `--mode island|pill|bar`, `--launcher`, `--settings`, `--no-autostart`, `--exit-after-ms <n>` and `--glass-lab` (glass test shapes). See [Docs/Build.md](Docs/Build.md) for all flags and details.

Data is stored in `%APPDATA%\dynamic-island`; logs are in `%LOCALAPPDATA%\dynamic-island\logs`.

## Repository layout

- `Src/` - app and libraries: `app`, `core`, `platform`, `ui`, `shell`, `components`, `widgets`, `notifications`, `launcher`, `ipc`.
- `Hook/`, `Injector/` - taskbar hook and injector (the dock is not built yet).
- `Cli/` - `dynamic-island-cli`.
- `Sdk/` - sample Lua and native C ABI extensions.
- `Tests/` - unit, integration and fixture tests.
- `Assets/` - themes and bundled assets.
- `Docs/` - product and engineering documentation.
- `Agents/` - roadmap, decisions, memory and research notes.

## Documentation

- [AGENTS.md](AGENTS.md) - agent guide and working rules.
- [Docs/](Docs/) - product and engineering docs, including [Architecture](Docs/Architecture.md), [Design](Docs/Design.md), [Build](Docs/Build.md), [Testing](Docs/Testing.md), [Components](Docs/Components.md), [Launcher](Docs/Launcher.md), [Settings and Data](Docs/Settings-and-Data.md), [Theming](Docs/Theming.md), [Performance](Docs/Performance.md) and [Releases](Docs/Releases.md).
- [Agents/Roadmap.md](Agents/Roadmap.md) - milestones and scope.
- [Agents/Decisions.md](Agents/Decisions.md) and [Agents/Memory.md](Agents/Memory.md) - binding decisions and current state.

## License

MIT. See [LICENSE](LICENSE).
