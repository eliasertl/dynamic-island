# Releases

Status: refined in M1

This file holds the commit rules, versioning, the release process and the update flow. These rules are binding. `AGENTS.md` points here.

## Commits

- One logical change per commit.
- Imperative subject, 72 characters at most.
- Prefix: `feat:`, `fix:`, `docs:`, `chore:`, `refactor:`, `test:`, `perf:`.
  Example: `docs: add roadmap and agent docs`.
- Body only if truly needed, 2 short lines at most.
- No `Co-Authored-By`, no AI attribution, no emojis, no long descriptions.
- Never commit `AGENTS.local.md`, build output or secrets.
- Bug fixes between milestones are commits only, no release.

## Versioning

- SemVer in the root `VERSION` file. It is the single source of truth.
- The version is changed in the same commit as the milestone finish.
- Milestone versions are fixed:

| Milestone | Version | Release |
| --- | --- | --- |
| M0 Repo basis and agent docs | 0.1.0 | no |
| M1 Core shell and renderer | 0.1.1 | yes |
| M2 Island and bar modes + base components | 0.1.2 | yes |
| M3 Launcher and Windows key | 0.1.3 | yes |
| M4 Flyout, Settings window, widget runtime | 0.1.4 | yes |
| M5 Dock | 0.2.0 | yes |
| M6 Notifications | 0.3.0 | yes |
| M7 Online components and accounts | 0.4.0 | yes |
| M8 Desktop widgets, polish, installer | 0.5.0 | yes |

- Never reuse a version number.
- User-facing fixes between milestones bump the patch number.
- `Tools/bump-version.py` edits `VERSION` (and the `version` field of `vcpkg.json`) and reports the new value.

## Releases

A release is made for a finished milestone only, and only after the user confirms it in the chat. Never for bug fixes. Never for M0.

Before a release:

1. Every box in the milestone's checklist in `Agents/Roadmap.md` is ticked.
2. The reviewer agent has run and has no open findings.
3. `VERSION` holds the milestone version.
4. A clean local release build and a local `ctest` run pass. No CI.
5. The version bump commit is in place.

Then:

1. Tag `vX.Y.Z`.
2. Push the branch and the tag.
3. Create a GitHub release with the artifact and 2 to 4 short notes lines.

The agent creates a release only after the user confirms it in the chat. If GitHub CLI or API auth is missing, ask the user.

## Artifacts

- Before M8: `dynamic-island-<version>-win-x64.zip` (portable build).
- From M8: `dynamic-island-Setup-<version>.exe` (installer). The portable zip is a manual download only and is not offered by the Update button.

## Update flow

- The Update button lives in the Settings window (`Docs/Settings-and-Data.md`), on the Updates pane.
- It reads the latest release of `eliasertl/dynamic-island` from the GitHub releases API over WinHTTP.
- It shows the version, the notes and the date.
- The Update button offers an update only when the release has `dynamic-island-Setup-<version>.exe`.
  - Asset present: the button downloads and starts the installer.
  - Asset missing: the panel shows the release notes and says that no installer is available.
- Checks are manual only (D-042): a check runs only when the user clicks `Check for updates`. There is no startup check and no daily or timer check.
- Nothing installs silently. The user clicks Update; the installer starts; the user finishes it.
- Network errors show a clear message and do not block the Settings window.

## Release notes

2 to 4 short lines: what is new, what changed, anything the user must do. English only. No emojis.
