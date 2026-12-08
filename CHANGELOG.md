# Changelog
## Unreleased
- Design system applied to every app page (79 routes audited against
  the approved dashboard): shared page header (mint icon tile + 28
  title + subtitle, contextual primary-action icon, redundant
  overview button removed), cards radius 16 with resting shadow,
  section titles with mint icon tiles, mint rounded table headers
  with deep-green labels, dark-aware status chips, icon-tile empty
  states, outline pagination with disabled states, report cards and
  settings/network/license/invoice sections in the same component
  language. Legacy slate table-header/zebra colors removed. Dark,
  accent, high-contrast, zoom, responsive and hover/pressed states
  preserved; no functionality changes.
- Windows camera support for barcode scanning: the scan dialog now
  captures live video on Windows via Media Foundation
  (IMFSourceReader worker thread, device enumeration with friendly
  names in the selector, RGB32/NV12/YUY2 conversion to the same
  preview/decode path, Persian errors for no device, privacy-denied
  with Settings hint, device busy/preempted and unsupported format;
  clean stop via Flush + bounded join). Linux V4L2 path unchanged.
  Frame conversion (stride/bottom-up RGB32, NV12, YUY2) is unit
  tested in `tests/test_scan.cpp`; the Windows translation unit
  cross-compiles and links with zig x86_64-windows-gnu against
  mf/mfplat/mfreadwrite/mfuuid/ole32. No real Windows camera or
  MSVC/hosted CI run yet, so live Windows capture is unverified on
  hardware.
- Camera QR/barcode invoice item adding: «اسکن بارکد» in the sale,
  purchase, return, quotation and draft editors opens a scan dialog
  with live Linux V4L2 camera preview (worker thread, YUYV/MJPEG/
  GREY/RGB24/BGR24, device selector, Persian device/permission
  errors), throttled local decoding via optional ZXing-C++
  (`HELIUM_BARCODE`, vcpkg `nu-book-zxing-cpp`; QR, DataMatrix, Aztec,
  PDF417, EAN-13/8, UPC-A/E, Code128/39/93, ITF, Codabar), and
  continuous scanning that adds one unit per scan with ~1.2 s
  same-code debounce, merging into the existing line while keeping
  its price and per-item discount. Unknown codes offer creating a
  product with the barcode prefilled (then resuming the invoice) or
  assigning the barcode to an existing product via the picker.
  PNG/JPEG image-file decoding («افزودن از تصویر»), manual entry and
  USB keyboard-wedge scanners work without a camera; without ZXing
  the dialog shows an honest Persian unavailable state. (Windows
  live camera capture was added later; see above.) Product barcode is stored (migration v8, unique among
  active products, empty allowed), editable in the product form
  («بارکد»), shown in the product list, and looked up by exact
  barcode with SKU fallback (Persian/Arabic digits normalized).
  Network protocol v7 carries barcode lookup/assignment so
  accountant clients scan against the host; viewers stay read-only.
  Verified by generated QR/EAN-13/Code128 decode tests and image
  decode screenshots; no real camera exists in the build VM, so
  live capture is unverified there.
- Mouse hover + click (pressed) effects app-wide: interaction tokens
  (HOVER/ACTIVE/BORDER_STRONG/CONTROL_*) now set centrally in
  `apply_theme`, derived from the resolved appearance accent (default
  green hover ~= mint, pressed deeper mint; dark/high-contrast mix
  further), so every CUI button/icon-button/menu-item/select/checkbox/
  switch/segmented/card inherits consistent states with pointer cursor
  and focus ring; sidebar nav canvas gains hover mint + darkened
  text/icon, pressed deeper mint, selected deep-green pill lightens on
  hover/darkens on press, Tab focus + Enter/Space + focus ring,
  collapsed-rail tooltip; dashboard quick-action tiles are whole-tile
  click targets with hover/pressed/focus; table rows and dashboard
  transaction/activity rows tint on hover/press; RTL text fields
  strengthen border on hover. Screenshot-only mouse injection
  (`HELIUM_SHOT_MOUSE`, inert without `--screenshot`) for deterministic
  hover/pressed captures.
