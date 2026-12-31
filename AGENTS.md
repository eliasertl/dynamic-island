# AGENTS.md

Agent guide for dynamic-island. Read this first, then the files listed below.

## What this is

dynamic-island is a standalone Windows 11 app in C++20. It draws a macOS-style Dynamic Island or a top bar, and replaces the Windows taskbar with a custom dock. It ships built-in components, installable extensions, its own notification replacement and a glass look with three modes: Off, Blur and Liquid Glass.

## How every session starts

1. Read this file.
2. Read `Agents/Roadmap.md` to find the milestone and its full checklist.
3. Read `Agents/Memory.md` (current state, open questions) and `Agents/Decisions.md` (binding decisions).
4. Read the `Docs/` file for the area you work on. `Docs/Design.md` is binding for all UI.
5. Read `Agents/Research/<area>.md` when the milestone touches that research.

The user opens a session with `Implement Milestone Mx: <title>`. `<title>` is the text after the dash in the roadmap heading (for example `Implement Milestone M3: Launcher and Windows key`). Work only on that milestone unless the user says otherwise, and finish only when every box in its checklist is ticked.

## Hard rules

- Always work on `main`. Create an experimental branch (for example `experimental/liquid-glass`) only for experimental work, and merge it back only after the owner confirms in the chat.
- The inspiration link lives only in `AGENTS.local.md`. It must never appear in a committed file. Write "reference mod: see AGENTS.local.md" instead.
- Windows 11 22H2+ only (build 22621+), Windows SDK 10.0.26100+.
- Root namespace `island::`; sub-namespaces `island::core`, `island::platform`, `island::ui`, `island::shell`, `island::components`, `island::widgets`, `island::notifications`, `island::launcher`, `island::ipc`, `island::hook`.
- License is MIT. Keep `LICENSE` unchanged.
- No secrets in the repo. Online features use the user's own OAuth client (client ID/secret entered in Settings). Tokens go to Windows Credential Manager only.
- Notifications are replaced as described in `Docs/Notifications.md`. The app must never fall back to Windows' own toast banners for its own notifications.
- The performance budget in `Docs/Performance.md` is binding. Do not raise a number without a new decision in `Agents/Decisions.md` and the owner's agreement.
- The glass mode setting has three values: Off, Blur, Liquid Glass (`liquid`). It must always be available on every surface. Off must need no GPU effect and must meet the budget.
- Built-in features are "components". Installable add-ons are "extensions". Never call built-ins extensions.
- All UI text is in English.
- Every rounded shape is a squircle (superellipse, continuous curvature, concentric inner radii). Inner radius = outer radius - padding. True circles only for dots and radial gauges. Widget grids follow the live Windows desktop shortcut grid; spacing uses the harmonic scale (4, 8, 12, 16, 24, 32 px at 100 %).
- `Control Panel flyout` is the only flyout and is always called by that full name. It is not the Settings window.
- The hook (`Hook/`, `island-hook.dll`) must not depend on `island_ui` or feature libs. It runs inside `explorer.exe` of the same user with no admin rights, and it must always restore the taskbar on stop, on Explorer restart and on crash (via the watchdog).
- Tests are few and high-value only. Write tests that catch a real regression or guard core behaviour. Delete weak or duplicate tests and unneeded code freely.
- No CI: no GitHub Actions, no workflow files. Builds, tests and releases run locally.
- A fresh reviewer agent without implementation context checks every large feature and every finished milestone before release. Fix real findings, record them in `Agents/Memory.md` (and `Agents/Decisions.md` if a decision changes), then release.
- Never commit `AGENTS.local.md`, build output or secrets.

## Stack summary

- C++20, MSVC v143 (19.40+), CMake 3.28+ with `CMakePresets.json`, Ninja Multi-Config, vcpkg manifest mode, `/W4 /WX`, `/permissive-`.
- Rendering and UI: own retained toolkit `island_ui` on Direct2D 1.3, DirectWrite, WIC and DirectComposition. No XAML, no WinUI, no WebView2. All surfaces use it, including the Settings window.
- Platform: Win32 + WIL. C++/WinRT only where WinRT is required (media sessions, notifications, focus, winrt types).
- Dependencies (keep this list short): WIL, C++/WinRT, MinHook, nlohmann/json, Lua 5.4, spdlog, cpp-httplib, Catch2 v3. The rest uses OS APIs: WinHTTP, Credential Manager, shell APIs, DXGI, DWM.
- Hooking: own injector in the app process injects `island-hook.dll` into `explorer.exe`. MinHook for detours. Named-pipe IPC plus shared memory.
- Data: JSON in `%APPDATA%\dynamic-island`; logs in `%LOCALAPPDATA%\dynamic-island\logs`; secrets in Windows Credential Manager.
- Version: SemVer in root `VERSION`, single source of truth.

## Architecture summary

Two processes: `dynamic-island.exe` (all UI, components, launcher, notifications, widgets, settings, watchdog) and `island-hook.dll` inside `explorer.exe` (hides the taskbar, draws the dock, keeps tray icons). `dynamic-island-cli.exe` is a small IPC client. The hook gets layout, theme, icon and tray data over a named pipe and shared memory.

Targets and the dependency rule (`core` depends on nothing internal; `platform` on `core`; `ui` on `core` + `platform`; feature libs on all three; `app` wires everything; `hook` never depends on `ui` or feature libs) are in `Docs/Architecture.md`.

