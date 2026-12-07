# Helium License Server

Standalone Go (standard library only) backend for Helium licensing, trials,
business registration/heartbeats, notifications, and an embedded admin
dashboard. It is the server counterpart of the Helium desktop client's
licensing protocol; the client verifies entitlements offline with the
server's Ed25519 public key.

## Run

```sh
# 1. Create an admin password hash (password is read from stdin):
go run . hash-password
# -> pbkdf2-sha256$210000$<salt>$<hash>

# 2. Start the server:
HELIUM_LICENSE_ADMIN_PASSWORD_HASH='pbkdf2-sha256$210000$...' \
HELIUM_LICENSE_DATA_DIR=./data \
go run .
# listening on :8090, dashboard at http://localhost:8090/admin
```

Or with Docker:

```sh
export HELIUM_LICENSE_ADMIN_PASSWORD_HASH='pbkdf2-sha256$...'
docker compose up -d --build
```

For local development only, `HELIUM_LICENSE_DEV=1` (with no password hash or
token set) enables the password `admin` and prints a loud warning. Never use
it in production. With neither credentials nor dev mode, the server refuses
to start.

## Configuration (environment)

| Variable | Default | Meaning |
| --- | --- | --- |
| `HELIUM_LICENSE_ADDR` | `:8090` | Listen address |
| `HELIUM_LICENSE_DATA_DIR` | `./data` | State, signing key, session secret |
| `HELIUM_LICENSE_ADMIN_PASSWORD_HASH` | — | `sha256:<hex>` or `pbkdf2-sha256$iter$saltb64$hashb64` |
| `HELIUM_LICENSE_ADMIN_TOKEN` | — | Alternative: a long random token used as the admin password |
| `HELIUM_LICENSE_SESSION_SECRET` | generated + persisted | Session cookie signing secret |
| `HELIUM_LICENSE_DEV` | — | `1` allows password `admin` when no credentials are set (dev only) |
| `HELIUM_LICENSE_TRUST_PROXY` | — | `1` trusts `X-Forwarded-For` for rate limiting (only behind a proxy you control) |
| `HELIUM_LICENSE_ADMIN_TOTP_SECRET` | — | Base32 TOTP secret provisioning admin 2FA from the environment (always required; dashboard enroll/disable refused while set) |
| `HELIUM_LICENSE_REQUIRE_2FA` | — | `1` forces 2FA enrollment before any admin API access |
| `HELIUM_LICENSE_RESET_2FA` | — | `1` clears stored 2FA enrollment at startup (lockout recovery, audited; remove after use) |

At startup the server logs its Ed25519 public key (base64, raw 32 bytes).
Pin that key in the client (or fetch it once from `/api/v1/health` over a
trusted channel); entitlements are only trustworthy against a pinned key.

## Data directory

```
data/
  store.json        all state (0600)
  store.json.bak    previous good state (0600)
  signing_key       Ed25519 private key, base64 (0600) — back this up, keep it secret
  session_secret    generated session secret (0600), if env secret not set
```

Back up the whole directory. Losing `signing_key` means previously issued
entitlements will not verify against a new key; leaking it means anyone can
forge licenses.

### Why a JSON file store?

The expected scale is a single-operator license server: businesses,
licenses, activations, notifications, and an audit log — thousands of
records, low write rate (activations/heartbeats). A single JSON document
with a mutex, atomic temp-file + fsync + rename persistence, a `.bak` of the
previous good state, and rollback on persist failure gives durable,
concurrent-safe, restart-persistent state with zero external dependencies
and trivial backup/inspection. It is not a multi-instance or high-write
database: run exactly one server process per data directory. If scale ever
demands it, the store layer (`store.go`) is the single place to swap in
SQLite/Postgres.

## Protocol

All responses are JSON. Errors are generic: `{"ok":false,"error":"<code>"}`.
Request bodies are capped at 64 KiB. Per-IP rate limiting applies
(600 req/min general, 10 logins/5 min).

### `GET /api/v1/health`

```json
{"ok":true,"version":"1","public_key":"<base64 raw 32-byte Ed25519>","server_time":1234567890}
```

### Activation: `POST /api/v1/trial/activate`, `/api/v1/license/activate`, `/api/v1/license/renew`

Request:

