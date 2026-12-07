#include "internal.h"
#include "platform.h"

int hl_fail(hl_db *db, int code, const char *msg) {
    if (db) snprintf(db->err, sizeof db->err, "%s", msg ? msg : "error");
    return code;
}
const char *hl_last_error(hl_db *db) { return db ? db->err : "no db"; }

int hl_exec(hl_db *db, const char *sql) {
    char *em = NULL;
    if (sqlite3_exec(db->sq, sql, NULL, NULL, &em) != SQLITE_OK) {
        snprintf(db->err, sizeof db->err, "%s", em ? em : sqlite3_errmsg(db->sq));
        sqlite3_free(em);
        return HL_ERR;
    }
    return HL_OK;
}
int hl_begin(hl_db *db) { return hl_exec(db, "BEGIN IMMEDIATE"); }
int hl_commit(hl_db *db) { return hl_exec(db, "COMMIT"); }
void hl_rollback(hl_db *db) { sqlite3_exec(db->sq, "ROLLBACK", NULL, NULL, NULL); }

sqlite3_stmt *hl_prep(hl_db *db, const char *sql) {
    sqlite3_stmt *st = NULL;
    if (sqlite3_prepare_v2(db->sq, sql, -1, &st, NULL) != SQLITE_OK) {
        snprintf(db->err, sizeof db->err, "%s", sqlite3_errmsg(db->sq));
        return NULL;
    }
    return st;
}
int hl_step_done(hl_db *db, sqlite3_stmt *st) {
    int rc = sqlite3_step(st);
    sqlite3_finalize(st);
    if (rc != SQLITE_DONE && rc != SQLITE_ROW)
        return hl_fail(db, HL_ERR, sqlite3_errmsg(db->sq));
    return HL_OK;
}
int64_t hl_scalar_i64(hl_db *db, const char *sql, int64_t p1, int *found) {
    sqlite3_stmt *st = hl_prep(db, sql);
    int64_t v = 0;
    if (found) *found = 0;
    if (!st) return 0;
    sqlite3_bind_int64(st, 1, p1);
    if (sqlite3_step(st) == SQLITE_ROW) {
        v = sqlite3_column_int64(st, 0);
        if (found) *found = sqlite3_column_type(st, 0) != SQLITE_NULL;
    }
    sqlite3_finalize(st);
    return v;
}
int hl_audit(hl_db *db, const char *action, int64_t doc_id, const char *detail) {
    char utc[32], jalali[32];
    hl_now_timestamps(utc, sizeof utc, jalali, sizeof jalali);
    sqlite3_stmt *st = hl_prep(db, "INSERT INTO audit_logs(at,at_jalali,actor,action,document_id,detail) VALUES(?1,?2,?3,?4,?5,?6)");
    if (!st) return HL_ERR;
    sqlite3_bind_text(st, 1, utc, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 2, jalali, -1, SQLITE_TRANSIENT);
    /* Network clients get "username@device (ip)"; local default مدیر. */
    sqlite3_bind_text(st, 3, db->actor[0] ? db->actor : "مدیر", -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 4, action, -1, SQLITE_TRANSIENT);
    if (doc_id) sqlite3_bind_int64(st, 5, doc_id); else sqlite3_bind_null(st, 5);
    sqlite3_bind_text(st, 6, detail ? detail : "", -1, SQLITE_TRANSIENT);
    return hl_step_done(db, st);
}

/* Authenticated caller: the network host sets current_user_id/username
 * from the authenticated connection (never from client payload);
 * locally the active saved session identifies the user. A locked or
 * logged-out session is not an authenticated creator. */
int64_t hl_current_user(hl_db *db, char *username, size_t ucap,
                        char *role, size_t rcap) {
    if (username && ucap) username[0] = 0;
    if (role && rcap) role[0] = 0;
    if (!db || !db->sq) return 0;
    int64_t id = db->current_user_id;
    char name[128] = "";
    snprintf(name, sizeof name, "%s", db->current_username);
    if (!id && !name[0]) {
        char state[32] = "", idbuf[32] = "";
        if (hl_get_setting(db, "session.state", state, sizeof state) != HL_OK ||
            strcmp(state, "active"))
            return 0;
        hl_get_setting(db, "session.username", name, sizeof name);
        if (hl_get_setting(db, "session.user_id", idbuf, sizeof idbuf) == HL_OK)
            id = strtoll(idbuf, NULL, 10);
        if (!id && !name[0]) return 0;
    }
    sqlite3_stmt *st = hl_prep(db,
        "SELECT id,username,role FROM users WHERE active=1 AND "
        "(?1>0 AND id=?1 OR ?1=0 AND username=?2) LIMIT 1");
    if (!st) return 0;
    sqlite3_bind_int64(st, 1, id);
    sqlite3_bind_text(st, 2, name, -1, SQLITE_TRANSIENT);
    int64_t found = 0;
    if (sqlite3_step(st) == SQLITE_ROW) {
        found = sqlite3_column_int64(st, 0);
        if (username && ucap)
            snprintf(username, ucap, "%s",
                     (const char *)sqlite3_column_text(st, 1));
        if (role && rcap)
            snprintf(role, rcap, "%s",
                     (const char *)sqlite3_column_text(st, 2));
    }
    sqlite3_finalize(st);
    return found;
}
int hl_current_user_id(hl_db *db, int64_t *out_id) {
    if (!out_id) return hl_fail(db, HL_ERR_VALIDATION, "out_id required");
    *out_id = hl_current_user(db, NULL, 0, NULL, 0);
    return HL_OK;
}
int hl_validate_assignee(hl_db *db, int64_t assigned_user_id,
                         int64_t *out_assigned) {
    char role[32] = "";
    int64_t current = hl_current_user(db, NULL, 0, role, sizeof role);
    if (current && !strcmp(role, "viewer"))
        return hl_fail(db, HL_ERR_PERMISSION, "permission denied");
    int64_t assigned = assigned_user_id ? assigned_user_id : current;
    if (assigned) {
        int64_t active = hl_scalar_i64(db,
            "SELECT COUNT(*) FROM users WHERE id=?1 AND active=1",
            assigned, NULL);
        if (!active)
            return hl_fail(db, HL_ERR_VALIDATION,
                           "assigned user not found or inactive");
    }
    if (out_assigned) *out_assigned = assigned;
    return HL_OK;
}
int64_t hl_account_id(hl_db *db, const char *code) {
    sqlite3_stmt *st = hl_prep(db, "SELECT id FROM accounts WHERE code=?1");
    int64_t id = 0;
    if (!st) return 0;
    sqlite3_bind_text(st, 1, code, -1, SQLITE_TRANSIENT);
    if (sqlite3_step(st) == SQLITE_ROW) id = sqlite3_column_int64(st, 0);
    sqlite3_finalize(st);
    return id;
}

/* Migration v4 (discount percent): documents.discount_bps stores
 * the entered percent; documents.discount keeps the computed
 * amount for accounting/PDF. Existing amount-only documents get
 * bps backfilled from amount/subtotal, nearest bp, half-up.
 * Idempotent; also run after restoring an older backup. */
