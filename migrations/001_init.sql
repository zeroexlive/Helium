-- Helium schema (fresh installs include migrations through v8). Money: int64 minor units. Qty: int64 milli-units.
PRAGMA foreign_keys=ON;
CREATE TABLE IF NOT EXISTS schema_migrations(version INTEGER PRIMARY KEY, applied_at TEXT NOT NULL DEFAULT (datetime('now')));
CREATE TABLE IF NOT EXISTS businesses(id INTEGER PRIMARY KEY, name TEXT NOT NULL, currency TEXT NOT NULL DEFAULT 'toman');
CREATE TABLE IF NOT EXISTS fiscal_periods(id INTEGER PRIMARY KEY, name TEXT NOT NULL, start_date TEXT NOT NULL, end_date TEXT NOT NULL, closed INTEGER NOT NULL DEFAULT 0);
CREATE TABLE IF NOT EXISTS users(id INTEGER PRIMARY KEY, username TEXT NOT NULL UNIQUE, role TEXT NOT NULL DEFAULT 'owner', active INTEGER NOT NULL DEFAULT 1);
CREATE TABLE IF NOT EXISTS settings(key TEXT PRIMARY KEY, value TEXT NOT NULL);
CREATE TABLE IF NOT EXISTS contacts(id INTEGER PRIMARY KEY, code TEXT NOT NULL UNIQUE, name TEXT NOT NULL, name_norm TEXT NOT NULL DEFAULT '', company TEXT NOT NULL DEFAULT '', kind TEXT NOT NULL DEFAULT 'customer', phone TEXT NOT NULL DEFAULT '', mobile TEXT NOT NULL DEFAULT '', national_id TEXT NOT NULL DEFAULT '', tax_id TEXT NOT NULL DEFAULT '', address TEXT NOT NULL DEFAULT '', notes TEXT NOT NULL DEFAULT '', credit_limit INTEGER NOT NULL DEFAULT 0, archived INTEGER NOT NULL DEFAULT 0);
CREATE TABLE IF NOT EXISTS categories(id INTEGER PRIMARY KEY, name TEXT NOT NULL UNIQUE);
CREATE TABLE IF NOT EXISTS units(id INTEGER PRIMARY KEY, name TEXT NOT NULL UNIQUE);
CREATE TABLE IF NOT EXISTS products(id INTEGER PRIMARY KEY, sku TEXT NOT NULL UNIQUE, barcode TEXT NOT NULL DEFAULT '', name TEXT NOT NULL, name_norm TEXT NOT NULL DEFAULT '', category TEXT NOT NULL DEFAULT '', unit TEXT NOT NULL DEFAULT 'عدد', is_service INTEGER NOT NULL DEFAULT 0, purchase_price INTEGER NOT NULL DEFAULT 0, sale_price INTEGER NOT NULL DEFAULT 0, tax_bps INTEGER NOT NULL DEFAULT 0, low_stock_milli INTEGER NOT NULL DEFAULT 0, active INTEGER NOT NULL DEFAULT 1);
CREATE TABLE IF NOT EXISTS warehouses(id INTEGER PRIMARY KEY, code TEXT NOT NULL UNIQUE, name TEXT NOT NULL, sellable INTEGER NOT NULL DEFAULT 1, active INTEGER NOT NULL DEFAULT 1);
CREATE TABLE IF NOT EXISTS accounts(id INTEGER PRIMARY KEY, code TEXT NOT NULL UNIQUE, name TEXT NOT NULL, grp TEXT NOT NULL, nature TEXT NOT NULL);
CREATE TABLE IF NOT EXISTS cash_accounts(id INTEGER PRIMARY KEY, name TEXT NOT NULL UNIQUE, kind TEXT NOT NULL DEFAULT 'cash', active INTEGER NOT NULL DEFAULT 1);
CREATE TABLE IF NOT EXISTS document_sequences(kind INTEGER PRIMARY KEY, next_number INTEGER NOT NULL DEFAULT 101);
CREATE TABLE IF NOT EXISTS documents(id INTEGER PRIMARY KEY, kind INTEGER NOT NULL, number TEXT NOT NULL, status TEXT NOT NULL DEFAULT 'draft', contact_id INTEGER REFERENCES contacts(id), warehouse_id INTEGER REFERENCES warehouses(id), date TEXT NOT NULL, due_date TEXT, total INTEGER NOT NULL DEFAULT 0, discount INTEGER NOT NULL DEFAULT 0, -- computed discount amount
  discount_bps INTEGER NOT NULL DEFAULT 0, -- entered discount percent (1000=10%)
  tax INTEGER NOT NULL DEFAULT 0, original_document_id INTEGER REFERENCES documents(id), idempotency_key TEXT UNIQUE, note TEXT NOT NULL DEFAULT '', revision INTEGER NOT NULL DEFAULT 1, created_at TEXT NOT NULL DEFAULT (datetime('now')), created_at_jalali TEXT NOT NULL DEFAULT '', created_by_user_id INTEGER REFERENCES users(id), assigned_user_id INTEGER REFERENCES users(id), immediate_paid_amount INTEGER NOT NULL DEFAULT 0, immediate_cash_account_id INTEGER REFERENCES cash_accounts(id), UNIQUE(kind, number));