```json
{
  "code": "HELIUM-XXXX-XXXX-XXXX-XXXX",
  "device_id": "…",
  "business_fingerprint": "…",
  "device_fingerprint": "<hex hash>",
  "device_signals": ["<hex hash>", "…"],
  "business_identity_hashes": ["<hex hash>", "…"],
  "consent": true,
  "business": {"name":"…","owner_name":"…","username":"…","phone":"…",
               "tax_id":"…","address":"…","os":"…","app_version":"…"}
}
```

Response:

```json
{"ok":true,"entitlement":"<b64url(payloadJSON)>.<b64url(ed25519sig)>",
 "plan":"pro","kind":"paid","expires_at":1234567890,
 "server_time":1234567890,"public_key":"…"}
```

Entitlement payload (signature is over the raw payload JSON bytes;
base64url is unpadded):

```json
{"v":1,"license_id":"lic_000001","plan":"pro","kind":"paid",
 "device_id":"…","business_fingerprint":"…",
 "issued_at":1234567890,"expires_at":1234567890,"features":["write"]}
```

Rules:

- **Trial**: code is exactly `Helium` (trimmed, case-insensitive), 14 days,
  `kind:"trial"`, `plan:"trial"`. The full trial is **server-claimed only**:
  each claim is a first-class server record (`id`, `device_fingerprint`,
  `device_signals[]`, `business_identity_hashes[]`, `business_fingerprint`,
  `device_id`, `claimed_at`, `expires_at`, `status`
  `active|reset|expired`, `license_id`), so deleting local client state or
  reinstalling does not reset it. `device_fingerprint` (hex hash) is
  required for a trial claim. A second trial is refused atomically if any
  non-reset claim matches on exact `device_fingerprint`, **≥2 overlapping
  `device_signals`**, any `business_identity_hash`, or the same
  `business_fingerprint`/`device_id` — even with a fresh install/device id.
  The only resume path is the exact same `device_id`+`business_fingerprint`
  while the trial is active. A genuinely different device+business may
  trial. An admin can reset a claim (dashboard → دوره‌های آزمایشی) for a
  legitimate hardware change; resetting disables the old trial license and
  allows a new claim.
- **Identity hashes**: trial/license/heartbeat requests carry
  `device_fingerprint` (hex hash), `device_signals` (array of hex hashes,
  domain-separated client-side), and `business_identity_hashes` (array of
  hex hashes of normalized tax/phone/business-name+owner). The server
  validates hex format (16–128 hex chars, ≤64 per array) and stores **only
  the hashes** — raw serials/MACs/tax ids are never sent, stored, or
  logged; non-hex values are rejected with `invalid_request`.
- **Paid codes**: `HELIUM-XXXX-XXXX-XXXX-XXXX` (80 bits of entropy). Only
  the SHA-256 hash of the normalized code is stored; the plaintext is shown
  once at creation in the dashboard. Code entry is case-insensitive and
  hyphens/spaces are optional.
- Activation binds `device_id` + `business_fingerprint`. Re-activating the
  same binding with the same code returns the existing entitlement without
  consuming a slot or extending expiry. New bindings count against
  `max_activations` (default 1).
- **Renew** with a new code extends from `max(now, current expiry for the
  same binding)` plus the new code's duration.
- Revoked/disabled licenses refuse activation and heartbeat entitlement.
- Business details are stored only when `consent` is true; otherwise only
  ids/status/last-seen are kept (and previously stored details are cleared).

Error codes: `invalid_request`, `invalid_json`, `request_too_large`,
`invalid_code`, `trial_already_used`, `max_activations_reached`,
`license_revoked`, `license_disabled`, `license_expired`, `rate_limited`.

### `POST /api/v1/business/heartbeat`

```json
{"device_id":"…","business_fingerprint":"…",
 "device_fingerprint":"<hex hash>","device_signals":["<hex hash>"],
 "business_identity_hashes":["<hex hash>"],"consent":true,
 "business":{…},"license_id":"lic_000001","app_version":"…","os":"…"}
```

Returns `{ok, server_time, revoked, status, expires_at}` plus a fresh
`entitlement` (and `plan`/`kind`/`public_key`) when a valid license/trial
exists for the binding. `status` is one of `active`, `trial`, `expired`,
`revoked`, `disabled`, `none`. A revoked/disabled license yields
`revoked:true` and no entitlement.

### Notifications

- `GET /api/v1/notifications?device_id=…&business_fingerprint=…` →
  `{ok, notifications:[{id,title,body,url,created_at}]}` — active broadcast
  notifications plus those targeted at the fingerprint, device, or business
  id, excluding ones this device already acked.
