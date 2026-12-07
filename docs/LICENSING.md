# Helium licensing

Licensing has two parts:

1. **License server** (`server/license/`, Go, standard library only) with an
   embedded admin dashboard. See `server/license/README.md` for running,
   deploying (Docker/compose), admin password setup, keys, and backups.
   The server is **not deployed** by this repository; there is no public
   Helium license endpoint yet.
2. **Client enforcement** in the desktop app (`src/core/license.c`), with
   setup + Settings → «مجوز و اشتراک» (License) UI and a notification
   center in the top-left bell popover.

## Endpoint

- Compiled default: `http://127.0.0.1:8090` (local/self-hosted backend).
  Clients are never pointed at an unowned public domain by default.
- Setup and Settings → License let the user enter a custom endpoint URL.
  Production custom endpoints must be **HTTPS**; plain HTTP is accepted
  only for `localhost` / `127.0.0.1` / `::1`. TLS certificate and
  hostname verification are on; redirects are not followed.
- When Lucas deploys the server on his own domain, change
  `HL_LICENSE_DEFAULT_ENDPOINT` in `include/helium.h` to that HTTPS URL.
- The server's Ed25519 public key is pinned on first successful contact.
  Changing the endpoint clears the pin (re-pinned on next contact); the
  same endpoint presenting a different key is refused.

## Trial (anti-cheat, server-claimed)

- Trial code is exactly `Helium` (trimmed, case-insensitive).
- The full **14-day trial starts only after one online claim** to the
  license server. A purely offline one-time trial cannot be guaranteed
  (all local state can be wiped or a VM snapshot restored), so the
  server claim is the authority.
- The server atomically records the claim keyed by privacy-preserving
  **hashed** device-fingerprint signals and **hashed** business-identity
  signals, and refuses a second trial for the same device **or** the
  same business identity — even after uninstall/reinstall or a new
  install id. Matching: exact device fingerprint, ≥2 overlapping device
  signals, any business-identity hash, or same business
  fingerprint/device id. Admins can reset a claim in the dashboard
  (Trial claims tab, audited) for legitimate hardware changes.
- After the claim, the signed entitlement works offline for the 14 days.
- If the endpoint is unreachable during setup, entering `Helium` grants
  only a **72-hour provisional grace** to reach the server and claim;
  after that the app is read-only until claim/license. The provisional
  expiry is kept in a disclosed encrypted marker outside the app data
  (Linux: `$XDG_CONFIG_HOME/helium-license-marker.dat` or
  `~/.config/helium-license-marker.dat`; Windows:
  `%ProgramData%\Helium\license-marker.dat`; macOS:
  `~/Library/Application Support/Helium/license-marker.dat`) so a normal
  uninstall/reinstall does not renew it. Users/admins can remove the
  marker; the server claim remains the real control.

## Paid licenses

- Lucas creates license codes in the admin dashboard (plan, duration
  days, max activations default 1, customer/business/email/notes). The
  code (`HELIUM-XXXX-XXXX-XXXX-XXXX`) is shown once; only its hash is
  stored. Codes can be revoked/disabled/extended; revocation is picked
  up on heartbeat/refresh. Offline paid use continues until the signed
  expiry.
- Scope is per business workspace / host installation. Network
  accountant clients inherit the host entitlement; there is no
  per-client license. A standalone workspace needs its own trial/license.

## Read-only behavior

After trial/license expiry, revocation, tampering, or with no valid
entitlement, the app is **read-only** with a clear Persian
buy/activate message. Allowed: login, read/search/reports, PDF/CSV
export, backup, appearance, endpoint/license activation, notification
reading, lock/logout, network read, and own password/security
self-service. Denied: every business mutation locally and via host RPC,
restore, and user/business-admin changes. Enforcement is in the core
mutating APIs and the network RPC server, not GUI-only.

Reminder: when fewer than 4 days remain (and at expiry) a banner and a
notification-center entry ask the user to buy/renew; days left are shown
in Settings → License.

## Local entitlement file

The deadline/entitlement is stored beside the workspace in
`<db>.license`, encrypted with AES-256-GCM (key derived via
PBKDF2-HMAC-SHA256 from a per-install secret in `<db>.license.key` plus
app material), private permissions where supported. It holds the signed
Ed25519 entitlement token, endpoint, pinned server public key,
device/install id, last-seen time (anti-clock-rollback: effective time
never moves backwards), and the cached server notifications/read state.
Tamper/corruption/missing key → read-only + reactivate, never a crash or
a silent extension. Honest limit: local licensing cannot be tamper-proof
against reverse engineering; the server signature, encryption, and
anti-rollback are mitigations.

## Privacy / business information

- With the user's consent toggle (setup + Settings → License), the app
  sends business information to the configured endpoint so Lucas can find
  the business: business name, owner/admin name + username, phone, tax
  id, address (only when present), OS, app version, device/install id.
  Heartbeat happens on activation/startup/manual refresh; failure never
  blocks read-only access or a valid offline entitlement.
- For anti-cheat, hashed device/business identifiers are sent even
  without the readable-info consent; this is disclosed in the UI.
  Device signals (machine id, hostname, hardware UUID/serial where
  available, CPU model, OS) are hashed client-side with app-specific
  domain separation; raw serials/MACs are never sent. Business identity
  hashes cover tax id, phone, business name + owner/username.
- **Never sent:** accounting/financial/customer/product data or passwords.

## Notification center

The top-left bell opens a popover combining local alerts, license
reminders, and server broadcast/targeted messages, with an unread
badge, mark read/all, offline cache, and refresh on startup/manual.
Server messages are plain text (optional link shown as text); they never
execute actions or HTML. Lucas composes messages in the admin dashboard.

## Affiliates (sales partners)

The admin can register sales affiliates («همکاران فروش» tab) with a
commission rate and referral code; the generated username/password is
shown once for the admin to send manually (no email/SMS sending).
Affiliates sign in at `/affiliate` and see only their own referred
businesses, commission ledger, and payouts (Persian dashboard, separate
session; no customer contact details).

Affiliates create licenses for their own clients in the «مجوزهای من»
tab (plan/duration/activation limit/client note/sale price); the code
is shown once for the affiliate to give to the client, hash-only
stored, automatically assigned to the creating affiliate. They can
disable/enable/revoke/extend only licenses they created. The admin
sets optional per-affiliate limits (max duration, allowed plans,
minimum price, monthly creation cap), enforced server-side, sees the
license creator in the admin licenses tab with a creator/affiliate
filter, and retains full control over affiliate-created licenses.

The desktop app has an optional «کد معرف» field in the setup license
section and in Settings → مجوز و اشتراک, persisted locally in the
encrypted license state and sent with trial claim, activation, and
heartbeat. Attribution is first-touch on the server (first valid code
wins; admin can reassign). Paid license activations create a commission
of sale price × affiliate rate (rate snapshot, integer تومان) when the
license has a price and an affiliate (license-assigned affiliate takes
precedence over the business's first-touch affiliate); trials earn
nothing. The admin approves/marks commissions paid; revoking a license
cancels pending commissions.

## Limits

- Backend not deployed; no domain/credentials in this repo.
- Windows/MSVC and hosted CI for this slice are unrun; paths/permissions
  have Windows branches but are unverified on Windows.
- Helium remains alpha; this is not a production-readiness claim.
