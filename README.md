# Helium / هلیوم

Native desktop accounting and inventory application with optional LAN
networking (one host, unlimited authenticated accountant clients subject
to host resources), implemented in
C11 with [CUI](https://github.com/yappologistic/CUI) (pinned v1.5.0) and
SQLite. Persian-first RTL interface based on the design kit, implementing
the functional specification in `docs/FUNCTIONAL-UI-SPEC.md` (50 routes
including Appearance; see `FEATURE_MATRIX.md, UI_ACTION_MATRIX.md / ui_actions.json (Action Contract v2)` for honest status), `assets/tokens.json` palette, 224px right sidebar, 65px header).
No webview, Electron, Python or local HTTP server at runtime.

> Alpha. Not production-ready and not regulatory/tax compliant. Iranian tax
> integrations and payroll are out of scope. See `docs/LIMITATIONS.md`.

First use opens onboarding: create a local business, restore a backup,
or connect to a LAN host as an accountant (no local business data
needed). Local setup is welcome -> business -> fiscal ->
warehouse/cash -> admin -> recovery key if protected -> backup/appearance
-> review -> atomic create). Protected accounts always log in at startup
(Argon2id via libsodium when available, PBKDF2 fallback; 160-bit recovery
key, verifier only); unprotected accounts go straight to the dashboard.
Restore imports to a new workspace only. See
`docs/OFFLINE-ONBOARDING-SPEC.md`. Networking setup and security model:
`docs/NETWORKING.md` (Settings → شبکه; LAN only, host must stay on,
fingerprint pinning, accountant/viewer roles). Licensing (Go server +
admin dashboard in `server/license/`, server-claimed 14-day `Helium`
trial, read-only after expiry, notification center):
`docs/LICENSING.md`. The license server is not deployed; the app's
default endpoint is `http://127.0.0.1:8090`.

## Build

