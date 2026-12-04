#include "internal.h"
#include "schema_sql.h"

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
    sqlite3_stmt *st = hl_prep(db, "INSERT INTO audit_logs(action,document_id,detail) VALUES(?1,?2,?3)");
    if (!st) return HL_ERR;
    sqlite3_bind_text(st, 1, action, -1, SQLITE_TRANSIENT);
    if (doc_id) sqlite3_bind_int64(st, 2, doc_id); else sqlite3_bind_null(st, 2);
    sqlite3_bind_text(st, 3, detail ? detail : "", -1, SQLITE_TRANSIENT);
    return hl_step_done(db, st);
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

static const char *ACCOUNTS[][4] = {
    {"1100","صندوق و بانک","دارایی","بدهکار"},
    {"1200","چک‌های دریافتی","دارایی","بدهکار"},
    {"1300","حساب‌های دریافتنی","دارایی","بدهکار"},
    {"1400","موجودی کالا","دارایی","بدهکار"},
    {"1500","مالیات ورودی","دارایی","بدهکار"},
    {"2100","حساب‌های پرداختنی","بدهی","بستانکار"},
    {"2200","چک‌های پرداختی","بدهی","بستانکار"},
    {"2300","مالیات خروجی","بدهی","بستانکار"},
    {"3100","سرمایه و افتتاحیه","حقوق مالکانه","بستانکار"},
    {"4100","درآمد فروش","درآمد","بستانکار"},
    {"4110","برگشت از فروش","درآمد","بدهکار"},
    {"4200","سایر درآمدها","درآمد","بستانکار"},
    {"5100","بهای تمام‌شده کالای فروش‌رفته","هزینه","بدهکار"},
    {"5200","هزینه‌های عملیاتی","هزینه","بدهکار"},
    {"5300","تعدیل موجودی","هزینه","بدهکار"},
};

hl_db *hl_open(const char *path, char *err, size_t err_cap) {
    hl_db *db = calloc(1, sizeof *db);
    if (!db) return NULL;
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
    if (hl_exec(db, HL_SCHEMA_SQL) != HL_OK) {
        if (err) snprintf(err, err_cap, "%s", db->err);
        hl_close(db);
        return NULL;
    }
    hl_exec(db, "INSERT OR IGNORE INTO schema_migrations(version) VALUES(1)");
    hl_exec(db, "INSERT OR IGNORE INTO businesses(id,name) VALUES(1,'فروشگاه آریا')");
    hl_exec(db, "INSERT OR IGNORE INTO users(username,role) VALUES('مدیر','مالک')");
    for (size_t i = 0; i < sizeof ACCOUNTS / sizeof ACCOUNTS[0]; i++) {
        sqlite3_stmt *st = hl_prep(db, "INSERT OR IGNORE INTO accounts(code,name,grp,nature) VALUES(?1,?2,?3,?4)");
        if (st) {
            for (int j = 0; j < 4; j++) sqlite3_bind_text(st, j + 1, ACCOUNTS[i][j], -1, SQLITE_TRANSIENT);
            hl_step_done(db, st);
        }
    }
    return db;
}
void hl_close(hl_db *db) {
    if (!db) return;
    if (db->sq) sqlite3_close(db->sq);
    free(db);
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
    return HL_OK;
}

int hl_add_money(hl_money a, hl_money b, hl_money *out) {
    if ((b > 0 && a > INT64_MAX - b) || (b < 0 && a < INT64_MIN - b)) return HL_ERR_OVERFLOW;
    *out = a + b;
    return HL_OK;
}
int hl_mul_qty_price(hl_qty qty_milli, hl_money unit_price, hl_money *out) {
#if defined(__SIZEOF_INT128__)
    __int128 v = (__int128)qty_milli * unit_price;
    __int128 r = v >= 0 ? (v + 500) / 1000 : (v - 500) / 1000;
    if (r > INT64_MAX || r < INT64_MIN) return HL_ERR_OVERFLOW;
    *out = (hl_money)r;
    return HL_OK;
#else
    if (unit_price != 0 && qty_milli > INT64_MAX / unit_price) return HL_ERR_OVERFLOW;
    *out = qty_milli * unit_price / 1000;
    return HL_OK;
#endif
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
        if (cp == 0x064A) cp = 0x06CC;       /* ي -> ی */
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
    int neg = 0, any = 0; __int128 v = 0;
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
        if (d >= 0) { v = v * 10 + d; any = 1; if (v > INT64_MAX) return HL_ERR_OVERFLOW; }
    }
    if (!any) return HL_ERR_VALIDATION;
    *out = neg ? -(hl_money)v : (hl_money)v;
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
