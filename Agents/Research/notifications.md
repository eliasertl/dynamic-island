# Notifications

Research notes for M6. Reference mod: see AGENTS.local.md.

## What we know

- `Windows.UI.Notifications.Management.UserNotificationListener` reads all toasts of the current user, from any app, including their app name, title, body, actions and timestamp.
- It needs package identity (a sparse MSIX for our unpackaged exe) and a one-time user consent (`RequestAccessAsync`). After consent, `GetNotificationsAsync` returns current notifications and `NotificationChanged` fires on changes.
- The package needs the `userNotificationListener` capability in its manifest.
- Removing a toast: the listener has `ClearNotifications` (all) and the notification has a `RemoveAsync`-style path through `UserNotificationListener` (verify exact API on the SDK version). `ToastNotificationManager.History.Remove` works for toasts the calling process owns.
- A sparse MSIX is registered with `Add-AppxPackage -Register <AppxManifest.xml> -ExternalLocation <folder>` (needs the manifest to use the external location) and gives an unpackaged exe identity. It can be removed with `Remove-AppxPackage`.
- Suppressing per-app banners: Windows exposes per-app notification settings; some are only in the Settings UI, some can be changed through registry keys under the app's Notification settings (verify). The documented WinRT path for turning banners on/off per app is limited; an alternative is the `GetNotificationsAsync` + immediate removal approach: the toast is cleared at once so the user only sees our card, even if a native banner flashes briefly. Check whether Windows shows the banner before or after the listener event.
- Hiding the notification center: a policy under `Software\Policies\Microsoft\Windows\Explorer` or `CurrentVersion\PushNotifications` (verify exact value, `NoToastApplicationNotification` / notification center policy). Hiding by policy also removes access to the Action Center; the app must record the previous state and restore it on uninstall.

## What to verify

1. Exact `UserNotificationListener` API surface in SDK 10.0.26100 for reading all fields (images, actions, group) and for removing a single notification.
2. Whether a toast banner appears before our removal is possible and how to suppress it reliably per app (documented API, registry key, or Windows Settings deep-link).
3. Policy key that hides the Windows notification center and its side effects (notifications still stored? listener still fires?).
4. Consent flow for a sparse MSIX: does `RequestAccessAsync` show a system prompt once, and where can the user revoke it?
5. Sparse MSIX registration and removal without an installer (script in `Packaging/msix/`), and how the M8 installer takes it over.
6. Behavior when the app is not running: toasts stay in Windows history (safety net). Confirm nothing is cleared on start unless the user acts.
7. What cannot be captured: volume OSD, lock screen, legacy balloon tips, apps with own popup windows, system items.

## Own API shape

- CLI: `dynamic-island-cli notify ...` (fields in `Docs/Notifications.md`).
- Local HTTP: loopback only, token auth, JSON body; actions return a result.
- Extensions: host API `notify` call.
- One internal notification model for listener toasts, API calls and adapters: app, title, body, level, group, actions, timeout.

## Constraints

- The app never shows its own notifications as Windows toast banners. No fallback.
- Never clear toasts when the app is off. No silent capture.
- No sensitive data in previews; mask message bodies until revealed.
- Consent is one-time and user-visible. Never request with fake reasons; Settings shows the current consent state.
- Policy changes (hiding the notification center) must be reversible and recorded.
- Source files live in `Src/notifications/`; the sparse MSIX in `Packaging/msix/`.

## Sources

- Microsoft Learn: `UserNotificationListener`, `NotificationListenerCapability`, toast notification management, sparse MSIX packages (`AppxManifest.xml`, `Add-AppxPackage -ExternalLocation`).
- Microsoft Learn: notification settings and policy CSP for notifications.
- Reference mod: see AGENTS.local.md.