static void hl_migrate_discount_bps(hl_db *db) {
    sqlite3_stmt *st = hl_prep(db, "PRAGMA table_info(documents)");
    int have_bps = 0;
    if (st) {
        while (sqlite3_step(st) == SQLITE_ROW) {
            const char *col = (const char *)sqlite3_column_text(st, 1);
            if (col && !strcmp(col, "discount_bps")) have_bps = 1;
        }
        sqlite3_finalize(st);
    }
    if (!have_bps) {
        hl_exec(db, "ALTER TABLE documents ADD COLUMN discount_bps "
                    "INTEGER NOT NULL DEFAULT 0");
        /* Backfill in C with overflow-safe integer math. */
        st = hl_prep(db,
            "SELECT d.id,d.discount,COALESCE((SELECT SUM(line_total) "
            "FROM document_lines WHERE document_id=d.id),0) "
            "FROM documents d WHERE d.discount>0");
        int64_t ids[256]; int bpsv[256]; int n = 0;
        /* Collect first (updating while stepping the same table is
         * not safe); loop in batches until none remain. */
        for (;;) {
            n = 0;
            if (st) {
                while (n < 256 && sqlite3_step(st) == SQLITE_ROW) {
                    int64_t amount = sqlite3_column_int64(st, 1);
                    int64_t subtotal = sqlite3_column_int64(st, 2);
                    int bps = 0;
                    if (subtotal > 0 && amount > 0) {
                        /* round(amount*10000/subtotal), amount<=subtotal
                         * normally; decompose to avoid overflow. */
                        int64_t q = amount / subtotal;
                        int64_t r = amount % subtotal;
                        int64_t v = q * 10000 +
                            (r * 10000 + subtotal / 2) / subtotal;
                        if (v > 10000) v = 10000;
                        bps = (int)v;
                    }
                    ids[n] = sqlite3_column_int64(st, 0);
                    bpsv[n] = bps;
                    n++;
                }
                sqlite3_finalize(st); st = NULL;
            }
            if (!n) break;
            for (int i = 0; i < n; i++) {
                sqlite3_stmt *up = hl_prep(db,
                    "UPDATE documents SET discount_bps=?1 WHERE id=?2");
                if (up) {
                    sqlite3_bind_int(up, 1, bpsv[i]);
                    sqlite3_bind_int64(up, 2, ids[i]);
                    hl_step_done(db, up);
                }
            }
            if (n < 256) break;
            st = hl_prep(db,
                "SELECT d.id,d.discount,COALESCE((SELECT SUM(line_total) "
                "FROM document_lines WHERE document_id=d.id),0) "
                "FROM documents d WHERE d.discount>0 AND d.discount_bps=0 "
                "AND d.id>?1");
            if (st) sqlite3_bind_int64(st, 1, ids[n - 1]);
        }
    }
    hl_exec(db, "INSERT OR IGNORE INTO schema_migrations(version) VALUES(4)");
}

/* Migration v5 (per-item discount): document_lines.discount_bps +
 * discount_amount; line_total becomes NET of the item discount.
 * Existing lines default to 0, so old documents are unchanged.
 * Idempotent; also run after restoring an older backup. */
static void hl_migrate_line_discount(hl_db *db) {
    static const char *cols[][2] = {
        {"discount_bps",
         "ALTER TABLE document_lines ADD COLUMN discount_bps "
         "INTEGER NOT NULL DEFAULT 0"},
        {"discount_amount",
         "ALTER TABLE document_lines ADD COLUMN discount_amount "
         "INTEGER NOT NULL DEFAULT 0"},
    };
    for (size_t c = 0; c < sizeof cols / sizeof cols[0]; c++) {
        sqlite3_stmt *st = hl_prep(db, "PRAGMA table_info(document_lines)");
        int have = 0;
        if (st) {
            while (sqlite3_step(st) == SQLITE_ROW) {
                const char *col = (const char *)sqlite3_column_text(st, 1);
                if (col && !strcmp(col, cols[c][0])) have = 1;
            }
            sqlite3_finalize(st);
        }
        if (!have) hl_exec(db, cols[c][1]);
    }
    hl_exec(db, "INSERT OR IGNORE INTO schema_migrations(version) VALUES(5)");
}

/* Migration v6 (user profiles / assignment / Jalali timestamps):
 * documents+payments gain creator/assignee and stored Jalali
 * timestamp text beside canonical UTC; audit/journal gain Jalali
 * text; documents gain immediate-settlement amount/cash so an
 * invoice's inline settlement is a related receipt/payment event
 * counted once in paid/remaining. Backfill is honest: creator and
 * assignee are set only where the earliest audit actor reliably
 * maps to a user (exact username, or "username@device (ip)");
 * otherwise they stay NULL (unassigned/unknown). Idempotent; also
 * run after restoring an older backup. */
