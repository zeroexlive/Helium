# Helium networking (LAN host + accountant clients)

One Helium system is the **host**. Its existing SQLite workspace is the
only business database. Other Helium systems connect as clients over the
local network and read/write the same host data at the same time. There
is **no artificial limit** on the number of authenticated accountant
clients; practical capacity is the host computer, operating system, and
SQLite resources. The host's local user can keep working at the same
time.

This is a LAN feature. Do not expose the host port to the internet and
do not port-forward it. The host computer must stay on, awake, and
running Helium while accountants are connected. If the host is offline,
clients cannot work and Helium does not silently fall back to local
business data.

## Roles

| Role | Persian | Permissions |
|---|---|---|
| `owner` | مالک | Full business and administration access |
| `accountant` | حسابدار | Business read/write; no user management, networking administration, backup/restore, fiscal close, or business-admin settings |
| `viewer` | مشاهده‌گر | Read-only |

Permissions are enforced on the host for every RPC method, not only in
the client GUI. Network accounts must have a password. An account
without a password is refused for network login.

## Host setup

1. On the host system, create or open the business workspace.
2. Open **کاربران و دسترسی** (Users and access).
3. Create each accountant user with role **حسابدار** and set a password.
   Create viewers with role **مشاهده‌گر** if needed.
4. Open **تنظیمات → شبکه** (Settings → Networking), or **شبکه** in the
   management navigation.
5. Choose the host port (default `47110`) and enable the host.
6. Optionally enable **شروع خودکار** so the host starts when Helium
   launches.
7. Give accountants one of the LAN addresses shown on the host screen,
   the port, and the host certificate fingerprint.
8. If the firewall asks, allow Helium on the private/local network only.

The networking screen shows the connected accountant count and list
(username, device, IP address, connected since) with a disconnect
action for each connection. There is no maximum-client indicator
because there is no product client limit.

## Client setup

A fresh client does not need a local business or sample data.

1. On the welcome screen choose **اتصال به میزبان**, or open
   **تنظیمات → شبکه** in an existing installation.
2. Enter the host LAN address or hostname, port, username, device name,
   and password.
3. Choose **بررسی میزبان**. This connects with TLS and reads the host
   business name and certificate fingerprint without sending the
   password.
4. Compare the fingerprint with the fingerprint shown on the host
   system. Confirm it only if it matches exactly.
5. Choose **اتصال**. The password is sent only after fingerprint
   confirmation and is never saved on the client.

The confirmed fingerprint is pinned in the client's local networking
configuration. If a later connection presents a different fingerprint,
Helium stops before sending the password. Only confirm a new
fingerprint if the host certificate was intentionally replaced and the
new fingerprint was verified on the host screen.

Client startup goes to the host connect screen. If the host is offline,
the client can retry, change settings, or explicitly switch to local
mode. Switching to local mode does not delete the local workspace.

## What works remotely

The client uses a remote core/RPC proxy, so existing GUI workflows run
against host data: dashboard, chart, notifications, search, route
tables, reports with date range, lists/pickers/lookups, document
details/lines, contacts/products/warehouses/cash/accounts, sales,
purchases, returns, quotations, drafts, duplicate/void/delete-draft,
payments, expenses, transfers, cheques, stock adjust/count/transfer,
manual journals, opening balance (owner), business settings and fiscal
actions (owner), users (owner), and own password change.

Invoice and report PDFs are generated on the host, returned as bytes,
and saved by the client to the chosen local path. CSV export is written
locally by the client from host table data.

Appearance/theme and networking configuration are local to each system.
Backup and restore are host-local only.

## Security model

- Embedded TLS server in the host Helium process (OpenSSL, TLS 1.2+).
  There is no plaintext fallback. If OpenSSL was not available at build
  time, the GUI shows networking as unavailable.
- The host generates a self-signed certificate and private key in its
  app data directory (`network-host/`). The key is stored with private
  permissions where the OS supports them. Existing corrupt or
  mismatched certificate material is an error and is never silently
  replaced.
- Clients pin the SHA-256 certificate fingerprint after explicit user
  confirmation. A mismatch hard-fails before the password is sent.
- Typed, versioned, length-prefixed RPC protocol (v7; carries
  per-item line discounts, document assignee, user and buyer
  profile/timeline reads, contact details, payment-screenshot
  attachment upload/download, dashboard-home aggregates, and
  product barcode lookup/assignment for invoice scanning
  (accountant clients resolve barcodes on the host; viewers are
  read-only) — older hosts/clients are rejected and
  must upgrade together) with frame limits (16 MiB frame, 12 MiB
  client request so a 10 MiB screenshot fits) and timeouts. Clients
  cannot send arbitrary SQL, file paths, or raw C structs. Attachment
  bytes live only in the host workspace DB; they are never sent to
  the licensing server.
- Login uses host workspace users, generic errors, and persistent
  throttling. Sessions are bound to the TLS connection.
- Account role, active state, and password verifier are rechecked on
  every RPC. Deactivation, role change, or password change takes effect
  immediately; a password change disconnects the existing network
  session.
- Audit records for network work include
  `username@device (IP)`. Document creator is stamped by the host
  from the authenticated connection; clients only choose the
  assignee (an active user). Profile/timeline RPCs enforce
  owner-sees-all, others-own-only on the host. Buyer-profile reads
  are open to every authenticated role; attachment add/delete and
  contact-detail updates require owner/accountant (viewer view-only,
  license read-only view-only), enforced on the host.
- Each connection uses its own SQLite connection to the host database
  with WAL and busy timeout. Mutating RPCs are serialized on the host
  to avoid stock/journal races. Invoice and payment submissions use
  idempotency keys.
- Only unauthenticated handshakes are bounded as a denial-of-service
  guard. Authenticated clients are not product-limited.

## Backup responsibility

Back up the host workspace on the host system. Clients do not have a
copy of the business database. Appearance and networking settings on a
client are local configuration, not business backup data.

## Limits

- LAN only by design; do not expose to the internet.
- Host must stay on and reachable. There is no offline client copy of
  business data and no database-file synchronization or merge.
- Practical client capacity depends on host CPU, memory, network,
  operating-system sockets/threads, and SQLite contention.
- A disconnect during a mutation can leave the outcome unknown to the
  client. Helium reports this honestly; check the host before retrying
  non-idempotent work. Invoice/payment retries reuse the pending
  idempotency key in the GUI.
- Alpha software: not production-ready, not audited, and no tax
  compliance claim.