- `POST /api/v1/notifications/ack` `{"device_id":"…","ids":["ntf_000001"]}`
  → `{ok:true}`.

## Admin dashboard

`GET /admin` serves a self-contained, Persian-only RTL dashboard (no
external assets; Helium design system, Jalali dates, Persian digits):
overview stats, business search/list/detail, license
list/create (code shown once)/revoke/disable/enable/extend, activations,
trial claims list/search/reset (allow new trial),
notification compose (broadcast or targeted)/list/deactivate, security
settings (2FA), and the audit log. All user data is rendered via
`textContent`.

Auth: `POST /admin/login {"password":"…"}` sets an HttpOnly,
SameSite=Lax session cookie (Secure over HTTPS; 12 h TTL). Mutations require
the `X-CSRF-Token` header (token from login / `GET /admin/me`). Login is
rate-limited. Sessions are stateless signed cookies, so logout clears the
cookie client-side; a replayed cookie remains valid until expiry — rotate
`HELIUM_LICENSE_SESSION_SECRET` (or delete `data/session_secret`) to
invalidate all sessions immediately.

### Two-factor authentication (TOTP)

Admin login supports TOTP (RFC 6238: HMAC-SHA1, 30 s step, 6 digits,
±1 step window, replay protection — each step is accepted once) plus
one-time recovery codes (shown once at enrollment, stored hashed).

- **Enroll** in the dashboard under تنظیمات امنیت (security settings):
  confirm the password, scan the QR code (generated server-side, stdlib
  only) or type the secret manually, then confirm with a code from the
  authenticator app. Eight recovery codes are shown once — store them
  safely. Disable and recovery-code regeneration require the password
  plus a current code.
- **Login** becomes two-step once enrolled: the password step returns
  `two_factor_required` with a 5-minute pending session that cannot access
  the admin API; `POST /admin/login/2fa {"code":"…"}` (CSRF header
  required, rate-limited) completes login. A recovery code also works as
  the second factor, exactly once. Persian/Arabic digits are accepted.
- **Provision from env** instead: set
  `HELIUM_LICENSE_ADMIN_TOTP_SECRET` to a base32 secret. 2FA is then
  always required and dashboard enrollment/disable is refused until the
  variable is removed.
- **Require enrollment**: `HELIUM_LICENSE_REQUIRE_2FA=1` forces enrollment
  before any admin API access (the password step returns
  `enrollment_required` with a session that can only reach the security
  endpoints). In dev mode (`HELIUM_LICENSE_DEV=1`) 2FA is optional unless
  enrolled or required; if enrolled it is always required.
- **Lockout recovery**: stop the server and run
  `HELIUM_LICENSE_DATA_DIR=./data ./helium-license reset-2fa`, or start
  once with `HELIUM_LICENSE_RESET_2FA=1` (then remove it). Both clear the
  stored enrollment and write an audit entry. If the secret came from
  `HELIUM_LICENSE_ADMIN_TOTP_SECRET`, remove that variable too.
- The TOTP secret lives only in the 0600 store file (or the env var); it
  is returned by the API only during enrollment and never logged.

Admin JSON API (session required, CSRF on mutations):

```
GET  /admin/me
POST /admin/login | /admin/login/2fa | /admin/logout
GET  /admin/api/security
POST /admin/api/security/2fa/enroll {password,code?} -> {secret,otpauth_uri,qr_rows}
POST /admin/api/security/2fa/confirm {code} -> {recovery_codes}
POST /admin/api/security/2fa/disable {password,code}
POST /admin/api/security/2fa/recovery {password,code} -> {recovery_codes}
GET  /admin/api/stats
GET  /admin/api/businesses?q=&limit=&offset=
GET  /admin/api/businesses/{id}
GET  /admin/api/licenses
POST /admin/api/licenses {plan,duration_days,max_activations,note} -> {license, code}
POST /admin/api/licenses/{id}/revoke|disable|enable|extend {days}
GET  /admin/api/activations
GET  /admin/api/trial-claims?q=&limit=&offset=
POST /admin/api/trial-claims/{id}/reset
GET  /admin/api/notifications
POST /admin/api/notifications {title,body,url,target_type,target_value}
POST /admin/api/notifications/{id}/deactivate|activate
GET  /admin/api/audit
```

`target_type` is `broadcast`, `fingerprint`, `device`, or `business`
(business id as shown in the dashboard).

## Affiliates (sales partners)