- Affiliates create licenses for their own clients («مجوزهای من» tab:
  plan/duration/activation limit/client note/sale price, code shown
  once hash-only, auto-assigned to the creating affiliate, commission
  on client activation; own-license list with status/expiry/commission
  and disable/enable/revoke/extend, strict scoping). Admin per-affiliate
  limits (max duration, allowed plans, minimum price, monthly creation
  cap) enforced server-side and audited; admin licenses tab shows the
  creator (مدیر/affiliate) with creator/affiliate filter.
- Affiliate (sales partner) system: admin «همکاران فروش» tab registers
  affiliates with commission rate + referral code and shows the
  generated username/password once to send manually (PBKDF2 hash only,
  reset/disable invalidates sessions); separate Persian affiliate
  dashboard at /affiliate (own businesses/commissions/payouts only,
  session isolation from admin); first-touch referral attribution from
  trial/activation/heartbeat `affiliate_code` (desktop «کد معرف» field
  in setup + Settings → مجوز و اشتراک), license-assigned affiliate +
  sale price on license creation, commission ledger on paid activation
  (price × rate snapshot, idempotent, revoke cancels pending),
  approve/pay flow audited.
- Setup layouts restyled to the approved New Layouts v2 logo + design
  system on every setup screen (welcome, business, fiscal,
  warehouse/cash, admin/protection, recovery key, backup/appearance
  incl. license section card with trial chip, review, success, login
  + login error, account selection, security/set/change/remove
  password, restore + restore review, cancel setup, startup error,
  connect-to-host): deep-green brand panel with Lucas's approved logo
  on a white tile (compact logo header when stacked small), mint icon
  tiles, stepper with mint/green-check completed + filled current,
  info/warning/error notice tints, radius 8/12/16, Vazirmatn scale,
  illustration/background SVGs and onboarding tokens recolored from
  the old teal to the new greens. Setup/security logic unchanged.
- Approved New Layouts v2 design + logo: Lucas's provided
  `helium-approved-logo.png` (two green strokes + Helium wordmark,
  cropped/downscaled, embedded as base64 text in
  `src/helium_mark_asset.h`) replaces the previous logo everywhere:
  sidebar (full logo; H mark when collapsed; light tile in dark
  mode), onboarding/welcome/login brand panel, invoice detail/print,
  invoice PDF A4/A5/thermal, and report PDF. Design tokens from the
  approved board applied app-wide (dark green #064E3B, primary
  #16A34A, mint #DCFCE7, background #F3F4F6, text #111827, info
  #0EA5E9, error #EF4444, warning #F59E0B, success #22C55E;
  Vazirmatn scale 32/24/20/16/14/12/11; radius 4/8/12/16; spacing
  4/8/12/16/24/32; `assets/tokens.json`), with a coherent dark
  variant; appearance accent/high-contrast/zoom still apply (default
  accent is now the approved primary). Sidebar active item is a
  deep-green filled pill; top bar has search pill with ⌘K hint,
  green quick-action button, help popover with real shortcuts,
  notification bell with unread count, and profile menu.
- Dashboard rebuilt to the approved layout with real database data
  only (new core `hl_dashboard_home_data`): «داشبورد مالی» title,
  Jalali date-range selector (ماه جاری/۳۰ روز گذشته/امروز/سال جاری)
  filtering expense donut + latest transactions, four metric cards
  (فروش امروز/ورودی وجه/خروجی وجه/جریان خالص) with icon tile,
  تومان amount, 14-day sparkline, and computed % change vs
  yesterday («—» when no baseline), monthly نمای کلی عملکرد
  bar+line chart (فروش/سود خالص, Jalali months), هزینه‌ها بر اساس
  دسته‌بندی donut with category percentages (honest empty state),
  عملیات سریع tiles wired to real routes, نمای کلی حساب‌ها with
  real balances, آخرین تراکنش‌ها table with ورودی/خروجی chips
  (click opens document), and فعالیت‌های اخیر from real documents.
  No sample/predefined values; empty workspace shows honest zeros.
  Network protocol bumped to v6 for the dashboard-home RPC; older
  hosts/clients must upgrade together.
