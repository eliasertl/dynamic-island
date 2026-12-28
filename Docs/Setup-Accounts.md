# Setup Accounts

Status: draft for M0 - refined in the milestone that implements it

Online components use the user's own accounts and the user's own OAuth client. No secret is ever shipped or committed. All secrets go to Windows Credential Manager (`Docs/Settings-and-Data.md`).

Missing credentials show these same steps in the Settings window and inside the component.

## Google Calendar (two-way)

The user creates their own Google Cloud OAuth client.

1. Open the Google Cloud Console and create a project (or select one).
2. Enable **Google Calendar API** under APIs and Services.
3. Open **OAuth consent screen**. Choose External (or Internal for a Workspace account). Add your own account as a test user.
4. Open **Credentials > Create credentials > OAuth client ID**. Choose application type **Desktop app**.
5. Copy the client ID and client secret.
6. In dynamic-island: Settings > Accounts > Google Calendar. Enter the client ID and client secret.
7. Click Connect. The browser opens the Google consent page. dynamic-island listens on a loopback redirect (`http://127.0.0.1:<port>/callback`) and uses PKCE (S256). No client secret is sent in the token exchange unless Google requires it for the client type.
8. Approve the requested scopes: calendar read and write (events). Minimal scopes only.
9. The refresh token is stored in Windows Credential Manager. `accounts.json` keeps only the account label, client id reference and scopes.

Notes:

- The redirect URI uses a loopback address and a random port. Add the exact address only if the console asks for one.
- Two-way means: read the agenda, add, edit and delete events, and push changes back to Google.
- Disconnect removes the token from Credential Manager.

## Gmail / IMAP inbox (one configured inbox)

Option A: app password (recommended, simple).

1. Enable two-step verification on the Google account.
2. Open the Google Account app passwords page and create an app password for "Mail".
3. In dynamic-island: Settings > Accounts > Inbox. IMAP server `imap.gmail.com`, port 993, TLS on. Enter the address and the app password.
4. The password is stored in Windows Credential Manager under `dynamic-island/imap`.

Option B: OAuth (same loopback + PKCE flow as Google Calendar).

1. Use the same (or another) Google Cloud OAuth client with the Gmail read scope.
2. Enter client ID and secret, click Connect, approve.

Other IMAP providers: enter host, port, TLS setting, user name and password in the same pane.

The inbox shows the unread count and the latest mails for one configured account. It does not send mail.

## ICS link (calendar subscription)

1. Copy the secret ICS address of a shared or public calendar (for example from Google Calendar settings > Secret address in iCal format).
2. In dynamic-island: Settings > Accounts > ICS link. Paste the address and a display name.
3. dynamic-island fetches the ICS file over HTTPS with a timed refresh. Read-only.

The ICS address contains a secret token. It is stored in Windows Credential Manager, never in a committed file.

## To-do sync

Microsoft To Do:

1. Register an app in the Microsoft Entra admin center (personal Microsoft accounts allowed), add the `Tasks.ReadWrite` delegated scope, and set the redirect to the loopback address.
2. Enter the client ID in Settings > Accounts > To-do and connect.

Todoist:

1. Create a Todoist API token in Todoist settings (Integrations > Developer).
2. Enter the token in Settings > Accounts > To-do.

Sync is two-way: changes made in dynamic-island go back to the service.

## RSS / news feeds

- No account is needed. Add a feed URL in Settings > Accounts > RSS or in the component.
- Refresh is event-driven with a timed minimum interval. Remembered read state is stored locally.

## Other online services

- Weather: no account. Provider and key (if the chosen provider needs one) are set in the component options.
- Hardware sensors and speed test: no account.
- OBS: enable OBS WebSocket in OBS and set the port and password in the component options.
- VLC: enable the VLC HTTP interface and set the port and password in the component options.

## Discovered secrets

If a secret ever lands in a tracked file, remove it, rotate it at the provider, and tell the owner. Never commit a fix that still contains the secret.