The admin registers affiliates in the «همکاران فروش» tab: name, unique
username, optional email/phone, commission rate (percent, stored as
basis points), referral code (auto-generated `HEL-XXXXXX`, editable),
active toggle. On create (and on password reset) the generated password
is shown **once** in a copyable box so the admin can send the
username/password to the affiliate manually — there is no email/SMS
sending. Only a salted PBKDF2 hash is stored; reset/disable invalidates
affiliate sessions. Delete is refused when the affiliate has
commissions, businesses, or assigned licenses (disable instead).

Affiliates sign in at `/affiliate` (separate session cookie, CSRF, rate
limit; admin and affiliate sessions cannot call each other's APIs) and
see only their own data: referral code, rate, earned/pending/paid
totals, referred businesses (name/status/plan/expiry/commission — no
contact details), commission ledger, and payout history, in the same
Persian design system. They can change their own password.

Affiliates create licenses for their own clients in the «مجوزهای من»
tab: plan, duration, activation limit, client/buyer note, and sale
price (تومان). The generated code is shown **once** (copyable) for the
affiliate to give to the client; only its hash is stored. The license
is automatically assigned to the creating affiliate
(`created_by_affiliate_id` recorded and audited), and client activation
creates the usual commission (price × rate snapshot; price 0 earns
zero, warned in the UI). Affiliates list and act on (disable/enable/
revoke/extend) **only licenses they created** — admin and other
affiliates' licenses return 404. The admin retains full control and
sees the creator (مدیر / affiliate name) in the licenses tab, with a
creator/affiliate filter.

The admin can set per-affiliate license-creation limits (in the
affiliate form, audited on change): maximum duration days, allowed
plans (empty = all), minimum sale price floor (تومان), and a monthly
license-creation cap (UTC calendar month; 0 = unlimited). Limits are
enforced server-side with Persian errors (`duration_limit`,
`plan_not_allowed`, `price_below_minimum`, `monthly_cap_reached`); the
duration cap also bounds affiliate extends. Disabled affiliates
cannot log in or create licenses.

Attribution and commissions:

- Trial claim, license activation/renewal, and heartbeat accept an
  optional `affiliate_code`. The first valid code from an active
  affiliate wins (first-touch) and client codes never change it later;
  the admin can reassign a business's affiliate manually (audited).
- License creation optionally assigns an affiliate and a sale price
  (`price_minor`, integer تومان; existing licenses have price 0). A
  license-assigned affiliate takes precedence for that activation's
  commission.
- A commission ledger entry is created on each new paid activation
  (including renewal with a new code): `price × rate` with the rate
  snapshot at that time, integer math, idempotent per activation.
  Trials earn nothing. Status flow: pending → approved → paid (admin,
  audited). Revoking a license cancels its pending commissions; paid
  entries stay with a note.

Admin API additions:

```
GET  /admin/api/affiliates
POST /admin/api/affiliates {name,username,email,phone,commission_bps,referral_code,active,
     max_duration_days,allowed_plans,min_price_minor,monthly_license_cap}
POST /admin/api/affiliates/{id}/update|reset-password|delete
GET  /admin/api/commissions?affiliate_id=
POST /admin/api/commissions/{id}/approve|paid|cancel
POST /admin/api/businesses/{id}/affiliate {affiliate_id}
POST /admin/api/licenses {..., affiliate_id, price_minor}
GET  /admin/api/licenses?creator=admin|affiliate&affiliate_id=
POST /affiliate/login {username,password}
GET  /affiliate/api/overview
GET  /affiliate/api/licenses
POST /affiliate/api/licenses {plan,duration_days,max_activations,note,price_minor}
POST /affiliate/api/licenses/{id}/disable|enable|revoke|extend
POST /affiliate/api/change-password {current_password,new_password}
```

## Deployment notes

- Put the server behind HTTPS (reverse proxy) in production: license codes,
  business details, and the admin password travel over this connection.
  Set `HELIUM_LICENSE_TRUST_PROXY=1` only when the proxy is yours and it
  overwrites `X-Forwarded-For`.
- Run one instance per data directory; the JSON store is not shared.
- Back up the data directory (especially `signing_key`) regularly.

## Development

```sh
go vet ./...
go test ./...        # auth/CSRF, activation/renew/revoke/max, trial
                     # anti-cheat claims (reinstall/identity/reset),
                     # businesses, notifications, token tamper,
                     # persistence, size/rate limits, concurrency
go build -o helium-license .
./helium-license version
```