- Buyer-profile invoice blocks: invoices (and returns) on the buyer /
  supplier profile are now Instagram-like status-labeled blocks in
  chronological order (oldest/newest toggle kept) in a responsive
  grid. Each block shows a cover (first payment screenshot, or a
  placeholder), status chip (پرداخت‌شده / پرداخت جزئی / پرداخت‌نشده /
  پیش‌نویس / پیش‌فاکتور / قطعی / ابطال‌شده / مرجوعی), number, kind,
  Jalali timestamp, total, paid/remaining, and item/payment/
  screenshot counts; the whole hoverable block opens invoice detail.
  Payments (related + standalone) stay listed below the blocks;
  همه/فاکتورها/پرداخت‌ها filters keep working. Invoice detail now
  always shows the full price breakdown (gross, item discounts,
  subtotal, whole-invoice discount %/amount, tax, total/paid/
  remaining) and a related-payments list (allocated + immediate,
  amount/cash/Jalali timestamp) beside items/prices/discounts and
  payment screenshots. Core timeline events carry block counts and
  the cover attachment id; new `hl_document_payments` API. Network
  protocol bumped to v5: older hosts/clients must upgrade together.
- Buyer profiles + payment screenshots: the contact dossier is now a
  buyer profile (پروفایل خریدار; suppliers get the same profile with
  purchase invoices/payments) reachable from the contacts list and
  invoice detail, with company/phone/national + tax id/address header
  (contact details now persist, incl. new `contacts.tax_id`), balance,
  invoiced / invoice-related paid / open / returns / standalone
  totals, and a chronological financial timeline grouped by invoice
  (allocated receipts/payments, immediate settlement, returns, then
  standalone payments; همه/فاکتورها/پرداخت‌ها filters, Jalali
  timestamps, click opens the document). Payment screenshots attach
  to an invoice from the buyer timeline, invoice detail, or while
  recording an allocated payment: migration v7 stores the image BLOB
  in the workspace DB (document, optional allocated payment, derived
  contact, filename, MIME, size, SHA-256, creator/assignee, UTC +
  Jalali `YYYY/MM/DD HH:MM:SS`, optional caption), so backup/restore
  and host networking stay consistent and nothing is sent to the
  licensing server. PNG/JPEG/WebP only, validated by magic bytes,
  max 10 MiB, Persian rejection errors; multiple per invoice;
  thumbnails + full-size zoom/fit viewer + confirmed delete.
  Owner/accountant add/delete, viewer and license read-only view only
  (core + host RPC enforced); add/delete are audited. Network
  protocol bumped to v4 (attachment upload/download RPCs, 12 MiB
  request cap): older hosts/clients must upgrade together. WebP is
  stored/downloaded but CUI/stb_image cannot preview it, so the GUI
  shows an honest placeholder for WebP thumbnails/viewer.
- User profiles with assigned invoice/payment timelines: migration v6
  adds `created_by_user_id`/`assigned_user_id` to documents and
  payments (creator stamped by core from the local session, or by the
  host from the authenticated network connection — never client
  supplied; assignee chosen in the invoice/payment editors, default
  current user, must be an active user). Every document/payment event
  stores canonical UTC `created_at` for ordering plus Jalali timestamp
  text `created_at_jalali` as zero-padded `YYYY/MM/DD HH:MM:SS` in
  host/local time (displayed with Persian digits); audit and journal
  rows carry the same Jalali timestamp. Immediate invoice settlement
  is stored on the invoice and counts once in paid/remaining and as a
  related receipt/payment event. Users list rows and the top-left
  profile popup (پروفایل من) open a profile with counts/totals/open
  amount and a chronological timeline grouped by invoice (related
  allocated receipts/payments, immediate settlement, returns, then
  standalone payments), with all/invoices/receipts filters and
  oldest/newest toggle. Owner views every profile incl. the legacy
  unassigned bucket; accountant/viewer only their own (core + host
  RPC enforced); license read-only can view, not create/assign.
  Legacy documents backfill creator/assignee only where the audit
  actor reliably maps to a user, otherwise stay unassigned. Network
  protocol bumped to v3: older hosts/clients must upgrade together.
- Per-item discount percent: each invoice line (sale/purchase/return/
  quotation/draft) has a تخفیف ٪ input beside quantity/unit price
  (`hl_line.discount_bps`, migration v5 adds
  `document_lines.discount_bps`/`discount_amount`, default 0;
  `line_total` is net). Calculation order: per-item discount
  (half-up per line) → subtotal → optional whole-invoice discount
  percent → tax. `documents.discount` stays the whole-invoice amount
  only. Purchase cost/weighted average uses net line cost after both
  discounts; returns must match the original line percent; duplicate
  preserves it; detail/print/PDF (A4/A5/thermal) show it. Network
  protocol bumped to v2: v1 hosts/clients must upgrade together.
