# Windows 11 Shell Hook

Research notes for M5 (dock inside `explorer.exe`). Reference mod: see AGENTS.local.md.

## What we know

- The primary taskbar is a window of class `Shell_TrayWnd`; secondary monitors use `Shell_SecondaryTrayWnd`.
- The taskbar hosts its children in standard controls: a start button (`Start`), a task list (`ReBarWindow32` / `MSTaskSwWClass`), and a notification area (`TrayNotifyWnd`, with `SysPager` / `ToolbarWindow32` and `Button` children for tray icons). Exact class names differ between Windows builds; verify on 22H2, 23H2 and 24H2.
- Hiding a taskbar window with `ShowWindow(SW_HIDE)` is easy to undo; other apps (shell, DWM, multi-monitor) may show it again, so the hook must react to show/position events instead of hiding once.
- A window procedure can be redirected with subclassing (`SetWindowSubclass` or `SetWindowLongPtr(GWLP_WNDPROC)` with MinHook for a chainable detour).
- Explorer restarts create new taskbar windows (`Shell_TrayWnd` is destroyed and recreated). The hook must notice the new windows (WinEvent `EVENT_OBJECT_CREATE` / `EVENT_OBJECT_SHOW`) and attach again.
- Explorer updates (Windows feature updates) can change internal class names and messages. Hooks must fail soft: if an expected window or message is missing, unhook and restore the taskbar.

## Injection options (to verify in M5)

| Option | Notes | Risk |
| --- | --- | --- |
| `CreateRemoteThread` + `LoadLibrary` into `explorer.exe` | Classic; target process is the same user, same session; same bitness (x64). | May be blocked by security tools or Exploit Protection settings. |
| `SetWindowsHookEx(WH_GETMESSAGE / WH_CBT)` with the DLL | Loads the DLL into the target on the next message. | DLL stays loaded; requires a message pump on the hooking thread. |
| Thread hijacking (`SuspendThread` + `SetThreadContext`) | No new thread in Explorer. | Fragile, strongly discouraged. |
| AppInit_DLLs | Registry based, global to the process. | Not per-process, needs admin, not suitable. |
| Shell extension / autostart entry in Explorer | Loads at Explorer start. | Needs registry install, still injection-like. |

Requirement: same user, no admin rights. Injecting into a medium-integrity process owned by the same user from a medium-integrity process is the case to verify. Record the chosen method and why in `Agents/Decisions.md` when M5 starts.

## Restore-safe design

- Never patch Explorer on disk. All changes are in-memory detours and window state.
- Before hiding a taskbar window, record its original state (visibility, position, owner).
- Keep a list of every detour so the hook can undo all of them in reverse order (`MH_Uninitialize` plus explicit restore).
- Provide an explicit `unhook` command over IPC. The watchdog can also send it.
- If Explorer crashes or is killed, Windows restarts it; the hook is gone with the old process. The app notices the pipe break, waits for the new `Shell_TrayWnd`, and re-injects only if the user has the dock on and the app is not in safe mode.
- On abnormal hook exit, the app verifies that the taskbar is visible (find `Shell_TrayWnd`, check `IsWindowVisible`). If not, ask Explorer to show it or restart Explorer as a last resort.

## Crash and update risks

- A bug in the hook's own WndProc can hang Explorer. Keep the hook small, no allocations or locks in hot paths, no exceptions across the WndProc boundary, and a time limit for every IPC wait.
- MinHook detours must be installed and removed only on a safe thread (not inside a WndProc being called).
- Windows updates change taskbar internals. Detect unknown layout and fall back to "taskbar visible".
- Anti-cheat and security software may flag injection. Document it in the README; the injection is user-initiated and local.
- The hook writes a crash flag before attaching hooks and clears it on clean exit. The app reads it on start and enters safe mode (see `Docs/Architecture.md`).

## Tray icons (verify in M5)

- Two approaches: (a) keep the real `TrayNotifyWnd` alive and re-parent/reposition it behind our dock, or (b) read the tray toolbar buttons and re-draw them, forwarding clicks.
- Approach (a) keeps icons working with zero re-implementation but needs careful positioning and hit-testing. Approach (b) gives full styling but breaks on custom taskbar implementations.
- Decide in M5 and record the decision.

## Explorer restart handling

- Watch for `Shell_TrayWnd` creation/destruction with WinEvent hooks from the app process (no injection needed for this part).
- When Explorer restarts: dock turns off visually, the app waits 1 to 2 s, then re-injects if the dock is enabled and not in safe mode.
- Do not restart Explorer automatically unless the watchdog decides the taskbar did not come back.

## What to verify

- Class names and hierarchy on 22H2, 23H2 and 24H2.
- Whether `SetWindowsHookEx` with a DLL on disk loads from our folder or needs `LoadLibrary` first.
- Whether Windows Defender / Exploit Protection blocks `CreateRemoteThread` on the owner's machine.
- How tray icons behave when the taskbar window is only hidden vs moved off-screen.
- Explorer's reaction to a hidden taskbar on secondary monitors.

## Constraints

- Same user, no admin rights for dock use.
- The hook DLL must not depend on `island_ui` or feature libs.
- No polling. React to window events and IPC.
- Hook must restore the taskbar on stop, on Explorer restart and on crash (via watchdog).
- The hook lives in `Hook/`; only it and `Injector/` may touch Explorer.

## Sources

- Microsoft Learn: Windows subclasses and `SetWindowSubclass`; `SetWindowsHookEx`; `CreateRemoteThread`; WinEvent hooks (`SetWinEventHook`).
- Microsoft Learn: taskbar and notification area documentation (shell notification area; `Shell_NotifyIcon`).
- MinHook documentation (public GitHub repository).
- Reference mod: see AGENTS.local.md.