static int hl_table_has_column(hl_db *db, const char *table,
                               const char *column) {
    char sql[128];
    snprintf(sql, sizeof sql, "PRAGMA table_info(%s)", table);
    sqlite3_stmt *st = hl_prep(db, sql);
    int have = 0;
    if (st) {
        while (sqlite3_step(st) == SQLITE_ROW) {
            const char *col = (const char *)sqlite3_column_text(st, 1);
            if (col && !strcmp(col, column)) have = 1;
        }
        sqlite3_finalize(st);
    }
    return have;
}
static void hl_backfill_jalali(hl_db *db, const char *table,
                               const char *utc_col, const char *jalali_col) {
    char sql[256];
    snprintf(sql, sizeof sql,
             "SELECT id,%s FROM %s WHERE %s='' AND %s<>'' ORDER BY id",
             utc_col, table, jalali_col, utc_col);
    sqlite3_stmt *st = hl_prep(db, sql);
    if (!st) return;
    /* Collect first; updating while stepping is not safe. */
    size_t cap = 256, n = 0;
    int64_t *ids = malloc(cap * sizeof *ids);
    char (*vals)[32] = malloc(cap * sizeof *vals);
    if (!ids || !vals) { free(ids); free(vals); sqlite3_finalize(st); return; }
    while (sqlite3_step(st) == SQLITE_ROW) {
        const char *utc = (const char *)sqlite3_column_text(st, 1);
        char jalali[32] = "";
        if (!utc || hl_utc_to_jalali_timestamp(utc, jalali, sizeof jalali) != HL_OK)
            continue;
        if (n == cap) {
            cap *= 2;
            int64_t *ni = realloc(ids, cap * sizeof *ids);
            char (*nv)[32] = realloc(vals, cap * sizeof *vals);
            if (!ni || !nv) { free(ni ? ni : ids); free(nv ? nv : vals);
                               sqlite3_finalize(st); return; }
            ids = ni; vals = nv;
        }
        ids[n] = sqlite3_column_int64(st, 0);
        snprintf(vals[n], sizeof vals[n], "%s", jalali);
        n++;
    }
    sqlite3_finalize(st);
    snprintf(sql, sizeof sql, "UPDATE %s SET %s=?1 WHERE id=?2",
             table, jalali_col);
    for (size_t i = 0; i < n; i++) {
        sqlite3_stmt *up = hl_prep(db, sql);
        if (up) {
            sqlite3_bind_text(up, 1, vals[i], -1, SQLITE_TRANSIENT);
            sqlite3_bind_int64(up, 2, ids[i]);
            hl_step_done(db, up);
        }
    }
    free(ids); free(vals);
}
static void hl_migrate_profiles(hl_db *db) {
    static const struct { const char *table, *column, *ddl; } cols[] = {
        {"documents", "created_at_jalali",
         "ALTER TABLE documents ADD COLUMN created_at_jalali TEXT NOT NULL DEFAULT ''"},
        {"documents", "created_by_user_id",
         "ALTER TABLE documents ADD COLUMN created_by_user_id INTEGER REFERENCES users(id)"},
        {"documents", "assigned_user_id",
         "ALTER TABLE documents ADD COLUMN assigned_user_id INTEGER REFERENCES users(id)"},
        {"documents", "immediate_paid_amount",
         "ALTER TABLE documents ADD COLUMN immediate_paid_amount INTEGER NOT NULL DEFAULT 0"},
        {"documents", "immediate_cash_account_id",
         "ALTER TABLE documents ADD COLUMN immediate_cash_account_id INTEGER REFERENCES cash_accounts(id)"},
        {"payments", "created_at",
         "ALTER TABLE payments ADD COLUMN created_at TEXT NOT NULL DEFAULT ''"},
        {"payments", "created_at_jalali",
         "ALTER TABLE payments ADD COLUMN created_at_jalali TEXT NOT NULL DEFAULT ''"},
        {"payments", "created_by_user_id",
         "ALTER TABLE payments ADD COLUMN created_by_user_id INTEGER REFERENCES users(id)"},
        {"payments", "assigned_user_id",
         "ALTER TABLE payments ADD COLUMN assigned_user_id INTEGER REFERENCES users(id)"},
        {"audit_logs", "at_jalali",
         "ALTER TABLE audit_logs ADD COLUMN at_jalali TEXT NOT NULL DEFAULT ''"},
        {"journal_entries", "created_at_jalali",
         "ALTER TABLE journal_entries ADD COLUMN created_at_jalali TEXT NOT NULL DEFAULT ''"},
    };
    for (size_t i = 0; i < sizeof cols / sizeof cols[0]; i++)
        if (!hl_table_has_column(db, cols[i].table, cols[i].column))
            hl_exec(db, cols[i].ddl);
    hl_exec(db, "CREATE INDEX IF NOT EXISTS idx_docs_assigned "
                "ON documents(assigned_user_id, created_at, id)");
    hl_exec(db, "CREATE INDEX IF NOT EXISTS idx_docs_creator "
                "ON documents(created_by_user_id)");
    hl_exec(db, "CREATE INDEX IF NOT EXISTS idx_payments_assigned "
                "ON payments(assigned_user_id, created_at, id)");
    /* Payment creation time = its document's creation time. */
    hl_exec(db, "UPDATE payments SET created_at=COALESCE("
                "(SELECT created_at FROM documents WHERE id=payments.document_id),'') "
                "WHERE created_at=''");
    /* Creator/assignee from the earliest reliably-mapped audit actor. */
    hl_exec(db,
        "UPDATE documents SET "
        "created_by_user_id=COALESCE(created_by_user_id, ("
        "  SELECT u.id FROM audit_logs a JOIN users u ON "
        "  (a.actor=u.username OR substr(a.actor,1,length(u.username)+1)=u.username||'@') "
        "  WHERE a.document_id=documents.id ORDER BY a.id LIMIT 1)), "
        "assigned_user_id=COALESCE(assigned_user_id, ("
        "  SELECT u.id FROM audit_logs a JOIN users u ON "
        "  (a.actor=u.username OR substr(a.actor,1,length(u.username)+1)=u.username||'@') "
        "  WHERE a.document_id=documents.id ORDER BY a.id LIMIT 1)) "
        "WHERE created_by_user_id IS NULL OR assigned_user_id IS NULL");
    hl_exec(db,
        "UPDATE payments SET "
        "created_by_user_id=COALESCE(created_by_user_id, "
        "  (SELECT created_by_user_id FROM documents WHERE id=payments.document_id)), "
        "assigned_user_id=COALESCE(assigned_user_id, "
        "  (SELECT assigned_user_id FROM documents WHERE id=payments.document_id)) "
        "WHERE created_by_user_id IS NULL OR assigned_user_id IS NULL");
    /* Immediate settlement from its inline journal (note تسویه نقدی,
     * cash line carries the amount/account). */
    hl_exec(db,
        "UPDATE documents SET "
        "immediate_paid_amount=COALESCE((SELECT SUM(l.debit+l.credit) "
        "  FROM journal_entries j JOIN journal_lines l ON l.journal_id=j.id "
        "  WHERE j.document_id=documents.id AND j.note='تسویه نقدی' "
        "  AND l.cash_account_id IS NOT NULL),0), "
        "immediate_cash_account_id=(SELECT l.cash_account_id "
        "  FROM journal_entries j JOIN journal_lines l ON l.journal_id=j.id "
        "  WHERE j.document_id=documents.id AND j.note='تسویه نقدی' "
        "  AND l.cash_account_id IS NOT NULL ORDER BY j.id,l.id LIMIT 1) "
        "WHERE immediate_paid_amount=0 AND EXISTS("
        "  SELECT 1 FROM journal_entries j WHERE j.document_id=documents.id "
        "  AND j.note='تسویه نقدی')");
    hl_backfill_jalali(db, "documents", "created_at", "created_at_jalali");
    hl_backfill_jalali(db, "payments", "created_at", "created_at_jalali");
    hl_backfill_jalali(db, "audit_logs", "at", "at_jalali");
    hl_backfill_jalali(db, "journal_entries", "created_at",
                       "created_at_jalali");
    hl_exec(db, "INSERT OR IGNORE INTO schema_migrations(version) VALUES(6)");
}


/* Migration v7 (buyer profiles + payment screenshots): contacts gain
 * tax_id; attachments store payment-screenshot image BLOBs in the
 * workspace DB (backup/restore and host networking stay consistent).
 * Idempotent; also run after restoring an older backup. */
static void hl_migrate_attachments(hl_db *db) {
    if (!hl_table_has_column(db, "contacts", "tax_id"))
        hl_exec(db, "ALTER TABLE contacts ADD COLUMN tax_id "
                    "TEXT NOT NULL DEFAULT ''");
    hl_exec(db,
        "CREATE TABLE IF NOT EXISTS attachments("
        "id INTEGER PRIMARY KEY, "
        "document_id INTEGER NOT NULL REFERENCES documents(id), "
        "payment_id INTEGER REFERENCES payments(id), "
        "contact_id INTEGER NOT NULL REFERENCES contacts(id), "
        "filename TEXT NOT NULL DEFAULT '', mime TEXT NOT NULL, "
        "size INTEGER NOT NULL CHECK(size>0), sha256 TEXT NOT NULL, "
        "data BLOB NOT NULL, note TEXT NOT NULL DEFAULT '', "
        "created_by_user_id INTEGER REFERENCES users(id), "
        "assigned_user_id INTEGER REFERENCES users(id), "
        "created_at TEXT NOT NULL DEFAULT (datetime('now')), "
        "created_at_jalali TEXT NOT NULL DEFAULT '')");
    hl_exec(db, "CREATE INDEX IF NOT EXISTS idx_attachments_document "
                "ON attachments(document_id, created_at, id)");
    hl_exec(db, "CREATE INDEX IF NOT EXISTS idx_attachments_contact "
                "ON attachments(contact_id, created_at, id)");
    hl_exec(db, "INSERT OR IGNORE INTO schema_migrations(version) VALUES(7)");
}