- Licensing: Go license server with embedded admin dashboard in
  `server/license/` (businesses, license codes shown once/hash-only,
  activations, trial claims, broadcast/targeted notifications, audit;
  Ed25519-signed entitlements; Docker/compose; not deployed). Desktop:
  setup + Settings → مجوز و اشتراک endpoint (default
  `http://127.0.0.1:8090`, HTTPS required except localhost) and code
  activation; `Helium` = server-claimed 14-day trial, once per hashed
  device/business identity (reinstall-proof, admin reset), 72-hour
  offline provisional grace with disclosed marker; expired/no
  entitlement = read-only enforced in core + host RPC; encrypted
  AES-256-GCM entitlement file with anti-clock-rollback; <4-day
  reminder banner + notification-center bell popover with server
  messages; consented business-info heartbeat (never financial data).
  See `docs/LICENSING.md`.
- Networking: host-authoritative LAN multi-user in Settings → شبکه.
  One system hosts its SQLite workspace over an embedded OpenSSL TLS
  server with typed RPC; authenticated accountant clients have no
  artificial product limit (verified with 16 concurrent loopback
  clients plus a viewer), practical capacity is host/OS/SQLite
  resources. Fingerprint probe/confirm/pin before password, host
  users with required passwords, owner/accountant/viewer roles
  enforced server-side, audit actor username@device (IP), remote GUI
  workflows + PDF bytes, local appearance/network config, backup
  host-local. Fresh clients can connect from welcome without local
  setup/data. See `docs/NETWORKING.md`.
- Discount is a percentage, not an amount: `discount_bps` (basis
  points) on the invoice API and `documents` (migration v4 backfills
  existing amount-only documents from amount/subtotal; computed
  amount kept for accounting/PDF), percent parser (Persian/Arabic
  digits, decimal), editor label تخفیف درصدی with live computed
  amount, detail/print/PDF show percent + amount. Reporting section:
  Jalali time-range filter on hub + each report page (period reports
  in [from,to]; snapshot reports as-of end date), filtered CSV, and
  branded A4 report PDF export (logo/business/range/page numbers).
- GitHub Actions CI (`.github/workflows/build.yml`, prepared locally;
  landing pending GitHub App workflow-file permission): Linux GCC +
  Windows MSVC Release build/test/artifact matrix (push to main, v*
  tags, PRs, manual dispatch; fail-fast off). Windows deps via vcpkg
  manifest (`vcpkg.json`, pinned baseline) with Argon2id + PDF
  required, DLLs bundled in the artifact. Portability layer
  (`src/core/platform.h`: mkdir/stat/rename/publish/localtime/temp/
  user-data/exe-dir, BCrypt CSPRNG fallback), relocatable
  schema/font lookup next to the executable, MSVC /utf-8. First
  hosted Windows run pending verification.
- All sample/predefined data cleared: `data/sample.sql`, `src/core/seed.c`,
  `hl_seed_sample`/`hl_load_sample_sql`, `--seed`, `--demo-merge`, the
  demo recovery-key path, `sample` columns and sample banners removed.
  Invoice editor no longer preselects first contact/warehouse/cash or
  auto-adds products; pickers are explicit. Fresh install = zero
  business data (chart-of-accounts baseline only). Tests create their
  own temp-DB fixtures.
- Onboarding visuals redone to match the provided design-kit reference
  exactly (`style.css`/`pages.json` dimensions: 1160/990 card, 340px
  brand panel, eyebrow/heading chip/steps/notice/bottom actions/
  footer, kit light+dark palette) using the provided assets:
  `helium-mark.png` embedded as base64 text
  (`src/helium_mark_asset.h`, 192x200 palette PNG) and decoded at
  runtime, `illustration.svg`/`background.svg` drawn shape-for-shape,
  kit SVG icons + tokens copied to `assets/onboarding/` with install
  rules. Screenshots local: `screenshots/ref-*.png`.
