# Limitations (honest list)

- Alpha software. Not production-ready, not audited, no regulatory or
  Iranian tax compliance claim. Tax integration and payroll are out of scope.
- Persian text: static text and all text fields render shaped/joined via
  CUI `CUI_TEXT_SHAPING` plus a custom RTL text field (logical-order UTF-8
  buffers, cluster backspace/delete, cursor movement, selection,
  copy/cut/paste, Tab order) in Vazirmatn (see README). Remaining limits:
  no IME composition handling of our own (committed text only), caret
  placement in heavily mixed-direction strings is approximate, and
  multi-line note fields edit as a single logical line.
- Printing: invoice and report PDF export are implemented (A4/A5/80mm thermal,
  multi-page with repeated table header, embedded subset Vazirmatn) via
  Cairo/Pango when those libraries are found at build time
  (`HELIUM_PDF`, default on; without them the export returns a clear
  error). There is still no direct-to-printer pipeline; print the PDF
  with the OS viewer. Windows PDF build is covered by the prepared CI workflow (landing pending) but its first hosted run is still pending.
- Login/onboarding: protected accounts always log in at startup (never
  auto-login; only business/username remembered), unprotected go to the
  dashboard. Passwords are Argon2id via libsodium when available
  (ops=2, mem=16 MiB), else PBKDF2-HMAC-SHA256 via OpenSSL; legacy
  PBKDF2 verifiers upgrade on login. Recovery key is 160-bit CSPRNG,
  verifier only. Generic auth errors with persistent capped throttling.
  Local login is not disk encryption and does not protect against an OS
  administrator. Gaps: encrypted-backup decryption not implemented,
  no setup operation key, window-close during setup has no cancel
  confirmation, password visibility resets on navigation (not focus
  loss), service-layer session/role checks are UI/startup gating only,
  business switching is manifest/choose/restore-to-new only, auto-backup
  is a persisted preference without a scheduler, English LTR onboarding
  is incomplete.
- Backdated stock-affecting edits are not replayed; posted-document
  revision (reverse-and-replace with dependent returns/payments) is not
  implemented — void-by-reversal is available instead.
- Invoice/payment/stock forms have searchable pickers; return source is
  chosen by document number (no source picker/eligible-lines UI yet).
  Appearance Latin-digit display and full English LTR localization are
  partial (preference stored; brand/direction only). XLSX export,
  posted-document revision, and direct printing are not implemented.
  See FEATURE_MATRIX.md for the full per-route audit.
- Reports: Jalali date-range filtering and report PDF export are
  implemented. Period reports (sales/profit/ledger/cash/returns)
  filter transactions in [from,to] inclusive; snapshot reports
  (contacts/stock/balance/trial) are as-of the end date (start date
  does not narrow them; the UI says so). Balance sheet groups by
  account group only. Discounts are entered as percents (basis
  points, half-up computed amounts stored alongside): per-item
  discount on each line first, then the optional whole-invoice
  discount on the net subtotal, then tax. `line_total` is net of
  the per-item discount; returns must match the original line
  percent. Network protocol v7 carries per-item discounts, document
  assignment, user/buyer profiles, payment-screenshot
  attachments, dashboard-home aggregates, and product barcode
  lookup/assignment; older hosts/clients must upgrade together.
- User profiles: creator/assignee attribution starts with migration
  v6; legacy documents are backfilled only where the audit actor
  reliably maps to a user and otherwise remain in the owner's
  unassigned bucket. Jalali timestamps are stored as
  `YYYY/MM/DD HH:MM:SS` text in host/local time beside canonical UTC;
  changing the host timezone does not rewrite stored Jalali text.
  The GUI timeline shows at most 512 events (no pagination/export),
  and only active users can be newly assigned.