/* Migration v8 (product barcode): products.barcode exists in the
 * fresh schema; very old workspaces may lack the column. Non-empty
 * barcodes are unique among active products (partial unique index);
 * pre-existing duplicates keep the first product and clear the rest
 * so the index can be created. Idempotent; also after restore. */
static void hl_migrate_barcode(hl_db *db) {
    if (!hl_table_has_column(db, "products", "barcode"))
        hl_exec(db, "ALTER TABLE products ADD COLUMN barcode "
                    "TEXT NOT NULL DEFAULT ''");
    hl_exec(db, "UPDATE products SET barcode='' WHERE barcode<>'' "
                "AND active=1 AND id NOT IN (SELECT MIN(id) FROM products "
                "WHERE barcode<>'' AND active=1 GROUP BY barcode)");
    hl_exec(db, "CREATE UNIQUE INDEX IF NOT EXISTS idx_products_barcode "
                "ON products(barcode) WHERE active=1 AND barcode<>''");
    hl_exec(db, "INSERT OR IGNORE INTO schema_migrations(version) VALUES(8)");
}

hl_db *hl_open(const char *path, char *err, size_t err_cap) {
    hl_db *db = calloc(1, sizeof *db);
    if (!db) return NULL;
    snprintf(db->path, sizeof db->path, "%s", path ? path : ":memory:");
    if (sqlite3_open(path ? path : ":memory:", &db->sq) != SQLITE_OK) {
        if (err) snprintf(err, err_cap, "%s", db->sq ? sqlite3_errmsg(db->sq) : "open failed");
        if (db->sq) sqlite3_close(db->sq);
        free(db);
        return NULL;
    }
    sqlite3_busy_timeout(db->sq, 5000);
    hl_exec(db, "PRAGMA foreign_keys=ON");
    hl_exec(db, "PRAGMA journal_mode=WAL");
    hl_exec(db, "PRAGMA synchronous=NORMAL");
    /* Schema and chart-of-accounts baseline are read from the SQL file at
     * runtime; nothing is embedded in code. */
    if (hl_load_sql(db, "migrations/001_init.sql", "HELIUM_SCHEMA_SQL") != HL_OK) {
        if (err) snprintf(err, err_cap, "%s", db->err);
        hl_close(db);
        return NULL;
    }
    /* Migration v2 (auth columns) applied when missing; schema evolution
     * only, no data. */
    {
        sqlite3_stmt *st = hl_prep(db, "PRAGMA table_info(users)");
        int have_hash = 0, have_salt = 0;
        if (st) {
            while (sqlite3_step(st) == SQLITE_ROW) {
                const char *col = (const char *)sqlite3_column_text(st, 1);
                if (col && !strcmp(col, "password_hash")) have_hash = 1;
                if (col && !strcmp(col, "password_salt")) have_salt = 1;
            }
            sqlite3_finalize(st);
        }
        if (!have_hash) hl_exec(db, "ALTER TABLE users ADD COLUMN password_hash TEXT NOT NULL DEFAULT ''");
        if (!have_salt) hl_exec(db, "ALTER TABLE users ADD COLUMN password_salt TEXT NOT NULL DEFAULT ''");
        hl_exec(db, "INSERT OR IGNORE INTO schema_migrations(version) VALUES(2)");
    }
    /* Migration v3 (offline onboarding): display name, explicit
     * protection mode and recovery-key verifier. Schema only. */
    {
        static const char *cols[][2] = {
            {"display_name", "ALTER TABLE users ADD COLUMN display_name TEXT NOT NULL DEFAULT ''"},
            {"protection", "ALTER TABLE users ADD COLUMN protection TEXT NOT NULL DEFAULT ''"},
            {"recovery_hash", "ALTER TABLE users ADD COLUMN recovery_hash TEXT NOT NULL DEFAULT ''"},
            {"recovery_salt", "ALTER TABLE users ADD COLUMN recovery_salt TEXT NOT NULL DEFAULT ''"},
        };
        for (size_t c = 0; c < sizeof cols / sizeof cols[0]; c++) {
            sqlite3_stmt *st = hl_prep(db, "PRAGMA table_info(users)");
            int have = 0;
            if (st) {
                while (sqlite3_step(st) == SQLITE_ROW) {
                    const char *col = (const char *)sqlite3_column_text(st, 1);
                    if (col && !strcmp(col, cols[c][0])) have = 1;
                }
                sqlite3_finalize(st);
            }
            if (!have) hl_exec(db, cols[c][1]);
        }
        hl_exec(db, "UPDATE users SET protection=CASE WHEN LENGTH(password_hash)>0 "
                    "THEN 'password' ELSE 'none' END WHERE protection=''");
        hl_exec(db, "INSERT OR IGNORE INTO schema_migrations(version) VALUES(3)");
    }
    hl_migrate_discount_bps(db);
    hl_migrate_line_discount(db);
    hl_migrate_profiles(db);
    hl_migrate_attachments(db);
    hl_migrate_barcode(db);
    return db;
}
void hl_close(hl_db *db) {
    if (!db) return;
    if (db->remote) hl_remote_free(db->remote);
    if (db->sq) sqlite3_close(db->sq);
    free(db);
}

/* --- SQL file is the source of schema + chart-of-accounts baseline --- */
static char *read_whole_file(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n < 0) { fclose(f); return NULL; }
    char *buf = malloc((size_t)n + 1);
    if (!buf) { fclose(f); return NULL; }
    if (n > 0 && fread(buf, 1, (size_t)n, f) != (size_t)n) {
        free(buf); fclose(f); return NULL;
    }
    buf[n] = 0;
    fclose(f);
    return buf;
}
int hl_exec_sql_file(hl_db *db, const char *path) {
    char *sql = read_whole_file(path);
    if (!sql) {
        char msg[200];
        snprintf(msg, sizeof msg, "cannot read SQL file: %s", path);
        return hl_fail(db, HL_ERR_NOT_FOUND, msg);
    }
    int rc = hl_exec(db, sql);
    free(sql);
    if (rc != HL_OK) hl_rollback(db); /* file may have opened a transaction */
    return rc;
}
int hl_load_sql(hl_db *db, const char *rel, const char *env_var) {
    char path[1024];
    const char *env = env_var ? getenv(env_var) : NULL;
    if (env && *env) return hl_exec_sql_file(db, env);
    const char *data_dir = getenv("HELIUM_DATA_DIR");
    /* Relocatable install layout: bin/helium + share/helium/<rel>, so
     * an extracted artifact finds its schema wherever it lives. */
    char exe_dir[1024] = "", exe_share[1200] = "", exe_local[1200] = "";
    if (hl_plat_exe_dir(exe_dir, sizeof exe_dir) == 0) {
        snprintf(exe_share, sizeof exe_share, "%s/../share/helium", exe_dir);
        snprintf(exe_local, sizeof exe_local, "%s/share/helium", exe_dir);
    }
    const char *dirs[9];
    char dot[8] = ".", dotdot[8] = "..";
    dirs[0] = data_dir;
    dirs[1] = exe_share[0] ? exe_share : NULL;
    dirs[2] = exe_local[0] ? exe_local : NULL;
    dirs[3] = exe_dir[0] ? exe_dir : NULL;
    dirs[4] = dot;
    dirs[5] = dotdot;
#ifdef HELIUM_SOURCE_DIR
    dirs[6] = HELIUM_SOURCE_DIR;
#else
    dirs[6] = NULL;
#endif
#ifdef HELIUM_INSTALL_DATA_DIR
    dirs[7] = HELIUM_INSTALL_DATA_DIR;
#else
    dirs[7] = NULL;
#endif
    dirs[8] = NULL;
    for (int i = 0; i < 8; i++) {
        if (!dirs[i] || !*dirs[i]) continue;
        snprintf(path, sizeof path, "%s/%s", dirs[i], rel);
        FILE *probe = fopen(path, "rb");
        if (probe) {
            fclose(probe);
            return hl_exec_sql_file(db, path);
        }
    }
    char msg[200];
    snprintf(msg, sizeof msg,
             "SQL file not found: %s (set HELIUM_DATA_DIR or %s)",
             rel, env_var ? env_var : "HELIUM_DATA_DIR");
    return hl_fail(db, HL_ERR_NOT_FOUND, msg);
}

