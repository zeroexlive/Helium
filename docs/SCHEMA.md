# Schema (v1, migrations/001_init.sql)

Money columns are INTEGER minor units; quantity columns are INTEGER
milli-units. Dates are canonical Gregorian `YYYY-MM-DD` text, displayed
Jalali in the UI.

Tables: `businesses`, `fiscal_periods`, `users`, `settings`, `contacts`
(code unique, normalized name for Persian/Arabic search variants, credit
limit, archived), `categories`, `units`, `products` (SKU unique, service
flag, prices, low-stock threshold), `warehouses`, `accounts` (chart of
accounts by code), `cash_accounts`, `document_sequences`,
`documents` (kind, scoped number unique per kind, status
draft/posted/voided, contact/warehouse FKs, total/discount (computed amount)/discount_bps (entered percent)/tax,
original_document_id for returns, idempotency_key unique, revision),
`document_lines` (qty, unit price, line total, captured cost_total,
original_line_id), `stock_movements` (authoritative ledger),
`stock_balances` (rebuildable cache, PK product+warehouse),
`journal_entries` (document FK, reversal_of), `journal_lines` (account FK,
debit/credit CHECKs, contact and cash-account dimensions),
`payments`, `payment_allocations`, `cheques`, `audit_logs`, `attachments`,
`schema_migrations`.

Migration v6 (user profiles): `documents` and `payments` carry
`created_by_user_id`/`assigned_user_id` (nullable FKs to `users`;
NULL = legacy unassigned), canonical UTC `created_at`, and Jalali
timestamp text `created_at_jalali` (`YYYY/MM/DD HH:MM:SS`,
host/local time). `documents` also stores immediate settlement
(`immediate_paid_amount`, `immediate_cash_account_id`) so paid/
remaining and the profile timeline count it exactly once.
`audit_logs.at_jalali` and `journal_entries.created_at_jalali` mirror
their UTC timestamps. Backfill maps legacy audit actors to users only
on an exact username or `username@device (IP)` match.

Migration v7 (buyer profiles + payment screenshots): `contacts` gains
`tax_id`; `attachments` stores payment-screenshot image BLOBs in the
workspace database (`document_id` invoice, optional `payment_id`,
derived `contact_id`, filename, MIME, size, SHA-256, note,
creator/assignee, canonical UTC `created_at` + Jalali
`created_at_jalali` text). Only PNG/JPEG/WebP by magic bytes, max
10 MiB. BLOB storage keeps backup/restore and host networking
consistent; attachments are never sent to the licensing server.

Migration v8 (product barcode): `products.barcode` (present in the
fresh schema; added to very old workspaces and older backups on
open/restore) is unique among active products via the partial
unique index `idx_products_barcode` (empty barcodes allowed);
pre-existing duplicate active barcodes keep the first product and
clear the rest so the index can be created.

Indexes cover documents by kind/date, lines by document, movements by
product/warehouse/date, journal lines by journal/account/contact, and
normalized-name search. Foreign keys are enabled on every connection;
all writes use prepared statements inside transactions.
