# Helium / هلیوم

Native offline desktop accounting and inventory application, implemented in
C11 with [CUI](https://github.com/yappologistic/CUI) (pinned v1.5.0) and
SQLite. Persian-first RTL interface based on the design kit, implementing
the functional specification in `docs/FUNCTIONAL-UI-SPEC.md` (50 routes
including Appearance; see `FEATURE_MATRIX.md, UI_ACTION_MATRIX.md / ui_actions.json (Action Contract v2)` for honest status), `assets/tokens.json` palette, 224px right sidebar, 65px header).
No webview, Electron, Python or local HTTP server at runtime.

> Alpha. Not production-ready and not regulatory/tax compliant. Iranian tax
> integrations and payroll are out of scope. See `docs/LIMITATIONS.md`.

First use opens offline onboarding (welcome -> business -> fiscal ->
warehouse/cash -> admin -> recovery key if protected -> backup/appearance
-> review -> atomic create). Protected accounts always log in at startup
(Argon2id via libsodium when available, PBKDF2 fallback; 160-bit recovery
key, verifier only); unprotected accounts go straight to the dashboard.
Restore imports to a new workspace only. See
`docs/OFFLINE-ONBOARDING-SPEC.md`.

## Build

Requirements: CMake ≥ 3.20, a C11 compiler, and (for the GUI on Linux) X11
development libraries used by CUI. SQLite is taken from the system package
when available; otherwise a pinned SQLite 3.46.1 amalgamation is downloaded
from sqlite.org and hash-verified. CUI is fetched at a pinned commit, or use
a local checkout with `-DHELIUM_CUI_DIR=/path/to/CUI`.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j4
ctest --test-dir build --output-on-failure
./build/helium                 # GUI; database in ~/.local/share/helium/
./build/helium --seed --db /tmp/helium.db
./build/helium --route sale-edit --dark
./build/helium --route appearance   # theme/accent/font/layout preferences
./build/helium --seed --db /tmp/helium.db --export-pdf latest /tmp/invoice.pdf --page a4
```

Core-only (no GUI, used by tests/CI):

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
data. Completing setup (and every later login) saves a local session in
the database (`session.*` settings: state, username, user id, business,
timestamps — never a password or token), so subsequent launches go
straight to the dashboard with no setup or login prompt. Explicit lock
persists across restarts until a successful login; logout clears the
session so the next launch shows login (config kept, business/username
prefilled). Databases configured before sessions existed are migrated
to an active owner session on first launch.
No sample/business data is hard-coded in code: the schema and chart of
accounts are read at runtime from `migrations/001_init.sql`, and sample
data lives only in `data/sample.sql`, loaded explicitly with `--seed`
(e.g. `./build/helium --seed --db /tmp/helium.db --route dashboard`).
SQL files are found via `HELIUM_DATA_DIR` / `HELIUM_SCHEMA_SQL` /
`HELIUM_SAMPLE_SQL`, `./migrations` + `./data`, the source tree, or the
installed `share/helium/` directory.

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
data/sample.sql         sample data (explicit --seed only)
src/ui/main.c           CUI shell (routes generated in src/ui/routes.h)
migrations/001_init.sql schema v1
tests/test_core.c       acceptance + integration tests
docs/                   architecture, schema, limitations
assets/                 design tokens + logo from the kit
```

See `docs/ARCHITECTURE.md`, `docs/SCHEMA.md`, `docs/LIMITATIONS.md`,
`CHANGELOG.md`.
