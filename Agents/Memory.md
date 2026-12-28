# Memory

Current state and working memory for dynamic-island. Update this file in every session.

## Current state

**M0 complete, M1 next.**

The repository holds docs, the roadmap and the folder skeleton only. No code, no build files, no tests, no installer.

## What exists

- Repo basis: `README.md`, `LICENSE` (MIT), `VERSION` (`0.1.0`), `.gitignore`, `.editorconfig`, `.clang-format`.
- Agent docs: `AGENTS.md`, `Agents/Roadmap.md`, `Agents/Decisions.md` (D-001 to D-018), `Agents/Memory.md`, `Agents/Research/*.md` (9 files).
- Product docs: all 15 files in `Docs/`.
- Folder skeleton: every folder from `Docs/Repo-Layout.md`, with `.gitkeep` in empty folders (including one folder per built-in component in `Src/components/`).
- Local only, untracked: `AGENTS.local.md`.
- Git: one initial commit on `main`, no tag, no push, no release, no CI.

## Milestones

| Milestone | Title | Version | State |
| --- | --- | --- | --- |
| M0 | Repo basis and agent docs | 0.1.0 | done |
| M1 | Core shell and renderer | 0.1.1 | next |
| M2 | Island and bar modes + base components | 0.1.2 | planned |
| M3 | Launcher and Windows key | 0.1.3 | planned |
| M4 | Flyout, Settings window, widget runtime | 0.1.4 | planned |
| M5 | Dock | 0.2.0 | planned |
| M6 | Notifications | 0.3.0 | planned |
| M7 | Online components and accounts | 0.4.0 | planned |
| M8 | Desktop widgets, polish, installer | 0.5.0 | planned |

## Open questions

| # | Question | Owner | Status |
| --- | --- | --- | --- |
| 1 | Hook injection method into `explorer.exe` with no admin rights | M5 | open |
| 2 | Exact glass implementation for `blur` and `liquid` (DWM backdrop, D2D effects, custom shaders) | M1, refined M2 | open |
| 3 | How `island-hook.dll` draws the dock without `island_ui` | M5 | open |
| 4 | Tray icon ownership between hook and app | M5 | open |
| 5 | Sparse MSIX registration and removal before M8 has an installer | M6 | open (plan: D-018) |
| 6 | Per-app banner suppression API and notification center policy key | M6 | open |
| 7 | vcpkg baseline, preset names, C++/WinRT header source | M1 | open |
| 8 | File search index source and scope for the launcher | M3 | open |
| 9 | Default theme token values | M1 | open |
| 10 | Hardware sensor source without adding a heavy dependency | M7 | open |

## Recent changes

- 2026-12-28: M0 done. Wrote `Docs/Architecture.md` and `Docs/Repo-Layout.md` first, then the folder skeleton, `.gitignore` (ignores `AGENTS.local.md`), root files, all 15 `Docs/` files, `AGENTS.md`, `AGENTS.local.md`, `Agents/Decisions.md`, `Agents/Memory.md`, `Agents/Roadmap.md` and the 9 research notes. One initial commit, no push. Reviewer agent findings and fixes: see the commit log and the M0 review note below.

## Review log

- M0 review: (filled in after the reviewer agent runs).