- Offline onboarding + local security (`docs/OFFLINE-ONBOARDING-SPEC.md`,
  `src/core/auth.c`, `tests/test_onboarding.c`): split-card welcome/
  setup wizard (business -> fiscal -> warehouse/cash -> admin ->
  recovery-key -> backup/appearance -> review -> atomic create ->
  success), login/login-error, security set/change/remove/rotate,
  restore-to-new, cancel/startup-error states; light+dark, responsive
  stacking at 720x520, no authenticated navigation before login.
  Startup: no workspace -> welcome (no DB created), protected -> login
  (never auto-login), unprotected -> dashboard, corrupt -> error.
  Argon2id via libsodium (ops=2, mem=16 MiB), PBKDF2 fallback/legacy
  upgrade; 160-bit grouped recovery key, verifier only, one-shot
  grants; generic errors + persistent capped throttling. Matrix:
  944 actions, 106 implemented / 838 partial. ctest 7/7 GUI,
  core-only and ASan/UBSan (ASan caught and fixed a recovery-key
  buffer overflow). Screenshots local: `screenshots/onb-*.png`.
- Fully responsive layout (`src/ui/responsive.h`, tested by
  `tests/test_responsive.c`): breakpoints from effective width
  (viewport/zoom) — wide >=1280, medium >=1024, compact >=760,
  small <760; minimum window lowered 1024x768 -> 720x520. Small:
  hamburger navigation drawer (all routes, labels), stacked header
  with full-width search, stacked title/actions, single-column
  forms, stacked invoice lines, tables show 3 priority columns with
  an explicit hidden-columns note (details/CSV keep all columns)
  and row actions wrap under each row. Compact: icons-only sidebar,
  stacked panels, 4 columns. Medium: narrowed sidebar, 5 columns.
  Auto-fit metric/detail/report/appearance grids, wrapping
  toolbars/pagination/action rows, choice chips instead of
  truncating segmented controls when stacked, dialogs/pickers fit
  the viewport. Screenshot matrix local only: dashboard/sales/
  sale-edit/contacts/appearance/setup/login at 1920x1080, 1440x900,
  1024x768, 800x600, 720x520, 1024x768 at 200% zoom, drawer and
  picker at 720x520, all 54 routes at 720x520. ctest 6/6 GUI,
  core-only and ASan/UBSan.
- Zoom (بزرگ‌نمایی) in Appearance: explicit 50-200% control replacing
  the old 80-140% "مقیاس رابط" slider — slider (step 5), +/- steppers
  (step 10), preset chips 75/100/125/150/175/200%, Persian % label,
  live preview with Apply/Cancel/Reset draft semantics (reset is
  draft-only now). Ctrl+Plus / Ctrl+Minus / Ctrl+0 zoom anywhere
  (step 10, persisted immediately, Persian status). Single zoom
  factor drives font_scale + control/row/field/sidebar dimensions
  (no double-scaling); persisted as `ui.zoom` mirrored to legacy
  `ui.scale`, theme JSON export/import carries both and old
  ui.scale-only files still import. Layout verified at 50/100/150/
  200% (1440x900) and 200% at 1024x768: sidebar auto icons-only at
  >=175% (or >=150% narrow), compact stacking, content clamped to
  viewport-minus-sidebar. tests/test_zoom.c covers clamp/step/
  presets/theme back-compat/persistence.
- UI Action Contract v2 tranche (docs/UI-ACTION-CONTRACT-V2.md,
  UI_ACTION_MATRIX.md, ui_actions.json: 821 actions inventoried,
  103 implemented / 718 partial): stable `route.action` dispatch
  registry (`src/ui/action_dispatch.h`) with typed payload
  (entity kind/id, origin route); unknown action = assertion, no
  silent default. §0 defects fixed: cash.new creates a cash/bank
  master record (transfer separate, also per-row), invoice-view
  correction dispatched by actual document kind (posted = revision
  blocked honestly, never hardwired sale-edit), contact tabs scoped
  to the contact with typed ledger/document details, journal detail
  read-only (generated entries never edited), product detail vs
  Kardex distinct (Kardex scoped to product), typed row details
  everywhere (no placeholder invoice-view fallback), domain-specific
  list filters (reports/audit/accounts have no status selector),
  quotation settlement/payment controls removed (validity only, no
  financial effect), stock adjust/count/transfer distinct semantics
  labelled, shield=Backup separate from lock, cheque status from
  lifecycle transitions (register/settle, no editable dropdown),
  login/setup hide authenticated shell/nav, print has no action
  columns. Dirty-navigation guard (Stay/Discard/Save draft),
  destructive confirm dialog with Cancel default, row/detail actions
  disabled without a record. New master editors: cash account,
  chart account, user, warehouse (previously fake/wrong routes).
  Two-record oracles in tests/test_actions.c (sibling-not-fired).