Components live in `Src/components/<name>/`, extensions runtime in `Src/widgets/`, notifications in `Src/notifications/`, the launcher in `Src/launcher/`.

## Folder map

See `Docs/Repo-Layout.md` for the full tree and ownership rules. Short form: `Src/` for app code, `Hook/` and `Injector/` for the dock, `Sdk/` for extension samples, `Cli/`, `Packaging/`, `Tools/`, `Tests/`, `Assets/`, `Scripts/`, `Agents/` for process docs and research, `Docs/` for binding product docs.

## Build and test commands

Run from an x64 Native Tools Command Prompt for Visual Studio with the v143 toolset, with `VCPKG_ROOT` set to the local vcpkg clone and a real `ninja.exe` first on `PATH`. No CI workflow.

- Configure: `cmake --preset x64-debug` (or `x64-release`)
- Build: `cmake --build --preset x64-debug` (or `x64-release`)
- Test: `ctest --preset x64-debug` (or `x64-release`)

Details in `Docs/Build.md` and `Docs/Testing.md`.
Run `Tools/format.sh` before a commit.

## Performance budget

Binding numbers (details and rules in `Docs/Performance.md`):

- 60 FPS minimum for every animation on integrated graphics, including the oldest supported Intel iGPU.
- Idle bar mode: CPU under 0.5 % average, RAM under 150 MB, GPU under 2 %.
- Hidden or idle island: no redraws, GPU under 1 %. With glass Blur or Liquid Glass on, the glass refreshes at 30 FPS or more while the desktop behind it changes and slows to a 2 s check when the desktop is static.
- Glass mode Off while animating: GPU under 1 %.
- Blur and Liquid Glass: 60 FPS minimum and the idle budgets above hold.
- No polling when idle; event-driven updates; redraw only dirty regions; animate only what is visible.

## Versioning, commits, releases

Full rules in `Docs/Releases.md`. Short form:

- Commits: one logical change per commit. Imperative subject, max 72 characters, prefix `feat:`, `fix:`, `docs:`, `chore:`, `refactor:`, `test:`, `perf:`. Body at most 2 short lines and only if needed. No `Co-Authored-By`, no AI attribution, no emojis. Never commit `AGENTS.local.md`, build output or secrets.
- Versioning: SemVer in `VERSION`. Fixed milestone versions: M0 0.1.0, M1 0.1.1, M2 0.1.2, M3 0.1.3, M4 0.1.4, M5 0.2.0, M6 0.3.0, M7 0.4.0, M8 0.5.0. Change the version in the same commit as the milestone finish. Never reuse a version. User-facing fixes between milestones bump the patch number.
- Releases: finished milestones only (never M0, never bug fixes), and only after the user confirms the release in the chat. After the user confirms and the version bump and a clean local build and test run are done: tag `vX.Y.Z`, push, GitHub release with the artifact and 2 to 4 short notes lines. Artifact before M8: `dynamic-island-<version>-win-x64.zip`. From M8: `dynamic-island-Setup-<version>.exe` (the portable zip is manual only). The Update button offers an update only when the release has the installer asset.
- The agent never creates a release on its own. If GitHub CLI/API auth is missing, ask the user.
- Bug fixes between milestones: commit only.

## Docs upkeep

In the same session, update:

- `Agents/Memory.md`: current state, what changed, open questions, reviewer findings.
- `Agents/Decisions.md`: any decision that was made or changed.
- `Agents/Roadmap.md`: tick the checklist boxes of the milestone.
- `README.md`: always update it when something changes. Keep the overview, features, status, tech stack and dependencies, quick start and links in sync with the repo.
- The affected `Docs/` files (and `Agents/Research/` when research resolves a question).

Docs are written in English, concise and structured. Every `Docs/*.md` file keeps its status line at the top and is refined in the milestone that implements it. No empty sections, no "TBD" (except build and test commands marked "set in M1").

## Definition of done

For any change:

- The request is fully implemented and checked against its exact paths, names and numbers.
- The smallest useful check passed (build, typecheck, or the focused test that covers the logic).
- No hard rule above is broken.
- `Agents/Memory.md`, `Agents/Decisions.md`, `README.md` (for any change that affects it) and the affected docs are updated.
- For a milestone: every box in the checklist is ticked, the reviewer agent has no open findings, and the release steps in `Docs/Releases.md` are done.

## When to ask the user

Ask only when you cannot continue without information you cannot find in the repo:

- GitHub CLI/API auth is missing for a release, or the remote is not set up.
- A binding decision (a number, a name, a product rule) must change.
- A change would be hard to undo (push, deploy, deleting data) and the user did not ask for it.
- Two binding rules conflict and no decision covers the case.

Otherwise make a reasonable choice, state it, record it in `Agents/Decisions.md`, and continue.

## More pointers

- `AGENTS.local.md`: local-only notes (inspiration link, machine paths, personal notes). Never commit it.
- `Docs/Glossary.md`: exact meaning of every term.
- `Docs/Design.md`: the binding design guide for every surface.
- `Docs/Architecture.md`: process model, targets, IPC, lifecycle.
- `Docs/Performance.md`: the binding budget and rules.
- `Docs/Releases.md`: commits, versions, tags, releases and updates.