int hl_is_configured(hl_db *db) {
    return hl_scalar_i64(db, "SELECT COUNT(*) FROM businesses", 0, NULL) > 0;
}

/* --- persisted session (settings session.* keys, no secrets) --- */
static void session_now(hl_db *db, char *out, size_t cap) {
    sqlite3_stmt *st = hl_prep(db, "SELECT datetime('now')");
    out[0] = 0;
    if (st) {
        if (sqlite3_step(st) == SQLITE_ROW)
            snprintf(out, cap, "%s", (const char *)sqlite3_column_text(st, 0));
        sqlite3_finalize(st);
    }
}
static int session_write(hl_db *db, const char *state, const char *username,
                         int64_t user_id, int stamp_login) {
    char now[32], idbuf[32], business[128] = "";
    session_now(db, now, sizeof now);
    snprintf(idbuf, sizeof idbuf, "%lld", (long long)user_id);
    hl_get_setting(db, "business_name", business, sizeof business);
    int rc = hl_set_setting(db, "session.state", state);
    if (rc == HL_OK) rc = hl_set_setting(db, "session.username", username ? username : "");
    if (rc == HL_OK) rc = hl_set_setting(db, "session.user_id", idbuf);
    if (rc == HL_OK) rc = hl_set_setting(db, "session.business_name", business);
    if (rc == HL_OK && stamp_login) rc = hl_set_setting(db, "session.login_at", now);
    if (rc == HL_OK) rc = hl_set_setting(db, "session.updated_at", now);
    return rc;
}
static void session_read_raw(hl_db *db, hl_session *out) {
    char state[32] = "", idbuf[32] = "";
    memset(out, 0, sizeof *out);
    out->state = HL_SESSION_NONE;
    if (hl_get_setting(db, "session.state", state, sizeof state) == HL_OK) {
        if (!strcmp(state, "active")) out->state = HL_SESSION_ACTIVE;
        else if (!strcmp(state, "locked")) out->state = HL_SESSION_LOCKED;
        else if (!strcmp(state, "logged_out")) out->state = HL_SESSION_LOGGED_OUT;
    }
    hl_get_setting(db, "session.username", out->username, sizeof out->username);
    if (hl_get_setting(db, "session.user_id", idbuf, sizeof idbuf) == HL_OK)
        out->user_id = strtoll(idbuf, NULL, 10);
    hl_get_setting(db, "session.business_name", out->business_name,
                   sizeof out->business_name);
    if (!out->business_name[0])
        hl_get_setting(db, "business_name", out->business_name,
                       sizeof out->business_name);
    hl_get_setting(db, "session.login_at", out->login_at, sizeof out->login_at);
    hl_get_setting(db, "session.updated_at", out->updated_at,
                   sizeof out->updated_at);
}
int hl_session_get(hl_db *db, hl_session *out) {
    if (!out) return hl_fail(db, HL_ERR_VALIDATION, "session out required");
    session_read_raw(db, out);
    if (!hl_is_configured(db)) {
        /* First use: initial setup only, whatever stale keys exist. */
        out->state = HL_SESSION_NONE;
        out->user_id = 0;
        return HL_OK;
    }
    if (out->state != HL_SESSION_NONE) return HL_OK;
    /* Legacy configured DB (pre-session): migrate to an active owner
     * session instead of forcing setup/login on existing users. */
    char username[128] = "";
    snprintf(username, sizeof username, "%s", out->username);
    if (!username[0])
        hl_get_setting(db, "owner_username", username, sizeof username);
    if (!username[0]) {
        sqlite3_stmt *st = hl_prep(db,
            "SELECT username FROM users WHERE active=1 ORDER BY id LIMIT 1");
        if (st) {
            if (sqlite3_step(st) == SQLITE_ROW)
                snprintf(username, sizeof username, "%s",
                         (const char *)sqlite3_column_text(st, 0));
            sqlite3_finalize(st);
        }
    }
    if (username[0] && hl_session_start(db, username) == HL_OK) {
        session_read_raw(db, out);
        return HL_OK;
    }
    /* Owner setting without a user row (or no user at all): still treat
     * as logged in; never dead-end a configured database at login. */
    session_write(db, "active", username, 0, 1);
    session_read_raw(db, out);
    return HL_OK;
}
int hl_session_start(hl_db *db, const char *username) {
    if (!username || !*username)
        return hl_fail(db, HL_ERR_VALIDATION, "username required");
    if (!hl_is_configured(db))
        return hl_fail(db, HL_ERR_VALIDATION, "not configured");
    sqlite3_stmt *st = hl_prep(db,
        "SELECT id FROM users WHERE username=?1 AND active=1");
    if (!st) return HL_ERR;
    sqlite3_bind_text(st, 1, username, -1, SQLITE_TRANSIENT);
    int64_t user_id = 0;
    if (sqlite3_step(st) == SQLITE_ROW) user_id = sqlite3_column_int64(st, 0);
    sqlite3_finalize(st);
    if (!user_id) return hl_fail(db, HL_ERR_NOT_FOUND, "user not found");
    return session_write(db, "active", username, user_id, 1);
}
int hl_session_lock(hl_db *db) {
    hl_session s;
    int rc = hl_session_get(db, &s);
    if (rc != HL_OK) return rc;
    if (s.state == HL_SESSION_NONE || s.state == HL_SESSION_LOGGED_OUT)
        return hl_fail(db, HL_ERR_VALIDATION, "no active session to lock");
    return session_write(db, "locked", s.username, s.user_id, 0);
}
int hl_session_logout(hl_db *db) {
    hl_session s;
    int rc = hl_session_get(db, &s);
    if (rc != HL_OK) return rc;
    if (s.state == HL_SESSION_NONE)
        return hl_fail(db, HL_ERR_VALIDATION, "not configured");
    /* Clear the active session; username/business stay remembered only
     * so the login form can prefill them. Config is untouched. */
    return session_write(db, "logged_out", s.username, 0, 0);
}
static int non_empty(const char *s) { return s && *s; }
int hl_setup_business(hl_db *db, const hl_setup *st) {
    if (!st || !non_empty(st->business_name) || !non_empty(st->currency) ||
        !non_empty(st->fiscal_name) || !non_empty(st->fiscal_start) ||
        !non_empty(st->fiscal_end) || !non_empty(st->warehouse_name) ||
        !non_empty(st->cash_account_name) || !non_empty(st->owner_username))
        return hl_fail(db, HL_ERR_VALIDATION, "setup fields are required");
    /* Setup never overwrites an existing workspace. */
    if (hl_is_configured(db))
        return hl_fail(db, HL_ERR_VALIDATION, "workspace already configured");
    if (hl_begin(db) != HL_OK) return HL_ERR;
    int rc = HL_OK;
    sqlite3_stmt *q = hl_prep(db,
        "INSERT INTO businesses(id,name,currency) VALUES(1,?1,?2)");
    if (!q) rc = HL_ERR;
    else {
        sqlite3_bind_text(q, 1, st->business_name, -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(q, 2, st->currency, -1, SQLITE_TRANSIENT);
        rc = hl_step_done(db, q);
    }
    int64_t id = 0;
    if (rc == HL_OK) rc = hl_set_setting(db, "business_name", st->business_name);
    if (rc == HL_OK) rc = hl_set_setting(db, "currency", st->currency);
    if (rc == HL_OK) rc = hl_set_setting(db, "fiscal_year", st->fiscal_name);
    if (rc == HL_OK) rc = hl_set_setting(db, "owner_username", st->owner_username);
    if (rc == HL_OK) {
        q = hl_prep(db, "INSERT INTO fiscal_periods(name,start_date,end_date,closed) VALUES(?1,?2,?3,0)");
        if (!q) rc = HL_ERR;
        else {
            sqlite3_bind_text(q, 1, st->fiscal_name, -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(q, 2, st->fiscal_start, -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(q, 3, st->fiscal_end, -1, SQLITE_TRANSIENT);
            rc = hl_step_done(db, q);
        }
    }
    if (rc == HL_OK && hl_first_id(db, "warehouses", &id) != HL_OK)
        rc = hl_create_warehouse(db, "W01", st->warehouse_name, &id);
    if (rc == HL_OK && hl_first_id(db, "cash_accounts", &id) != HL_OK) {
        rc = hl_create_cash_account(db, st->cash_account_name, "cash", &id);
        if (rc == HL_OK && non_empty(st->bank_account_name))
            rc = hl_create_cash_account(db, st->bank_account_name, "bank", &id);
    }
    if (rc == HL_OK) {
        q = hl_prep(db, "INSERT OR IGNORE INTO users(username,role) VALUES(?1,'owner')");
        if (!q) rc = HL_ERR;
        else {
            sqlite3_bind_text(q, 1, st->owner_username, -1, SQLITE_TRANSIENT);
            rc = hl_step_done(db, q);
        }
    }
    /* Initial setup also saves the owner's logged-in session, so the
     * next launch goes straight to the dashboard. */
    if (rc == HL_OK) rc = hl_session_start(db, st->owner_username);
    if (rc != HL_OK) { hl_rollback(db); return rc; }
    return hl_commit(db);
}
int hl_backup(hl_db *db, const char *dest_path) {
    sqlite3 *dest = NULL;
    if (!dest_path) return hl_fail(db, HL_ERR_VALIDATION, "backup path required");
    if (sqlite3_open(dest_path, &dest) != SQLITE_OK) {
        if (dest) sqlite3_close(dest);
        return hl_fail(db, HL_ERR, "cannot open backup destination");
    }
    sqlite3_backup *bk = sqlite3_backup_init(dest, "main", db->sq, "main");
    int rc = bk ? sqlite3_backup_step(bk, -1) : SQLITE_ERROR;
    if (bk) sqlite3_backup_finish(bk);
    sqlite3_close(dest);
    if (rc != SQLITE_DONE) return hl_fail(db, HL_ERR, "backup failed");
    hl_set_setting(db, "last_backup_path", dest_path);
    {
        sqlite3_stmt *st = hl_prep(db, "SELECT date('now')");
        char today[32] = "";
        if (st) {
            if (sqlite3_step(st) == SQLITE_ROW)
                snprintf(today, sizeof today, "%s",
                         (const char *)sqlite3_column_text(st, 0));
            sqlite3_finalize(st);
        }
        if (today[0]) hl_set_setting(db, "last_backup_date", today);
    }
    hl_audit(db, "پشتیبان‌گیری", 0, dest_path);
    return HL_OK;
}
int hl_restore(hl_db *db, const char *src_path) {
    sqlite3 *src = NULL;
    if (!src_path) return hl_fail(db, HL_ERR_VALIDATION, "restore path required");
    if (sqlite3_open_v2(src_path, &src, SQLITE_OPEN_READONLY, NULL) != SQLITE_OK) {
        if (src) sqlite3_close(src);
        return hl_fail(db, HL_ERR, "cannot open backup source");
    }
    sqlite3_backup *bk = sqlite3_backup_init(db->sq, "main", src, "main");
    int rc = bk ? sqlite3_backup_step(bk, -1) : SQLITE_ERROR;
    if (bk) sqlite3_backup_finish(bk);
    sqlite3_close(src);
    if (rc != SQLITE_DONE) return hl_fail(db, HL_ERR, "restore failed");
    hl_exec(db, "PRAGMA foreign_keys=ON");
    hl_migrate_discount_bps(db); /* older backups may predate v4 */
    hl_migrate_line_discount(db); /* ... or v5 (per-item discount) */
    hl_migrate_profiles(db);     /* ... or v6 (profiles/timestamps) */
    hl_migrate_attachments(db);  /* ... or v7 (buyer screenshots) */
    hl_migrate_barcode(db);      /* ... or v8 (product barcode) */
    return HL_OK;
}

int hl_add_money(hl_money a, hl_money b, hl_money *out) {
    if ((b > 0 && a > INT64_MAX - b) || (b < 0 && a < INT64_MIN - b)) return HL_ERR_OVERFLOW;
    *out = a + b;
    return HL_OK;
}
int hl_mul_qty_price(hl_qty qty_milli, hl_money unit_price, hl_money *out) {
    /* qty*price/1000, rounded half away from zero. Portable: MSVC has
     * no __int128, so this goes through hl_plat_mul_div_i64_round. */
    if (!out) return HL_ERR_VALIDATION;
    return hl_plat_mul_div_i64_round(qty_milli, unit_price, 1000, out, 1)
               ? HL_ERR_OVERFLOW
               : HL_OK;
}

/* Persian/Arabic normalization for search: ي->ی ك->ک ة->ه, strip ZWNJ/diacritics. */
void hl_normalize_fa(const char *in, char *out, size_t cap) {
    size_t o = 0;
    if (!cap) return;
    for (const unsigned char *p = (const unsigned char *)(in ? in : ""); *p && o + 4 < cap;) {
        unsigned cp; int len;
        if (*p < 0x80) { cp = *p; len = 1; }
        else if ((*p & 0xE0) == 0xC0) { cp = *p & 0x1F; len = 2; }
        else if ((*p & 0xF0) == 0xE0) { cp = *p & 0x0F; len = 3; }
        else { cp = *p & 0x07; len = 4; }
        for (int i = 1; i < len && p[i]; i++) cp = (cp << 6) | (p[i] & 0x3F);
        p += len;
        if (cp >= 0x06F0 && cp <= 0x06F9) cp = '0' + (cp - 0x06F0);
        else if (cp >= 0x0660 && cp <= 0x0669) cp = '0' + (cp - 0x0660);
        else if (cp >= 'A' && cp <= 'Z') cp = cp - 'A' + 'a';
        else if (cp == 0x064A) cp = 0x06CC;       /* ي -> ی */
        else if (cp == 0x0643) cp = 0x06A9;  /* ك -> ک */
        else if (cp == 0x0629) cp = 0x0647;  /* ة -> ه */
        else if (cp == 0x200C || (cp >= 0x064B && cp <= 0x0652)) continue;
        if (cp < 0x80) out[o++] = (char)cp;
        else if (cp < 0x800) { out[o++] = (char)(0xC0 | (cp >> 6)); out[o++] = (char)(0x80 | (cp & 0x3F)); }
        else if (cp < 0x10000) { out[o++] = (char)(0xE0 | (cp >> 12)); out[o++] = (char)(0x80 | ((cp >> 6) & 0x3F)); out[o++] = (char)(0x80 | (cp & 0x3F)); }
        else { out[o++] = (char)(0xF0 | (cp >> 18)); out[o++] = (char)(0x80 | ((cp >> 12) & 0x3F)); out[o++] = (char)(0x80 | ((cp >> 6) & 0x3F)); out[o++] = (char)(0x80 | (cp & 0x3F)); }
    }
    out[o] = 0;
}

static const char *FA_DIGITS[] = {"۰","۱","۲","۳","۴","۵","۶","۷","۸","۹"};
void hl_format_money(char *buf, size_t cap, hl_money value) {
    char tmp[32]; int neg = value < 0;
    uint64_t v = neg ? (uint64_t)(-(value + 1)) + 1 : (uint64_t)value;
    snprintf(tmp, sizeof tmp, "%llu", (unsigned long long)v);
    size_t o = 0, n = strlen(tmp);
    if (neg && o + 1 < cap) buf[o++] = '-';
    for (size_t i = 0; i < n; i++) {
        if (i && (n - i) % 3 == 0) { const char *s = "٬"; size_t l = strlen(s); if (o + l < cap) { memcpy(buf + o, s, l); o += l; } }
        const char *d = FA_DIGITS[tmp[i] - '0']; size_t l = strlen(d);
        if (o + l < cap) { memcpy(buf + o, d, l); o += l; }
    }
    if (cap) buf[o < cap ? o : cap - 1] = 0;
}
void hl_format_qty(char *buf, size_t cap, hl_qty qty_milli) {
    hl_money whole = qty_milli / 1000;
    long frac = (long)(qty_milli % 1000);
    if (frac < 0) frac = -frac;
    char w[64]; hl_format_money(w, sizeof w, whole);
    if (frac) snprintf(buf, cap, "%s.%03ld", w, frac);
    else snprintf(buf, cap, "%s", w);
}
int hl_parse_money(const char *text, hl_money *out) {
    if (!text) return HL_ERR_VALIDATION;
    int neg = 0, any = 0;
    int64_t v = 0; /* checked int64 accumulation; no __int128 (MSVC) */
    for (const unsigned char *p = (const unsigned char *)text; *p;) {
        unsigned cp; int len;
        if (*p < 0x80) { cp = *p; len = 1; }
        else if ((*p & 0xE0) == 0xC0) { cp = *p & 0x1F; len = 2; }
        else if ((*p & 0xF0) == 0xE0) { cp = *p & 0x0F; len = 3; }
        else { cp = *p & 0x07; len = 4; }
        for (int i = 1; i < len && p[i]; i++) cp = (cp << 6) | (p[i] & 0x3F);
        p += len;
        int d = -1;
        if (cp >= '0' && cp <= '9') d = (int)(cp - '0');
        else if (cp >= 0x06F0 && cp <= 0x06F9) d = (int)(cp - 0x06F0);
        else if (cp >= 0x0660 && cp <= 0x0669) d = (int)(cp - 0x0660);
        else if (cp == '-') neg = 1;
        else if (cp == ',' || cp == 0x066C || cp == ' ' || cp == 0x00A0) continue;
        else if (cp == '.') break;
        else continue;
        if (d >= 0) {
            any = 1;
            if (v > (INT64_MAX - d) / 10) return HL_ERR_OVERFLOW;
            v = v * 10 + d;
        }
    }
    if (!any) return HL_ERR_VALIDATION;
    *out = neg ? -(hl_money)v : (hl_money)v;
    return HL_OK;
}


/* Decode one UTF-8 codepoint; returns byte length. */
static int hl_utf8_cp(const unsigned char *p, unsigned *cp) {
    int len;
    if (*p < 0x80) { *cp = *p; len = 1; }
    else if ((*p & 0xE0) == 0xC0) { *cp = *p & 0x1F; len = 2; }
    else if ((*p & 0xF0) == 0xE0) { *cp = *p & 0x0F; len = 3; }
    else { *cp = *p & 0x07; len = 4; }
    for (int i = 1; i < len && p[i]; i++) *cp = (*cp << 6) | (p[i] & 0x3F);
    return len;
}
int hl_parse_percent_bps(const char *text, int *out_bps) {
    if (!text || !out_bps) return HL_ERR_VALIDATION;
    long whole = 0;
    int whole_digits = 0, frac_digits = 0, seen_sep = 0, any = 0;
    int frac_bps = 0;      /* first two fractional digits, in bps */
    int round_up = 0;      /* digits beyond 2 reach half a bp */
    int frac_nonzero = 0;
    for (const unsigned char *p = (const unsigned char *)text; *p;) {
        unsigned cp;
        p += hl_utf8_cp(p, &cp);
        int d = -1;
        if (cp >= '0' && cp <= '9') d = (int)(cp - '0');
        else if (cp >= 0x06F0 && cp <= 0x06F9) d = (int)(cp - 0x06F0);
        else if (cp >= 0x0660 && cp <= 0x0669) d = (int)(cp - 0x0660);
        else if (cp == ' ' || cp == 0x00A0 || cp == '%' || cp == 0x066A)
            continue; /* spaces and percent sign are decoration */
        else if (cp == '.' || cp == ',' || cp == 0x066B) {
            if (seen_sep) return HL_ERR_VALIDATION;
            seen_sep = 1;
            continue;
        } else return HL_ERR_VALIDATION; /* sign/letters/etc. rejected */
        any = 1;
        if (!seen_sep) {
            whole = whole * 10 + d;
            whole_digits++;
            if (whole > 100) return HL_ERR_VALIDATION;
        } else {
            frac_digits++;
            if (d) frac_nonzero = 1;
            if (frac_digits == 1) frac_bps += d * 10;
            else if (frac_digits == 2) frac_bps += d;
            else if (frac_digits == 3 && d >= 5) round_up = 1;
        }
    }
    if (!any || (!whole_digits && !frac_digits)) return HL_ERR_VALIDATION;
    if (seen_sep && !frac_digits) return HL_ERR_VALIDATION;
    if (whole == 100 && frac_nonzero) return HL_ERR_VALIDATION;
    long bps = whole * 100 + frac_bps + (round_up ? 1 : 0);
    if (bps > 10000) return HL_ERR_VALIDATION;
    *out_bps = (int)bps;
    return HL_OK;
}
void hl_format_percent_bps(char *buf, size_t cap, int bps) {
    if (!cap) return;
    if (bps < 0) bps = 0;
    if (bps > 10000) bps = 10000;
    char whole[32];
    hl_format_money(whole, sizeof whole, bps / 100);
    int frac = bps % 100;
    if (!frac) {
        snprintf(buf, cap, "%s٪", whole);
    } else if (frac % 10 == 0) {
        snprintf(buf, cap, "%s٫%s٪", whole, FA_DIGITS[frac / 10]);
    } else {
        snprintf(buf, cap, "%s٫%s%s٪", whole,
                 FA_DIGITS[frac / 10], FA_DIGITS[frac % 10]);
    }
}
int hl_discount_amount(hl_money subtotal, int discount_bps, hl_money *out) {
    if (!out || subtotal < 0 || discount_bps < 0 || discount_bps > 10000)
        return HL_ERR_VALIDATION;
    /* half-up: (subtotal*bps + 5000)/10000, decomposed so no
     * intermediate exceeds int64 (q*bps <= subtotal, r*bps < 1e8). */
    hl_money q = subtotal / 10000, r = subtotal % 10000;
    *out = q * discount_bps + (r * discount_bps + 5000) / 10000;
    return HL_OK;
}

int hl_create_contact(hl_db *db, const char *code, const char *name, const char *kind,
                      const char *phone, hl_money credit_limit, int64_t *out_id) {
    if (!name || !*name) return hl_fail(db, HL_ERR_VALIDATION, "contact name required");
    char norm[256]; hl_normalize_fa(name, norm, sizeof norm);
    char auto_code[32];
    if (!code || !*code) {
        int64_t n = hl_scalar_i64(db, "SELECT COALESCE(MAX(CAST(code AS INTEGER)),1000)+1 FROM contacts", 0, NULL);
        snprintf(auto_code, sizeof auto_code, "%lld", (long long)n);
        code = auto_code;
    }
    sqlite3_stmt *st = hl_prep(db, "INSERT INTO contacts(code,name,name_norm,kind,phone,mobile,credit_limit) VALUES(?1,?2,?3,?4,?5,?5,?6)");
    if (!st) return HL_ERR;
    sqlite3_bind_text(st, 1, code, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 2, name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 3, norm, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 4, kind ? kind : "customer", -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 5, phone ? phone : "", -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(st, 6, credit_limit);
    int rc = hl_step_done(db, st);
    if (rc == HL_OK && out_id) *out_id = sqlite3_last_insert_rowid(db->sq);
    return rc;
}
int hl_create_product(hl_db *db, const char *sku, const char *name, const char *unit,
                      int is_service, hl_money purchase_price, hl_money sale_price,
                      hl_qty low_stock_milli, int64_t *out_id) {
    if (!name || !*name) return hl_fail(db, HL_ERR_VALIDATION, "product name required");
    char norm[256]; hl_normalize_fa(name, norm, sizeof norm);
    char auto_sku[32];
    if (!sku || !*sku) {
        int64_t n = hl_scalar_i64(db, "SELECT COUNT(*)+1 FROM products", 0, NULL);
        snprintf(auto_sku, sizeof auto_sku, "SKU-%02lld", (long long)n);
        sku = auto_sku;
    }
    sqlite3_stmt *st = hl_prep(db, "INSERT INTO products(sku,name,name_norm,unit,is_service,purchase_price,sale_price,low_stock_milli) VALUES(?1,?2,?3,?4,?5,?6,?7,?8)");
    if (!st) return HL_ERR;
    sqlite3_bind_text(st, 1, sku, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 2, name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 3, norm, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 4, unit ? unit : "عدد", -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(st, 5, is_service ? 1 : 0);
    sqlite3_bind_int64(st, 6, purchase_price);
    sqlite3_bind_int64(st, 7, sale_price);
    sqlite3_bind_int64(st, 8, low_stock_milli);
    int rc = hl_step_done(db, st);
    if (rc == HL_OK && out_id) *out_id = sqlite3_last_insert_rowid(db->sq);
    return rc;
}
int hl_create_warehouse(hl_db *db, const char *code, const char *name, int64_t *out_id) {
    sqlite3_stmt *st = hl_prep(db, "INSERT INTO warehouses(code,name) VALUES(?1,?2)");
    if (!st) return HL_ERR;
    sqlite3_bind_text(st, 1, code, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 2, name, -1, SQLITE_TRANSIENT);
    int rc = hl_step_done(db, st);
    if (rc == HL_OK && out_id) *out_id = sqlite3_last_insert_rowid(db->sq);
    return rc;
}
int hl_create_cash_account(hl_db *db, const char *name, const char *kind, int64_t *out_id) {
    sqlite3_stmt *st = hl_prep(db, "INSERT INTO cash_accounts(name,kind) VALUES(?1,?2)");
    if (!st) return HL_ERR;
    sqlite3_bind_text(st, 1, name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 2, kind ? kind : "cash", -1, SQLITE_TRANSIENT);
    int rc = hl_step_done(db, st);
    if (rc == HL_OK && out_id) *out_id = sqlite3_last_insert_rowid(db->sq);
    return rc;
}
int hl_set_setting(hl_db *db, const char *key, const char *value) {
    sqlite3_stmt *st = hl_prep(db, "INSERT INTO settings(key,value) VALUES(?1,?2) ON CONFLICT(key) DO UPDATE SET value=excluded.value");
    if (!st) return HL_ERR;
    sqlite3_bind_text(st, 1, key, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 2, value ? value : "", -1, SQLITE_TRANSIENT);
    return hl_step_done(db, st);
}
int hl_get_setting(hl_db *db, const char *key, char *out, size_t cap) {
    sqlite3_stmt *st = hl_prep(db, "SELECT value FROM settings WHERE key=?1");
    if (!st) return HL_ERR;
    sqlite3_bind_text(st, 1, key, -1, SQLITE_TRANSIENT);
    int rc = HL_ERR_NOT_FOUND;
    if (sqlite3_step(st) == SQLITE_ROW) {
        snprintf(out, cap, "%s", (const char *)sqlite3_column_text(st, 0));
        rc = HL_OK;
    }
    sqlite3_finalize(st);
    return rc;
}
int hl_first_id(hl_db *db, const char *table, int64_t *out_id) {
    char sql[128];
    /* table is an internal constant at every call site */
    snprintf(sql, sizeof sql, "SELECT id FROM %s ORDER BY id LIMIT 1", table);
    sqlite3_stmt *st = hl_prep(db, sql);
    if (!st) return HL_ERR;
    int rc = HL_ERR_NOT_FOUND;
    if (sqlite3_step(st) == SQLITE_ROW) { *out_id = sqlite3_column_int64(st, 0); rc = HL_OK; }
    sqlite3_finalize(st);
    return rc;
}
