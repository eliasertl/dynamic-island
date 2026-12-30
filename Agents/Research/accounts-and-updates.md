# Accounts and Updates

Research notes for M4 (update panel) and M7 (accounts). Reference mod: see AGENTS.local.md.

## What we know

### OAuth (Google and Microsoft)

- Native/desktop apps use the OAuth 2.0 authorization code flow with PKCE (S256). No client secret is required for public clients; Google still issues a "client secret" for desktop clients, but it is not confidential and PKCE protects the code exchange.
- Loopback redirect: the app opens the system browser to the authorization endpoint with `redirect_uri=http://127.0.0.1:<random port>/callback`, `code_challenge`, `state`. A local HTTP server (cpp-httplib) receives the callback, checks `state`, exchanges the code at the token endpoint over WinHTTP for access and refresh tokens.
- PKCE verifier: 43 to 128 random characters, stored only for the duration of the flow.
- Google scopes: Calendar events read/write (`https://www.googleapis.com/auth/calendar.events` or `calendar` for calendar list), Gmail read if using OAuth. Minimal scopes only.
- Microsoft Graph for To Do: `Tasks.ReadWrite`, `offline_access`, redirect to loopback. Personal Microsoft accounts need an app registration that allows them.
- Refresh: access tokens expire; refresh with the refresh token; if refresh fails, mark the account as disconnected and show "Reconnect".
- Token storage: Windows Credential Manager (`CredWrite` / `CredRead`, `CRED_TYPE_GENERIC`), target names prefixed `dynamic-island/`. `accounts.json` keeps only provider, account label, scopes, token target name and the user's client id/secret references (the client secret is also a credential, never plain JSON).
- The user's own client ID and secret are entered in Settings > Accounts. No shared client is shipped.

### IMAP

- IMAP over TLS on port 993 (implicit TLS) via WinHTTP or WinINet? Verify: WinHTTP has no IMAP; use Winsock + Schannel or a small TLS client — or cpp-httplib is HTTP only. Check whether a small IMAP client over Schannel is acceptable within the dependency rule. Gmail app passwords work with IMAP when 2FA is on.
- Read-only: unread count and latest mails (headers, optionally a body preview). Fetch only the inbox list; no send.
- ICS link: HTTPS GET over WinHTTP, parse the ICS file, timed refresh (draft: 15 min minimum); the secret address is a credential in Credential Manager.

### GitHub releases API and update flow

- `GET https://api.github.com/repos/eliasertl/dynamic-island/releases/latest` over WinHTTP. Unauthenticated rate limit is 60 requests per hour per IP; our check is manual only (D-042: on button click, never at startup or on a timer), so that is plenty. Add `User-Agent` and `Accept: application/vnd.github+json`.
- Response has `tag_name`, `name`, `body`, `published_at`, `assets[]` with `name` and `browser_download_url`, `draft`, `prerelease`.
- Update asset selection: exact name `dynamic-island-Setup-<version>.exe` where `<version>` is the release tag without the leading `v`. Ignore other assets (including the portable zip). If no asset matches, show notes and "no installer available".
- Version comparison: SemVer compare of `tag_name` vs `VERSION`. Offer update only when the release version is newer.
- Download to `%LOCALAPPDATA%\dynamic-island\updates\`, verify it exists and is a non-trivial size, then start it. Nothing installs silently: the user clicks Update and the installer runs.
- The installer asset is named `dynamic-island-Setup-<version>.exe` and is published with each release from M8. Before M8, releases carry the portable zip only, so the Update panel shows notes and no installer message (which is expected behavior, not an error).

## What to verify

- Google and Microsoft consent screen requirements for personal/test apps (test users, app verification).
- Exact IMAP client approach with allowed dependencies (Schannel + Winsock) and TLS certificate validation.
- GitHub API rate limits and whether `releases/latest` skips drafts and prereleases (it does; verify).
- Credential Manager access from the app process and from the installer; roaming behavior.
- How the release body (Markdown) is shown in the Update panel (resolved in M4: minimal Markdown rendering of headings, bullets, paragraphs and code blocks, inline `**` and backticks stripped; `island::widgets::parse_markdown`).

## Constraints

- User-owned OAuth client only. No shared client ID/secret in the repo or the binary.
- Secrets only in Windows Credential Manager; export/import never includes secrets.
- Loopback only for OAuth and the local API; random port; `state` check; PKCE S256.
- Update check: manual only (D-042), on button click; no startup or daily check. Nothing installs silently.
- No installer asset = no update offered; the portable zip is manual only.
- Setup steps are in `Docs/Setup-Accounts.md` and shown in the UI when credentials are missing.

## Sources

- RFC 7636 (PKCE), RFC 8252 (OAuth for native apps).
- Google Identity: OAuth 2.0 for desktop apps, loopback redirect, Google Calendar API and Gmail IMAP docs.
- Microsoft identity platform: app registration, delegated permissions, loopback redirect for desktop apps; Microsoft Graph To Do API.
- GitHub REST API: releases, "get the latest release", rate limits.
- Microsoft Learn: Credential Manager (`CredWrite`, `CredRead`, `CRED_TYPE_GENERIC`), WinHTTP.
- Reference mod: see AGENTS.local.md.
