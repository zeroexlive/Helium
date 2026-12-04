# Changelog

## Unreleased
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
