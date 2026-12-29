# Notifications

Status: draft for M0 - refined in the milestone that implements it

dynamic-island replaces the Windows notification experience. Our app shows notifications; Windows must not show its own banner.

## Design

- Read all Windows app toasts with `UserNotificationListener`. This needs package identity through a sparse MSIX and a one-time user consent.
- Per app, turn off native banners, clear the Windows copy at once, and hide the Windows notification center by policy.
- Our app shows the toast:
  - Island and pill modes: a card drops below the pill.
  - Bar mode: the card drops down below the bar at centre, left or right (user choice).
- Our own notification API (CLI, local HTTP, extension/plugin) and per-app adapters cover apps that do not use Windows toasts.
- If the app is not running, nothing intercepts toasts. They stay in Windows history as a safety net.
- The app never falls back to Windows toast banners for its own notifications. This is a hard rule.
- Not catchable in general: system items (volume OSD, lock screen), legacy balloon tips, and apps with their own popup windows (only through adapters or the API).

## Priority levels

| Level | Behavior |
| --- | --- |
| `passive` | No alert, no sound, no island change. Collected in history. |
| `active` | Default. Shows in the island or below the bar, respects Focus/DND. |
| `time-sensitive` | Shows over Focus/DND. Still held when the user blocks the app or turns on a stricter Focus mode. |
| `critical` | Always shown, even under Focus/DND. Reserved for alarms and tasks with a deadline. Shows a clear critical marker. |

- Focus / Do Not Disturb holds alerts back. Held items collect in history and show when Focus ends.
- A held item never rings late without a visible "held during Focus" marker.

## Card content

- Short title (one line) and clear body. No sensitive data in previews; message content is masked until revealed.
- Up to 4 actions (draft limit, fixed in M6). Actions do real work. A destructive action is last and red in color.
- No duplicate cards: a new notification with the same group key updates the existing card.
- The toast is mirrored into our history (see below).

## Our API

Three entry points, one model:

1. **CLI:** `dynamic-island-cli notify --app <name> --title <text> --body <text> --level <level> [--action id=title]... [--timeout <seconds>] [--group <key>]`
2. **Local HTTP:** `POST http://127.0.0.1:<port>/v1/notifications` with JSON body and a bearer token from `%LOCALAPPDATA%\dynamic-island\api-token` (draft location, fixed in M6). Bound to loopback only.
3. **Extensions/plugins:** the host API `notify` call with the same fields.

Notification object (draft, fixed in M6):

```json
{
  "app": "Example App",
  "title": "Build finished",
  "body": "All 42 tests passed.",
  "level": "active",
  "group": "build-42",
  "actions": [
    { "id": "open", "title": "Open log" },
    { "id": "dismiss", "title": "Dismiss", "destructive": true }
  ],
  "timeout": 8
}
```

- Action results go back to the caller (HTTP response or callback).
- Every input is size-limited and validated. Missing fields are an error with a clear message.

## History

- Our history keeps notifications with unread state, app, level, time and actions.
- History is stored per user in `%APPDATA%\dynamic-island\history.json` (capped, oldest removed first).
- The user can clear history and mute an app.
- History is a log of our notifications; it is not the Windows notification center.

## Adapters

- An adapter is a component or extension that turns an app's own notification source into our notification model.
- Adapters are per app and off until the user enables and configures them.
- Adapters never suppress Windows toasts for other apps.

## Windows changes

- Per-app banner suppression: done through the Windows notification settings for the app, or the documented API where available. The exact mechanism is verified in M6 (`Agents/Research/notifications.md`).
- Clearing the Windows copy at once: `UserNotificationListener` / `ToastNotificationManager` removal API for the toast.
- Hiding the Windows notification center: by policy (registry policy). The app records and can restore the previous state on uninstall.
- All of this needs package identity. See the sparse MSIX in `Packaging/msix/`.

## Failure behavior

- Consent not given: the app shows the consent prompt steps in Settings > Components > Notifications and keeps its own API working.
- Listener unavailable: our own API and adapters still work; the user sees a clear status.
- No silent installs, no fallback to Windows banners.

## Open questions

- Exact API for per-app banner suppression and clearing (see `Agents/Research/notifications.md`). Owner: M6.
- Policy key for hiding the notification center and how to restore it cleanly on uninstall. Owner: M6.
- Final API limits (title, body, action count). Owner: M6.
