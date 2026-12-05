# Architecture

Layers (UI never issues ad-hoc financial mutations):

- `src/ui/main.c` — CUI shell. Sidebar/header/cards/tables/forms/invoice
  editor; calls helium-core services and query APIs only. Route titles and
  table columns come from `src/ui/routes.h`, generated from the design kit
  `pages.js`; all row data comes from SQLite.
- `include/helium.h` — core API. Money is int64 minor units, quantities are
  int64 milli-units; checked arithmetic, no floating point for money.
- `src/core/db.c` — connection (FK on, WAL, busy timeout), migrations,
  chart-of-accounts baseline, backup/restore (SQLite online backup API),
  Persian normalization/formatting/parsing.
- `src/core/posting.c` — posting services, each in one transaction:
  invoices (sale/purchase/returns/quotation/draft), payments+allocations,
  expenses/income, cash transfers, stock adjust/transfer/opening, cheques,
  manual journals, void-by-reversal, fiscal-period locks, idempotency keys,
  audit log.
- `src/core/query.c` — balances, dashboard metrics, per-route tables and
  reports derived only from posted ledgers, CSV export, Jalali display dates.
- No sample/predefined business data exists in code or repository.
  Schema and the chart-of-accounts baseline (accounting structure only)
  are read from `migrations/001_init.sql` at runtime; every business
  row is created by the user after setup.

Accounting rules implemented:

- Sale: Dr AR / Cr revenue + output tax; Dr COGS / Cr inventory at
  weighted-average cost captured on the line.
- Purchase: Dr inventory (net of document discount) + input tax / Cr AP;
  service lines expense directly.
- Return of sale: Dr sales returns + output tax / Cr AR; Dr inventory at
  original line cost / Cr COGS. Cumulative returned qty per original line
  is enforced.
- Return of purchase: Dr AP / Cr inventory at current average + input tax,
  valuation difference to inventory-adjustment account.
- Receipt Dr cash / Cr AR; payment Dr AP / Cr cash; allocation cannot
  exceed the document total already allocated; unallocated = advance.
- Weighted average: outbound value is proportional to balance value/qty;
  emptying a balance takes the residual value, so no rounding dust remains.
- Drafts/quotations store lines only. Void reverses journals and stock
  movements; posted records are never deleted.
- Closed fiscal periods reject posting by date.

Dependencies are pinned: CUI v1.5.0 commit
`f9597a30d3bba4f7ef3e0f918e31c28bdcd4d2a3` (FetchContent or
`-DHELIUM_CUI_DIR`), SQLite system package or pinned 3.46.1 amalgamation
(SHA256-verified) from sqlite.org. `CUI_TEXT_SHAPING=ON` for static
Arabic-script shaping; Vazirmatn is the primary font (fetched pinned at
build time, OFL-1.1), Noto Arabic only as fallback. Text fields are a
custom RTL widget (`src/ui/text_edit.h` helpers) because built-in inputs
draw Persian unshaped.