- Persisted session: first use shows initial setup only; completing
  setup and every login save an active session (`session.*` settings,
  no password/token stored), so later launches go straight to the
  dashboard. Explicit lock persists across restart until successful
  login; logout clears the session (next launch = login, config kept,
  business/username prefilled). Legacy configured DBs without a session
  record migrate to an active owner session. Core API
  `hl_session_get/start/lock/logout` with restart tests in
  `tests/test_core.c`.
- Row-button/duplicate-line fixes: every list/picker/search/report/
  invoice-line row now gets a per-row CUI ID scope (`cui_push_id`), so
  جزئیات/تکثیر/باطل/حذف پیش‌نویس/ویرایش/بایگانی/حذف ردیف act on the
  clicked row instead of the first (CUI identity is the label hash).
  Invoice lines: adding a product already present merges quantity into
  the existing row (keeping its price) instead of a duplicate row —
  افزودن ردیف opens the product picker; changing a line's product to
  one already present merges likewise. Removing a line removes exactly
  that line. Line logic factored into `src/ui/invoice_lines.h` with
  `tests/test_lines.c`. Core error banners localized to Persian (no raw
  English/SQLite errors shown).
- Functional-spec tranche (see FEATURE_MATRIX.md): Helium/هلیوم branding,
  gallery nav removed, sidebar collapse/persist, normalized global search
  (contacts/products/documents/commands, Enter/Esc), Ctrl+K/N/S/P
  shortcuts, list status filter/sort/filtered CSV export, searchable
  contact/product/warehouse/cash pickers in invoice/payment/stock forms,
  document details by correct ID + duplicate-to-draft + void with
  dependency check + delete-draft-only, archive/reactivate
  contacts/products, Appearance route (theme light/dark/system, accent
  presets + contrast-validated custom HEX, font/table/icon size, UI
  scale, density, radius, sidebar, zebra/grid, contrast, motion, live
  preview, apply/cancel/reset, validated theme JSON export/import,
  persisted preferences), low-stock/due notifications, user menu + lock,
  PBKDF2-HMAC-SHA256 owner password (OpenSSL) with login verification,
  spec §6.2 acceptance test. Remaining gaps are listed in
  FEATURE_MATRIX.md and docs/LIMITATIONS.md.
- Invoice PDF export: `hl_export_invoice_pdf` (A4/A5/80mm thermal,
  multi-page, embedded Vazirmatn, joined Persian via Cairo/Pango,
  optional dependency), PDF button + page-size choice on the print
  preview and invoice detail screens, and headless
  `--export-pdf DOC_ID|latest PATH [--page a4|a5|thermal]`.
- No data in code: schema + chart of accounts read from
  `migrations/001_init.sql` at runtime; sample data moved to
  `data/sample.sql`, loaded only on explicit `--seed`.
- First opening shows business setup instead of auto-seeding into the
  dashboard; setup creates business/fiscal/warehouse/cash/bank/owner.
- Dashboard chart computed from posted sales/purchases in the database.
- Custom RTL text field: Persian in inputs now displays joined/shaped
  (logical-order buffers, cluster editing, selection, clipboard).
- Vazirmatn v33.003 (OFL-1.1) is the primary UI font, fetched pinned at
  build time and installed with the app; Noto Arabic is fallback only.

## 0.1.0 — first implementation
- Core domain + SQLite layer: schema/migrations, double-entry posting for
  sales/purchases/returns/quotations/drafts, payments with allocation,
  expenses/income, cash transfers, stock adjust/transfer/count/opening,
  cheques, manual journals, void-by-reversal, fiscal locks, audit log,
  backup/restore, weighted-average inventory, integer money.
- Acceptance scenario from the brief verified by tests (inventory 97,
  customer debit 200,000, net sales 300,000, COGS 180,000, gross profit
  120,000, stock value 5,820,000, journals balanced), plus over-return,
  negative-stock rollback, duplicate posting, draft/void, purchase/tax,
  transfer, cheque, fiscal lock, backup/restore tests.
- Native CUI UI: 49 design routes, RTL sidebar/header, dashboard metrics
  and chart, DB-backed tables with search/export/pagination, invoice
  editors with recomputed totals wired to posting, forms wired to the DB,
  reports from posted ledgers, dark theme, sample seed data.
