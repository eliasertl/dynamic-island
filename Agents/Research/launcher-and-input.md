# Launcher and Input

Research notes for M3. Reference mod: see AGENTS.local.md.

## What we know

- A low-level keyboard hook (`WH_KEYBOARD_LL`) sees key down and key up for all keys before the target window. It cannot be blocked by the focused app and does not need admin rights for the normal desktop.
- The Windows key sends `VK_LWIN` / `VK_RWIN`. A tap is: Win down, no other key down/up while Win is held, Win up within a short window (draft: 400 ms). Any other key while Win is down marks the sequence as a combo, and the hook passes every key through untouched.
- The hook must never swallow Win: Windows must still see Win down and Win up so shortcuts and the Start menu keep working. Trade-off: releasing Win alone may open the Start menu in addition to our launcher. Mitigation: open the launcher in a way that covers or supersedes Start, or use the `Win` key suppression only on the up event when the sequence was a tap (verify behavior and whether suppressing the up event prevents Start). Test carefully on 22H2+.
- Rebind: store the trigger in `settings.json` as a key name or combo (for example `Win`, `Ctrl+Space`). Conflict check against existing Windows shortcuts is advisory only (Windows shortcuts cannot be enumerated reliably).
- `WH_KEYBOARD_LL` callbacks must be fast. Do the tap state machine inline; send the "launcher open" event to the UI thread asynchronously.
- Search providers:
  - Win32 apps: Start menu shortcuts (`.lnk`) in the common and user Start menu folders, plus `App Paths` in the registry. Resolve icons with `SHGetFileInfo` / `IShellItemImageFactory`.
  - Packaged apps: `PackageManager.FindPackagesForUser` gives packages; `ApplicationResolver` / `Get-AppxPackage` give AppUserModelIDs and display names. Launch with `IApplicationActivationManager::ActivateApplication`.
  - Files: Windows Search index via OLE DB (`Search.CollatorDSO` / `SystemIndex`) or the Windows Search API; or own recent-file list. Verify the index source in M3.
  - Settings: our own Settings panes plus `ms-settings:` URIs for Windows settings pages.
  - Actions: the action registry from components and extensions.

## What to verify (M3)

1. Whether suppressing the Win key-up for a tap prevents the Start menu reliably on 22H2 and 24H2, and how the Start menu behaves if it opens briefly.
2. Low-level hook timeouts: Windows removes a hook that is too slow. Keep callbacks under 1 ms; do all work async.
3. Whether the hook keeps working when the app runs elevated (UIPI) and how to handle the case where a higher-integrity window has focus.
4. File search: Windows Search index query path and the permission to read it (admin vs not).
5. Packaged app enumeration and launch API behavior for apps with AUMID and for Win32 apps registered as packaged.
6. Icon extraction cost and caching; never extract icons on the UI thread during typing.
7. Ranking: how much history boost is useful without making results unpredictable.

## Constraints

- Win+key combos always go to Windows.
- The trigger key or combo is rebindable.
- One search place; show the scope; recent searches with a clear-history option.
- Up to 10 shortcuts per app and up to 4 quick actions; short verb title, optional subtitle, icon per action; no app name or emoji as icon.
- Event-driven only. No polling of the app list; refresh on Start menu change events or on launcher open with a short cache.
- Hook lives in `Src/launcher/`; it only observes keys.
- Overlay runs on `island_ui` (D2D/DComp) and follows the glass mode.

## Resolved in M3 (D-035)

- Passing the Win key-up through leaves the Windows keyboard state correct, but the Start menu then opens on every tap and cannot be dismissed from a background process: `SetForegroundWindow` is refused against the Start/Search host (`SearchHost.exe` on 24H2), and `AttachThreadInput` to its thread fails. Suppressing only the Win key-up leaves the Win modifier held, so the next key becomes a Win+key shortcut (`E` opens Explorer). Final design (D-037): swallow the Win key-down and the key-up of a tap so Windows never sees the tap; when another key arrives while Win is held, replay the swallowed Win key-down together with that key through `SendInput`. Verified on the real desktop: tap Win opens the launcher with no Start menu and correct Win state, typing works, Win+E and Win+R open Explorer and Run.
- Hook callbacks only run the tap state machine under a short lock and post a window message; no blocking work runs in the hook.
- The app runs at normal integrity; an elevated foreground window covers the tap key on the secure desktop as usual (test when an elevated window has focus).
- File search uses the Windows Recent folder plus a bounded folder scan of Desktop, Documents and Downloads (depth 2, up to 300 files); no Windows Search index or admin rights are needed.
- Packaged apps are enumerated from `shell:AppsFolder` (AUMID via `SIGDN_PARENTRELATIVE`) and launched with `IApplicationActivationManager`.
- Icons are Segoe Fluent Icons glyphs per result type or component action; no per-app icon extraction on the UI thread in M3.
- Ranking uses match quality steps with usage only as a tie-break; history boost cannot beat a better match quality.

## Sources

- Microsoft Learn: `SetWindowsHookEx` with `WH_KEYBOARD_LL`, `KBDLLHOOKSTRUCT`, low-level hook rules and timeout notes.
- Microsoft Learn: `IApplicationActivationManager`, `PackageManager`, `ms-settings:` URI scheme.
- Microsoft Learn: Windows Search index / OLE DB query (`SystemIndex`).
- Reference mod: see AGENTS.local.md.