Requirements: CMake ≥ 3.21, a C11 compiler (plus a C++ compiler for
the optional ZXing-C++ barcode decoder wrapper and its test), and
(for the GUI on Linux) X11 development libraries used by CUI.
Barcode/QR invoice scanning («اسکن بارکد» in the invoice editors)
decodes locally with ZXing-C++ when found at build time
(`HELIUM_BARCODE`, default on; Debian/Ubuntu: `libzxing-dev`;
Windows vcpkg manifest includes `nu-book-zxing-cpp`; set
`HELIUM_REQUIRE_BARCODE=ON` to fail configure without it). Without
ZXing the scan dialog shows an honest unavailable state and manual /
USB keyboard-wedge entry still works. Live camera capture works on
Linux (V4L2) and Windows (Media Foundation, RGB32/NV12/YUY2; allow
desktop apps camera access in Windows Settings > Privacy & security
> Camera). SQLite is taken from the system package
when available; otherwise a pinned SQLite 3.46.1 amalgamation is downloaded
from sqlite.org and hash-verified. CUI is fetched at a pinned commit, or use
a local checkout with `-DHELIUM_CUI_DIR=/path/to/CUI`.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j4
ctest --test-dir build --output-on-failure
./build/helium                 # GUI; database in ~/.local/share/helium/
./build/helium --route sale-edit --dark
./build/helium --route appearance   # theme/accent/font/layout preferences
./build/helium --db /tmp/helium.db --export-pdf latest /tmp/invoice.pdf --page a4
```

CI: `.github/workflows/build.yml` (prepared; landing pending the
GitHub App workflow-file permission — paste it via the GitHub web UI
to activate) builds and tests Release on Linux
(ubuntu-24.04, GCC, system packages) and Windows (windows-2022, MSVC,
vcpkg manifest in `vcpkg.json`: OpenSSL, libsodium, SQLite, Pango,
Cairo, fontconfig) on pushes to `main`, `v*` tags, pull requests, and
manual dispatch, uploading `helium-linux-x64.tar.gz` /
`helium-windows-x64.zip` install artifacts (Windows DLLs bundled).
The workflow fails configure if Argon2id/PDF dependencies are missing,
so artifacts are never silently feature-reduced. First hosted run is
still pending verification; Windows is not claimed working until it
passes.

Core-only (no GUI, used by tests):

```sh
cmake -S . -B build-core -DHELIUM_CORE_ONLY=ON
cmake --build build-core -j4
./build-core/helium-core-test
```

Sanitizers:

```sh
cmake -S . -B build-asan -DHELIUM_CORE_ONLY=ON -DHELIUM_SANITIZERS=ON
cmake --build build-asan -j4 && ./build-asan/helium-core-test
```

On first use with a fresh database the app shows the initial setup
screen (business name, currency, fiscal period, warehouse, cash/bank
accounts, owner) — it never jumps into the main page with predefined
data. Protected accounts log in at every startup (only business/
username are remembered, never credentials or automatic login);
unprotected accounts go straight to the dashboard. Explicit lock and
logout clear the session.
There is no sample or predefined business data anywhere in the
application or repository: a fresh install contains zero contacts,
products, documents, and balances. Setup creates only the business,
fiscal period, warehouse, and cash account the user names (all zero
balance) plus the chart-of-accounts baseline — accounting structure,
not business data — read at runtime from `migrations/001_init.sql`.
That file is found via `HELIUM_DATA_DIR` / `HELIUM_SCHEMA_SQL`,
`./migrations`, the source tree, or the installed `share/helium/`
directory.

The primary UI font is **Vazirmatn** v33.003 (Regular/Medium/Bold) from the
official [rastikerdar/vazirmatn](https://github.com/rastikerdar/vazirmatn)
release, licensed under the SIL Open Font License 1.1. The TTFs are fetched
at build time with pinned SHA256 hashes and installed to
`share/helium/fonts/` together with the OFL text; they are not committed to
this repository. At runtime fonts are searched in `$HELIUM_FONT_DIR`,
`./assets/fonts`, the installed share dir, and system font dirs; Noto
Sans/Kufi Arabic is only a fallback if Vazirmatn is missing.

Responsive layout: breakpoints derive from effective width
(viewport / zoom) — wide >=1280, medium >=1024, compact >=760,
small <760 (so 1024px at 200% zoom uses the small layout). Minimum
window is 720x520. Small: navigation becomes a hamburger drawer,
header stacks with full-width search, forms/invoice lines stack,
tables show the 3 highest-priority columns (explicitly noted;
details and CSV export carry all columns) with row actions under
each row. Compact: icons-only sidebar, stacked panels, 4 table
columns. Medium: narrowed sidebar, 5 columns. Metric/report/
appearance grids auto-fit; toolbars, action rows and dialogs wrap
or fit the viewport. Verified by screenshots at 1920x1080,
1440x900, 1024x768, 800x600, 720x520 and 1024x768 at 200% zoom,
plus every route at 720x520 (`screenshots/resp-*.png`, local only).

Invoice PDF export (print-preview / invoice-detail screens, or
`--export-pdf DOC_ID|latest PATH [--page a4|a5|thermal]`) renders
A4/A5/80mm-thermal invoices with embedded subset Vazirmatn via
Cairo + Pango + fontconfig, detected at build time (`HELIUM_PDF`,
default on). Without those libraries the export returns a clear
error and the rest of the app builds unchanged.

## What works

- Double-entry journal (always balanced), chart of accounts, contact
  dimension, receivables/payables, revenue/returns/COGS, cash/bank, tax,
  expenses, equity/opening balances.
- Sales, purchases, sale/purchase returns linked to the original document
  (cumulative over-return rejected, original cost restored), quotations and
  drafts with no financial effect, immediate cash settlement, payment
  allocation with over-allocation rejection, idempotency keys.
- Inventory: stock movement ledger + cached balances, moving
  weighted-average cost per product/warehouse, negative-stock rejection,
  transfers, adjustments, physical count, opening stock. Services never
  affect inventory.
- Treasury: cash/bank accounts, receipts/payments, transfers,
  expenses/income, cheque lifecycle (create/settle with accounting events).
- Void by reversal (journal + stock), closed fiscal periods, audit log,
  backup/restore via the SQLite online backup API, CSV export.
- Reports from posted ledgers: contacts/aging, sales, stock valuation,
  profit/loss, balance sheet groups, trial balance, ledger, cash flow,
  returns.
- Integer money (int64 minor units) and fixed-scale quantities
  (milli-units) with overflow checks; no floating point for money.
- All 49 design routes reachable from the sidebar gallery and page search;
  dark theme; Persian digit formatting; Jalali date display (Gregorian
  stored canonically).

## Layout

```
include/helium.h        core API
src/core/               db, posting services, queries/reports, SQL loader
src/ui/text_edit.h      UTF-8 cluster editing for the custom RTL text field
src/ui/main.c           CUI shell (routes generated in src/ui/routes.h)
migrations/001_init.sql schema v1
tests/test_core.c       acceptance + integration tests
docs/                   architecture, schema, limitations
assets/                 design tokens + logo from the kit
```

See `docs/ARCHITECTURE.md`, `docs/SCHEMA.md`, `docs/LIMITATIONS.md`,
`CHANGELOG.md`.