-- line_total is NET of the per-item discount; gross = line_total + discount_amount.
CREATE TABLE IF NOT EXISTS document_lines(id INTEGER PRIMARY KEY, document_id INTEGER NOT NULL REFERENCES documents(id), product_id INTEGER NOT NULL REFERENCES products(id), qty_milli INTEGER NOT NULL, unit_price INTEGER NOT NULL, discount_bps INTEGER NOT NULL DEFAULT 0, discount_amount INTEGER NOT NULL DEFAULT 0, line_total INTEGER NOT NULL, cost_total INTEGER NOT NULL DEFAULT 0, original_line_id INTEGER REFERENCES document_lines(id));
CREATE TABLE IF NOT EXISTS stock_movements(id INTEGER PRIMARY KEY, document_id INTEGER REFERENCES documents(id), product_id INTEGER NOT NULL REFERENCES products(id), warehouse_id INTEGER NOT NULL REFERENCES warehouses(id), date TEXT NOT NULL, kind TEXT NOT NULL, qty_delta_milli INTEGER NOT NULL, value_delta INTEGER NOT NULL);
CREATE TABLE IF NOT EXISTS stock_balances(product_id INTEGER NOT NULL REFERENCES products(id), warehouse_id INTEGER NOT NULL REFERENCES warehouses(id), qty_milli INTEGER NOT NULL DEFAULT 0, value INTEGER NOT NULL DEFAULT 0, PRIMARY KEY(product_id, warehouse_id));
CREATE TABLE IF NOT EXISTS journal_entries(id INTEGER PRIMARY KEY, document_id INTEGER REFERENCES documents(id), date TEXT NOT NULL, note TEXT NOT NULL DEFAULT '', reversal_of INTEGER REFERENCES journal_entries(id), created_at TEXT NOT NULL DEFAULT (datetime('now')), created_at_jalali TEXT NOT NULL DEFAULT '');
CREATE TABLE IF NOT EXISTS journal_lines(id INTEGER PRIMARY KEY, journal_id INTEGER NOT NULL REFERENCES journal_entries(id), account_id INTEGER NOT NULL REFERENCES accounts(id), debit INTEGER NOT NULL DEFAULT 0 CHECK(debit>=0), credit INTEGER NOT NULL DEFAULT 0 CHECK(credit>=0), contact_id INTEGER REFERENCES contacts(id), cash_account_id INTEGER REFERENCES cash_accounts(id), CHECK(debit=0 OR credit=0));
CREATE TABLE IF NOT EXISTS payments(id INTEGER PRIMARY KEY, document_id INTEGER NOT NULL REFERENCES documents(id), contact_id INTEGER REFERENCES contacts(id), cash_account_id INTEGER REFERENCES cash_accounts(id), is_receipt INTEGER NOT NULL, amount INTEGER NOT NULL CHECK(amount>0), date TEXT NOT NULL, created_at TEXT NOT NULL DEFAULT (datetime('now')), created_at_jalali TEXT NOT NULL DEFAULT '', created_by_user_id INTEGER REFERENCES users(id), assigned_user_id INTEGER REFERENCES users(id));
CREATE TABLE IF NOT EXISTS payment_allocations(id INTEGER PRIMARY KEY, payment_id INTEGER NOT NULL REFERENCES payments(id), document_id INTEGER NOT NULL REFERENCES documents(id), amount INTEGER NOT NULL CHECK(amount>0));
CREATE TABLE IF NOT EXISTS cheques(id INTEGER PRIMARY KEY, document_id INTEGER REFERENCES documents(id), contact_id INTEGER REFERENCES contacts(id), is_received INTEGER NOT NULL, number TEXT NOT NULL, bank TEXT NOT NULL DEFAULT '', amount INTEGER NOT NULL CHECK(amount>0), due_date TEXT NOT NULL, status TEXT NOT NULL DEFAULT 'open');
CREATE TABLE IF NOT EXISTS audit_logs(id INTEGER PRIMARY KEY, at TEXT NOT NULL DEFAULT (datetime('now')), actor TEXT NOT NULL DEFAULT 'مدیر', action TEXT NOT NULL, document_id INTEGER, detail TEXT NOT NULL DEFAULT '', at_jalali TEXT NOT NULL DEFAULT '');
CREATE TABLE IF NOT EXISTS attachments(id INTEGER PRIMARY KEY, document_id INTEGER NOT NULL REFERENCES documents(id), payment_id INTEGER REFERENCES payments(id), contact_id INTEGER NOT NULL REFERENCES contacts(id), filename TEXT NOT NULL DEFAULT '', mime TEXT NOT NULL, size INTEGER NOT NULL CHECK(size>0), sha256 TEXT NOT NULL, data BLOB NOT NULL, note TEXT NOT NULL DEFAULT '', created_by_user_id INTEGER REFERENCES users(id), assigned_user_id INTEGER REFERENCES users(id), created_at TEXT NOT NULL DEFAULT (datetime('now')), created_at_jalali TEXT NOT NULL DEFAULT '');
CREATE INDEX IF NOT EXISTS idx_attachments_document ON attachments(document_id, created_at, id);
CREATE INDEX IF NOT EXISTS idx_attachments_contact ON attachments(contact_id, created_at, id);
CREATE INDEX IF NOT EXISTS idx_docs_kind_date ON documents(kind, date);
CREATE INDEX IF NOT EXISTS idx_lines_doc ON document_lines(document_id);
CREATE INDEX IF NOT EXISTS idx_moves_product ON stock_movements(product_id, warehouse_id, date);
CREATE INDEX IF NOT EXISTS idx_jlines_journal ON journal_lines(journal_id);
CREATE INDEX IF NOT EXISTS idx_jlines_account ON journal_lines(account_id);
CREATE INDEX IF NOT EXISTS idx_jlines_contact ON journal_lines(contact_id);
CREATE INDEX IF NOT EXISTS idx_contacts_norm ON contacts(name_norm);
CREATE INDEX IF NOT EXISTS idx_products_norm ON products(name_norm);
-- idx_products_barcode (unique active barcode) is created by migration v8,
-- after ensuring the column exists on very old workspaces.
INSERT OR IGNORE INTO schema_migrations(version) VALUES(1);
-- Chart of accounts baseline (reference data lives in SQL, not in code).
INSERT OR IGNORE INTO accounts(code,name,grp,nature) VALUES('1100','صندوق و بانک','دارایی','بدهکار');
INSERT OR IGNORE INTO accounts(code,name,grp,nature) VALUES('1200','چک‌های دریافتی','دارایی','بدهکار');
INSERT OR IGNORE INTO accounts(code,name,grp,nature) VALUES('1300','حساب‌های دریافتنی','دارایی','بدهکار');
INSERT OR IGNORE INTO accounts(code,name,grp,nature) VALUES('1400','موجودی کالا','دارایی','بدهکار');
INSERT OR IGNORE INTO accounts(code,name,grp,nature) VALUES('1500','مالیات ورودی','دارایی','بدهکار');
INSERT OR IGNORE INTO accounts(code,name,grp,nature) VALUES('2100','حساب‌های پرداختنی','بدهی','بستانکار');
INSERT OR IGNORE INTO accounts(code,name,grp,nature) VALUES('2200','چک‌های پرداختی','بدهی','بستانکار');
INSERT OR IGNORE INTO accounts(code,name,grp,nature) VALUES('2300','مالیات خروجی','بدهی','بستانکار');
INSERT OR IGNORE INTO accounts(code,name,grp,nature) VALUES('3100','سرمایه و افتتاحیه','حقوق مالکانه','بستانکار');
INSERT OR IGNORE INTO accounts(code,name,grp,nature) VALUES('4100','درآمد فروش','درآمد','بستانکار');
INSERT OR IGNORE INTO accounts(code,name,grp,nature) VALUES('4110','برگشت از فروش','درآمد','بدهکار');
INSERT OR IGNORE INTO accounts(code,name,grp,nature) VALUES('4200','سایر درآمدها','درآمد','بستانکار');
INSERT OR IGNORE INTO accounts(code,name,grp,nature) VALUES('5100','بهای تمام‌شده کالای فروش‌رفته','هزینه','بدهکار');
INSERT OR IGNORE INTO accounts(code,name,grp,nature) VALUES('5200','هزینه‌های عملیاتی','هزینه','بدهکار');
INSERT OR IGNORE INTO accounts(code,name,grp,nature) VALUES('5300','تعدیل موجودی','هزینه','بدهکار');