- Buyer profiles are a financial log only (invoices, related and
  standalone payments, returns), not a full action log; the GUI
  timeline shows at most 512 events. Payment screenshots are PNG/
  JPEG/WebP up to 10 MiB stored as DB BLOBs; WebP bytes are stored
  and downloadable but CUI/stb_image cannot decode WebP, so WebP
  thumbnails/viewer show a placeholder instead of a preview.
- Hover/pressed feedback uses CUI's native state painting plus custom
  canvas states for sidebar nav and quick-action tiles; CUI solid
  primary/danger buttons mix toward the background on hover (lighter
  in light mode, darker in dark mode) and pressed sits between rest
  and hover, and hoverable cards (buyer invoice blocks) lift with a
  stronger border but have no distinct pressed fill in CUI.
- Barcode/QR scanning: decoding needs ZXing-C++ at build time
  (`HELIUM_BARCODE`, default on; Debian/Ubuntu `libzxing-dev`,
  vcpkg `nu-book-zxing-cpp`). Without it the scan dialog shows an honest
  unavailable state and only manual/USB keyboard-wedge entry works.
  Live camera capture: Linux V4L2 (YUYV/MJPEG/GREY/RGB24/BGR24) and
  Windows Media Foundation (IMFSourceReader, RGB32/NV12/YUY2,
  friendly-name device selector; Windows privacy settings must allow
  desktop apps to use the camera), both up to 1920x1080 with
  PNG/JPEG image-file and manual fallback. No torch/focus controls.
  The build VM has no camera, so live capture is not verified on
  real hardware on either OS (Windows code is cross-compiled with
  zig x86_64-windows-gnu and frame conversion is unit-tested;
  MSVC/hosted CI and a real Windows camera remain unverified);
  image-file decoding of generated QR/EAN-13/Code128 codes is
  test-verified. Product
  barcodes are unique among active products (migration v8);
  archived products free their barcode.
- Responsive layout is verified on Linux/Xvfb screenshots from
  720x520 (minimum window) to 1920x1080 and at 200% zoom; below
  720x520 the window cannot shrink further, and narrow tables hide
  low-priority columns (noted in UI; details/CSV carry all data)
  instead of horizontal scrolling.
- Windows/MSVC: portability layer + GitHub Actions workflow (Linux GCC + Windows MSVC/vcpkg, ctest, artifacts) prepared locally, landing pending GitHub App workflow-file permission; verified on Linux with GCC in this VM, first hosted Windows run still pending — not yet claimed working.
- Networking is LAN host/client only: one host workspace is the only
  business database, authenticated clients have no artificial product
  limit (capacity is host/OS/SQLite resources), and the host must stay
  on/reachable. Do not expose the host port to the internet. Clients
  have no offline business-data copy and no DB-file sync/merge; backup
  and restore are host-local. TLS uses a self-signed host certificate
  with client fingerprint pinning. See `docs/NETWORKING.md`.
- Licensing: the Go license server (`server/license/`) is not deployed
  and no public endpoint exists; the compiled default is
  `http://127.0.0.1:8090`. The 14-day `Helium` trial is server-claimed
  (one per hashed device/business identity); offline only a 72-hour
  provisional grace applies. Without a valid entitlement the app is
  read-only. Local licensing is not tamper-proof against reverse
  engineering. See `docs/LICENSING.md`.
- First opening shows onboarding/setup or connect-to-host. No sample or predefined
  business data is shipped; a fresh install is empty until the user
  creates their business (chart-of-accounts baseline excepted).

## UI Action Contract v2 status
821 named actions inventoried in `UI_ACTION_MATRIX.md` / `ui_actions.json`:
103 implemented (registered route.action dispatch or explicit removal),
718 partial (real handler exists; full per-action oracle — disabled/stale/
permission/rollback/actual UI event — not yet run per action). Posted
document correction/revision and backdated recosting remain blocked;
Windows/MSVC CI first run pending; XLSX and direct-to-printer pipeline not implemented
(CSV + PDF only); full English LTR/Latin digits partial.
