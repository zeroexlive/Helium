/* Functional-spec services: normalized global search, picker lists,
 * document actions, notifications, visual-preference theme JSON and
 * local password auth. All business data comes from SQLite; the only
 * literals here are labels/keys, never sample/business rows. */
#include "internal.h"
#include <ctype.h>
#ifdef HELIUM_HAVE_OPENSSL
#include <openssl/evp.h>
#include <openssl/rand.h>
#endif

static void copy_text(char *out, size_t cap, sqlite3_stmt *st, int col) {
    const unsigned char *t = sqlite3_column_text(st, col);
    snprintf(out, cap, "%s", t ? (const char *)t : "");
}
static int list_named(hl_db *db, const char *sql, hl_named *out, int cap, int *count) {
    sqlite3_stmt *st = hl_prep(db, sql);
    if (!st) return HL_ERR;
    int n = 0;
    while (sqlite3_step(st) == SQLITE_ROW && n < cap) {
        memset(&out[n], 0, sizeof out[n]);
        out[n].id = sqlite3_column_int64(st, 0);
        copy_text(out[n].name, sizeof out[n].name, st, 1);
        copy_text(out[n].sub, sizeof out[n].sub, st, 2);
        out[n].balance = sqlite3_column_int64(st, 3);
        out[n].archived = sqlite3_column_int(st, 4);
        n++;
    }
    sqlite3_finalize(st);
    *count = n;
    return HL_OK;
}
int hl_list_contacts(hl_db *db, hl_named *out, int cap, int *count) {
    return list_named(db,
        "SELECT id,name,code||' · '||COALESCE(NULLIF(mobile,''),phone),"
        "COALESCE((SELECT SUM(debit-credit) FROM journal_lines WHERE contact_id=contacts.id),0),"
        "archived FROM contacts ORDER BY archived,name", out, cap, count);
}
int hl_list_warehouses(hl_db *db, hl_named *out, int cap, int *count) {
    return list_named(db,
        "SELECT id,name,code,0,CASE WHEN active THEN 0 ELSE 1 END "
        "FROM warehouses ORDER BY id", out, cap, count);
}
int hl_list_cash_accounts(hl_db *db, hl_named *out, int cap, int *count) {
    return list_named(db,
        "SELECT id,name,kind,"
        "COALESCE((SELECT SUM(debit-credit) FROM journal_lines WHERE cash_account_id=cash_accounts.id),0),"
        "CASE WHEN active THEN 0 ELSE 1 END FROM cash_accounts ORDER BY id",
        out, cap, count);
}
static int update_one(hl_db *db, const char *sql, int64_t id, int64_t v) {
    sqlite3_stmt *st = hl_prep(db, sql);
    if (!st) return HL_ERR;
    sqlite3_bind_int64(st, 1, v);
    sqlite3_bind_int64(st, 2, id);
    int rc = hl_step_done(db, st);
    if (rc == HL_OK && sqlite3_changes(db->sq) == 0)
        return hl_fail(db, HL_ERR_NOT_FOUND, "record not found");
    return rc;
}
int hl_set_contact_archived(hl_db *db, int64_t id, int archived) {
    int rc = update_one(db, "UPDATE contacts SET archived=?1 WHERE id=?2", id, archived ? 1 : 0);
    if (rc == HL_OK) hl_audit(db, archived ? "بایگانی شخص" : "فعال‌سازی شخص", 0, "");
    return rc;
}
int hl_set_product_active(hl_db *db, int64_t id, int active) {
    int rc = update_one(db, "UPDATE products SET active=?1 WHERE id=?2", id, active ? 1 : 0);
    if (rc == HL_OK) hl_audit(db, active ? "فعال‌سازی کالا" : "بایگانی کالا", 0, "");
    return rc;
}
int hl_update_contact(hl_db *db, int64_t id, const char *name, const char *kind,
                      const char *phone, hl_money credit_limit) {
    if (!name || !*name) return hl_fail(db, HL_ERR_VALIDATION, "contact name required");
    char norm[256]; hl_normalize_fa(name, norm, sizeof norm);
    sqlite3_stmt *st = hl_prep(db,
        "UPDATE contacts SET name=?1,name_norm=?2,kind=?3,phone=?4,mobile=?4,"
        "credit_limit=?5 WHERE id=?6");
    if (!st) return HL_ERR;
    sqlite3_bind_text(st, 1, name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 2, norm, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 3, kind ? kind : "customer", -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 4, phone ? phone : "", -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(st, 5, credit_limit);
    sqlite3_bind_int64(st, 6, id);
    int rc = hl_step_done(db, st);
    if (rc == HL_OK && sqlite3_changes(db->sq) == 0)
        return hl_fail(db, HL_ERR_NOT_FOUND, "contact not found");
    return rc;
}
int hl_update_product(hl_db *db, int64_t id, const char *name, const char *unit,
                      hl_money purchase_price, hl_money sale_price, hl_qty low_stock_milli) {
    if (!name || !*name) return hl_fail(db, HL_ERR_VALIDATION, "product name required");
    char norm[256]; hl_normalize_fa(name, norm, sizeof norm);
    sqlite3_stmt *st = hl_prep(db,
        "UPDATE products SET name=?1,name_norm=?2,unit=?3,purchase_price=?4,"
        "sale_price=?5,low_stock_milli=?6 WHERE id=?7");
    if (!st) return HL_ERR;
    sqlite3_bind_text(st, 1, name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 2, norm, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 3, unit && *unit ? unit : "عدد", -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(st, 4, purchase_price);
    sqlite3_bind_int64(st, 5, sale_price);
    sqlite3_bind_int64(st, 6, low_stock_milli);
    sqlite3_bind_int64(st, 7, id);
    int rc = hl_step_done(db, st);
    if (rc == HL_OK && sqlite3_changes(db->sq) == 0)
        return hl_fail(db, HL_ERR_NOT_FOUND, "product not found");
    return rc;
}
static int find_by_text(hl_db *db, const char *sql, const char *v, int64_t *out) {
    sqlite3_stmt *st = hl_prep(db, sql);
    if (!st) return HL_ERR;
    sqlite3_bind_text(st, 1, v ? v : "", -1, SQLITE_TRANSIENT);
    int rc = HL_ERR_NOT_FOUND;
    if (sqlite3_step(st) == SQLITE_ROW) { *out = sqlite3_column_int64(st, 0); rc = HL_OK; }
    sqlite3_finalize(st);
    if (rc != HL_OK) hl_fail(db, rc, "record not found");
    return rc;
}
int hl_find_contact_by_code(hl_db *db, const char *code, int64_t *out) {
    return find_by_text(db, "SELECT id FROM contacts WHERE code=?1", code, out);
}
int hl_find_product_by_sku(hl_db *db, const char *sku, int64_t *out) {
    return find_by_text(db, "SELECT id FROM products WHERE sku=?1", sku, out);
}
int hl_find_document_by_number(hl_db *db, const char *number, int64_t *out, int *kind) {
    sqlite3_stmt *st = hl_prep(db,
        "SELECT id,kind FROM documents WHERE number=?1 ORDER BY id DESC LIMIT 1");
    if (!st) return HL_ERR;
    sqlite3_bind_text(st, 1, number ? number : "", -1, SQLITE_TRANSIENT);
    int rc = HL_ERR_NOT_FOUND;
    if (sqlite3_step(st) == SQLITE_ROW) {
        *out = sqlite3_column_int64(st, 0);
        if (kind) *kind = sqlite3_column_int(st, 1);
        rc = HL_OK;
    }
    sqlite3_finalize(st);
    if (rc != HL_OK) hl_fail(db, rc, "document not found");
    return rc;
}

/* Build an hl_table from a query with format chars s/m/q/j (as query.c). */
static int table_from(hl_db *db, const char *sql, int64_t p1, const char *fmt,
                      hl_table *out) {
    memset(out, 0, sizeof *out);
    sqlite3_stmt *st = hl_prep(db, sql);
    if (!st) return HL_ERR;
    sqlite3_bind_int64(st, 1, p1);
    int cols = sqlite3_column_count(st), cap = 16, rows = 0;
    char **cells = malloc(sizeof(char *) * (size_t)cap * (size_t)cols);
    if (!cells) { sqlite3_finalize(st); return HL_ERR; }
    while (sqlite3_step(st) == SQLITE_ROW) {
        if (rows == cap) {
            cap *= 2;
            char **nc = realloc(cells, sizeof(char *) * (size_t)cap * (size_t)cols);
            if (!nc) { sqlite3_finalize(st); return HL_ERR; }
            cells = nc;
        }
        for (int c = 0; c < cols; c++) {
            char buf[256];
            char f = fmt && c < (int)strlen(fmt) ? fmt[c] : 's';
            if (sqlite3_column_type(st, c) == SQLITE_NULL) snprintf(buf, sizeof buf, "—");
            else if (f == 'm') hl_format_money(buf, sizeof buf, sqlite3_column_int64(st, c));
            else if (f == 'q') hl_format_qty(buf, sizeof buf, sqlite3_column_int64(st, c));
            else if (f == 'j') hl_fmt_date_fa(buf, sizeof buf,
                                               (const char *)sqlite3_column_text(st, c));
            else snprintf(buf, sizeof buf, "%s", (const char *)sqlite3_column_text(st, c));
            size_t n = strlen(buf) + 1;
            cells[rows * cols + c] = malloc(n);
            if (cells[rows * cols + c]) memcpy(cells[rows * cols + c], buf, n);
        }
        rows++;
    }
    sqlite3_finalize(st);
    out->cols = cols; out->rows = rows; out->cells = cells;
    return HL_OK;
}
int hl_contact_ledger_table(hl_db *db, int64_t contact_id, hl_table *out) {
    return table_from(db,
        "SELECT j.date,COALESCE(d.number,'—'),j.note,l.debit,l.credit,"
        "SUM(l.debit-l.credit) OVER (ORDER BY j.id,l.id) FROM journal_lines l "
        "JOIN journal_entries j ON j.id=l.journal_id "
        "LEFT JOIN documents d ON d.id=j.document_id "
        "WHERE l.contact_id=?1 ORDER BY j.id,l.id", contact_id, "jssmmm", out);
}
int hl_document_lines_table(hl_db *db, int64_t document_id, hl_table *out) {
    return table_from(db,
        "SELECT p.name,l.qty_milli,l.unit_price,l.line_total "
        "FROM document_lines l JOIN products p ON p.id=l.product_id "
        "WHERE l.document_id=?1 ORDER BY l.id", document_id, "sqmm", out);
}
int hl_document_info_get(hl_db *db, int64_t document_id, hl_document_info *o) {
    memset(o, 0, sizeof *o);
    sqlite3_stmt *st = hl_prep(db,
        "SELECT d.id,d.kind,d.number,d.status,d.date,COALESCE(d.due_date,''),"
        "COALESCE(c.name,'—'),COALESCE(w.name,'—'),COALESCE(d.contact_id,0),"
        "COALESCE(d.warehouse_id,0),COALESCE(d.original_document_id,0),"
        "d.total,d.discount,d.tax,"
        "COALESCE((SELECT SUM(amount) FROM payment_allocations WHERE document_id=d.id),0),"
        "d.note FROM documents d LEFT JOIN contacts c ON c.id=d.contact_id "
        "LEFT JOIN warehouses w ON w.id=d.warehouse_id WHERE d.id=?1");
    if (!st) return HL_ERR;
    sqlite3_bind_int64(st, 1, document_id);
    int rc = HL_ERR_NOT_FOUND;
    if (sqlite3_step(st) == SQLITE_ROW) {
        o->id = sqlite3_column_int64(st, 0);
        o->kind = sqlite3_column_int(st, 1);
        copy_text(o->number, sizeof o->number, st, 2);
        copy_text(o->status, sizeof o->status, st, 3);
        copy_text(o->date, sizeof o->date, st, 4);
        copy_text(o->due_date, sizeof o->due_date, st, 5);
        copy_text(o->contact, sizeof o->contact, st, 6);
        copy_text(o->warehouse, sizeof o->warehouse, st, 7);
        o->contact_id = sqlite3_column_int64(st, 8);
        o->warehouse_id = sqlite3_column_int64(st, 9);
        o->original_document_id = sqlite3_column_int64(st, 10);
        o->total = sqlite3_column_int64(st, 11);
        o->discount = sqlite3_column_int64(st, 12);
        o->tax = sqlite3_column_int64(st, 13);
        o->paid = sqlite3_column_int64(st, 14);
        copy_text(o->note, sizeof o->note, st, 15);
        o->remaining = o->total - o->paid;
        rc = HL_OK;
    }
    sqlite3_finalize(st);
    if (rc != HL_OK) hl_fail(db, rc, "document not found");
    return rc;
}
int hl_duplicate_document(hl_db *db, int64_t document_id, int64_t *out_draft_id) {
    hl_document_info info;
    int rc = hl_document_info_get(db, document_id, &info);
    if (rc) return rc;
    if (info.kind < HL_DOC_SALE || info.kind > HL_DOC_QUOTATION)
        return hl_fail(db, HL_ERR_VALIDATION, "only invoice documents can be duplicated");
    /* Load lines, then create a draft through the normal service so
     * numbering/validation stay in one place. No payment/return links. */
    hl_line lines[64]; int n = 0;
    sqlite3_stmt *st = hl_prep(db,
        "SELECT product_id,qty_milli,unit_price FROM document_lines "
        "WHERE document_id=?1 ORDER BY id");
    if (!st) return HL_ERR;
    sqlite3_bind_int64(st, 1, document_id);
    while (sqlite3_step(st) == SQLITE_ROW && n < 64) {
        lines[n].product_id = sqlite3_column_int64(st, 0);
        lines[n].qty_milli = sqlite3_column_int64(st, 1);
        lines[n].unit_price = sqlite3_column_int64(st, 2);
        n++;
    }
    sqlite3_finalize(st);
    if (!n) return hl_fail(db, HL_ERR_VALIDATION, "document has no lines");
    int kind = info.kind == HL_DOC_RETURN_SALE ? HL_DOC_SALE :
               info.kind == HL_DOC_RETURN_PURCHASE ? HL_DOC_PURCHASE : info.kind;
    hl_invoice inv = {.kind = kind, .contact_id = info.contact_id,
        .warehouse_id = info.warehouse_id, .date = info.date,
        .due_date = info.due_date[0] ? info.due_date : NULL,
        .discount = info.discount, .note = info.note,
        .lines = lines, .line_count = n};
    rc = hl_create_draft(db, &inv, out_draft_id);
    if (rc == HL_OK) hl_audit(db, "تکثیر سند", *out_draft_id, info.number);
    return rc;
}
int hl_delete_draft(hl_db *db, int64_t document_id) {
    hl_document_info info;
    int rc = hl_document_info_get(db, document_id, &info);
    if (rc) return rc;
    if (strcmp(info.status, "draft") != 0)
        return hl_fail(db, HL_ERR_VALIDATION, "only drafts can be deleted");
    if (hl_begin(db)) return HL_ERR;
    sqlite3_stmt *st = hl_prep(db, "DELETE FROM document_lines WHERE document_id=?1");
    if (!st) { hl_rollback(db); return HL_ERR; }
    sqlite3_bind_int64(st, 1, document_id);
    rc = hl_step_done(db, st);
    if (rc == HL_OK) {
        st = hl_prep(db, "DELETE FROM documents WHERE id=?1 AND status='draft'");
        if (!st) rc = HL_ERR;
        else { sqlite3_bind_int64(st, 1, document_id); rc = hl_step_done(db, st); }
    }
    if (rc == HL_OK) rc = hl_audit(db, "حذف پیش‌نویس", 0, info.number);
    if (rc) { hl_rollback(db); return rc; }
    return hl_commit(db);
}
int hl_export_table_csv(const hl_table *t, const char *const *headers, int nheaders,
                        const char *path) {
    FILE *f = fopen(path, "wb");
    if (!f) return HL_ERR;
    fputs("\xEF\xBB\xBF", f);
    for (int c = 0; c < nheaders; c++)
        fprintf(f, "%s\"%s\"", c ? "," : "", headers[c]);
    if (nheaders) fputc('\n', f);
    for (int r = 0; r < t->rows; r++) {
        for (int c = 0; c < t->cols; c++) {
            if (c) fputc(',', f);
            /* Quote and double internal quotes. */
            fputc('"', f);
            for (const char *p = t->cells[r * t->cols + c]; *p; p++) {
                if (*p == '"') fputc('"', f);
                fputc((unsigned char)*p, f);
            }
            fputc('"', f);
        }
        fputc('\n', f);
    }
    fclose(f);
    return HL_OK;
}

static int contains_norm(const char *haystack, const char *needle_norm) {
    if (!haystack) return 0;
    char norm[512];
    hl_normalize_fa(haystack, norm, sizeof norm);
    return strstr(norm, needle_norm) != NULL;
}
int hl_search_global(hl_db *db, const char *query, hl_search_result *out, int cap,
                     int *count) {
    *count = 0;
    char q[256];
    hl_normalize_fa(query ? query : "", q, sizeof q);
    if (!q[0]) return HL_OK;
    /* Contacts: name/code/phone/company/national id. */
    sqlite3_stmt *st = hl_prep(db,
        "SELECT id,name,code,COALESCE(NULLIF(mobile,''),phone),company,national_id "
        "FROM contacts ORDER BY archived,name");
    if (!st) return HL_ERR;
    while (sqlite3_step(st) == SQLITE_ROW && *count < cap) {
        char name[160], code[64], phone[64], company[160], nid[64];
        copy_text(name, sizeof name, st, 1);
        copy_text(code, sizeof code, st, 2);
        copy_text(phone, sizeof phone, st, 3);
        copy_text(company, sizeof company, st, 4);
        copy_text(nid, sizeof nid, st, 5);
        if (contains_norm(name, q) || contains_norm(code, q) ||
            contains_norm(phone, q) || contains_norm(company, q) ||
            contains_norm(nid, q)) {
            hl_search_result *r = &out[(*count)++];
            r->kind = HL_SEARCH_CONTACT;
            r->id = sqlite3_column_int64(st, 0);
            snprintf(r->title, sizeof r->title, "%s", name);
            snprintf(r->sub, sizeof r->sub, "شخص · کد %s · %s", code, phone);
        }
    }
    sqlite3_finalize(st);
    st = hl_prep(db, "SELECT id,name,sku,barcode FROM products ORDER BY active DESC,name");
    if (!st) return HL_ERR;
    while (sqlite3_step(st) == SQLITE_ROW && *count < cap) {
        char name[160], sku[64], barcode[64];
        copy_text(name, sizeof name, st, 1);
        copy_text(sku, sizeof sku, st, 2);
        copy_text(barcode, sizeof barcode, st, 3);
        if (contains_norm(name, q) || contains_norm(sku, q) || contains_norm(barcode, q)) {
            hl_search_result *r = &out[(*count)++];
            r->kind = HL_SEARCH_PRODUCT;
            r->id = sqlite3_column_int64(st, 0);
            snprintf(r->title, sizeof r->title, "%s", name);
            snprintf(r->sub, sizeof r->sub, "کالا · %s", sku);
        }
    }
    sqlite3_finalize(st);
    st = hl_prep(db,
        "SELECT d.id,d.number,COALESCE(c.name,''),d.kind FROM documents d "
        "LEFT JOIN contacts c ON c.id=d.contact_id ORDER BY d.id DESC LIMIT 500");
    if (!st) return HL_ERR;
    while (sqlite3_step(st) == SQLITE_ROW && *count < cap) {
        char number[64], contact[160];
        copy_text(number, sizeof number, st, 1);
        copy_text(contact, sizeof contact, st, 2);
        if (contains_norm(number, q) || contains_norm(contact, q)) {
            hl_search_result *r = &out[(*count)++];
            r->kind = HL_SEARCH_DOCUMENT;
            r->id = sqlite3_column_int64(st, 0);
            snprintf(r->title, sizeof r->title, "سند %s", number);
            snprintf(r->sub, sizeof r->sub, "سند · %.100s", contact);
        }
    }
    sqlite3_finalize(st);
    return HL_OK;
}

int hl_notifications(hl_db *db, hl_notification *out, int cap, int *count) {
    *count = 0;
    sqlite3_stmt *st = hl_prep(db,
        "SELECT p.name,COALESCE(SUM(b.qty_milli),0),p.low_stock_milli FROM products p "
        "LEFT JOIN stock_balances b ON b.product_id=p.id "
        "WHERE p.is_service=0 AND p.active=1 GROUP BY p.id "
        "HAVING COALESCE(SUM(b.qty_milli),0)<=p.low_stock_milli ORDER BY p.name");
    if (!st) return HL_ERR;
    while (sqlite3_step(st) == SQLITE_ROW && *count < cap) {
        hl_notification *n = &out[(*count)++];
        char name[160], qty[64];
        copy_text(name, sizeof name, st, 0);
        hl_format_qty(qty, sizeof qty, sqlite3_column_int64(st, 1));
        snprintf(n->title, sizeof n->title, "کم‌موجودی: %.100s", name);
        snprintf(n->detail, sizeof n->detail, "موجودی فعلی %s", qty);
        snprintf(n->route, sizeof n->route, "inventory");
    }
    sqlite3_finalize(st);
    st = hl_prep(db,
        "SELECT d.number,COALESCE(c.name,''),d.due_date FROM documents d "
        "LEFT JOIN contacts c ON c.id=d.contact_id "
        "WHERE d.status='posted' AND d.kind IN (1,2) AND d.due_date IS NOT NULL "
        "AND d.due_date<date('now') ORDER BY d.due_date LIMIT 20");
    if (!st) return HL_ERR;
    while (sqlite3_step(st) == SQLITE_ROW && *count < cap) {
        hl_notification *n = &out[(*count)++];
        char number[64], contact[160], due[32], fa[64];
        copy_text(number, sizeof number, st, 0);
        copy_text(contact, sizeof contact, st, 1);
        copy_text(due, sizeof due, st, 2);
        hl_fmt_date_fa(fa, sizeof fa, due);
        snprintf(n->title, sizeof n->title, "سررسید گذشته: سند %s", number);
        snprintf(n->detail, sizeof n->detail, "%.100s · سررسید %s", contact, fa);
        snprintf(n->route, sizeof n->route, "report-contacts");
    }
    sqlite3_finalize(st);
    st = hl_prep(db,
        "SELECT number,due_date FROM cheques WHERE status='open' "
        "AND due_date<=date('now','+7 days') ORDER BY due_date LIMIT 20");
    if (!st) return HL_ERR;
    while (sqlite3_step(st) == SQLITE_ROW && *count < cap) {
        hl_notification *n = &out[(*count)++];
        char number[64], due[32], fa[64];
        copy_text(number, sizeof number, st, 0);
        copy_text(due, sizeof due, st, 1);
        hl_fmt_date_fa(fa, sizeof fa, due);
        snprintf(n->title, sizeof n->title, "چک نزدیک سررسید: %s", number);
        snprintf(n->detail, sizeof n->detail, "سررسید %s", fa);
        snprintf(n->route, sizeof n->route, "cheques");
    }
    sqlite3_finalize(st);
    return HL_OK;
}

/* --- theme JSON: only ui.* preference keys, validated --- */
static const char *THEME_KEYS[] = {
    "ui.theme_mode", "ui.accent", "ui.accent_hex", "ui.font_size",
    "ui.table_font_size", "ui.icon_size", "ui.scale", "ui.zoom", "ui.density",
    "ui.radius", "ui.sidebar_width", "ui.sidebar_collapsed", "ui.zebra",
    "ui.grid", "ui.contrast", "ui.digits", "ui.language", "ui.direction",
    "ui.motion", NULL};
static void json_escape(FILE *f, const char *s) {
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        if (*p == '"' || *p == '\\') fprintf(f, "\\%c", *p);
        else if (*p < 0x20) fprintf(f, "\\u%04x", *p);
        else fputc(*p, f);
    }
}
int hl_theme_export(hl_db *db, const char *path) {
    FILE *f = fopen(path, "wb");
    if (!f) return hl_fail(db, HL_ERR, "cannot open theme file for writing");
    fprintf(f, "{\n  \"helium_theme\": 1,\n  \"preferences\": {");
    int first = 1;
    for (int i = 0; THEME_KEYS[i]; i++) {
        char v[128] = "";
        if (hl_get_setting(db, THEME_KEYS[i], v, sizeof v) != HL_OK) {
            /* Zoom mirror: a legacy DB may hold only ui.scale (or
             * only ui.zoom); export both keys with the same value. */
            const char *mirror = !strcmp(THEME_KEYS[i], "ui.zoom") ? "ui.scale"
                               : !strcmp(THEME_KEYS[i], "ui.scale") ? "ui.zoom"
                               : NULL;
            if (!mirror || hl_get_setting(db, mirror, v, sizeof v) != HL_OK)
                continue;
        }
        fprintf(f, "%s\n    \"%s\": \"", first ? "" : ",", THEME_KEYS[i]);
        json_escape(f, v);
        fprintf(f, "\"");
        first = 0;
    }
    fprintf(f, "%s  }\n}\n", first ? "" : "\n");
    fclose(f);
    return HL_OK;
}
static int theme_value_valid(const char *key, const char *v) {
    /* Numeric ranges for size-like keys; short tokens otherwise. */
    struct { const char *key; long lo, hi; } ranges[] = {
        {"ui.font_size", 10, 24}, {"ui.table_font_size", 10, 24},
        {"ui.icon_size", 12, 32},
        /* Zoom 50-200%; ui.scale is the legacy key for the same
         * value, so old theme files (80-150) still import. */
        {"ui.scale", 50, 200}, {"ui.zoom", 50, 200},
        {"ui.radius", 0, 16}, {"ui.sidebar_width", 180, 320},
        {"ui.theme_mode", 0, 2}, {"ui.accent", 0, 5}, {"ui.density", 0, 2},
        {"ui.sidebar_collapsed", 0, 1}, {"ui.zebra", 0, 1}, {"ui.grid", 0, 1},
        {"ui.contrast", 0, 1}, {"ui.digits", 0, 1}, {"ui.motion", 0, 200}};
    for (size_t i = 0; i < sizeof ranges / sizeof ranges[0]; i++) {
        if (!strcmp(key, ranges[i].key)) {
            char *end = NULL;
            long n = strtol(v, &end, 10);
            return end && *end == 0 && n >= ranges[i].lo && n <= ranges[i].hi;
        }
    }
    if (!strcmp(key, "ui.accent_hex")) {
        if (strlen(v) != 7 || v[0] != '#') return 0;
        for (int i = 1; i < 7; i++) if (!isxdigit((unsigned char)v[i])) return 0;
        return 1;
    }
    if (!strcmp(key, "ui.language"))
        return !strcmp(v, "fa") || !strcmp(v, "en");
    if (!strcmp(key, "ui.direction"))
        return !strcmp(v, "auto") || !strcmp(v, "rtl") || !strcmp(v, "ltr");
    return 0;
}
int hl_theme_import(hl_db *db, const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return hl_fail(db, HL_ERR_NOT_FOUND, "theme file not found");
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n < 0 || n > 65536) { fclose(f); return hl_fail(db, HL_ERR_VALIDATION, "invalid theme file"); }
    char *buf = malloc((size_t)n + 1);
    if (!buf) { fclose(f); return HL_ERR; }
    if (n > 0 && fread(buf, 1, (size_t)n, f) != (size_t)n) {
        free(buf); fclose(f); return HL_ERR;
    }
    buf[n] = 0;
    fclose(f);
    if (!strstr(buf, "\"helium_theme\"")) {
        free(buf);
        return hl_fail(db, HL_ERR_VALIDATION, "not a Helium theme file");
    }
    /* Parse "ui.xxx": "value" pairs; validate ALL before applying any. */
    char keys[32][64], vals[32][128];
    int pairs = 0;
    for (int i = 0; THEME_KEYS[i] && pairs < 32; i++) {
        char needle[80];
        snprintf(needle, sizeof needle, "\"%s\"", THEME_KEYS[i]);
        const char *p = strstr(buf, needle);
        if (!p) continue;
        p += strlen(needle);
        while (*p && (*p == ' ' || *p == '\t' || *p == ':')) p++;
        if (*p != '"') { free(buf); return hl_fail(db, HL_ERR_VALIDATION, "invalid theme value"); }
        p++;
        size_t o = 0;
        while (*p && *p != '"' && o + 1 < sizeof vals[0]) {
            if (*p == '\\' && p[1]) p++;
            vals[pairs][o++] = *p++;
        }
        vals[pairs][o] = 0;
        if (*p != '"' || !theme_value_valid(THEME_KEYS[i], vals[pairs])) {
            free(buf);
            return hl_fail(db, HL_ERR_VALIDATION, "invalid theme value");
        }
        snprintf(keys[pairs], sizeof keys[pairs], "%s", THEME_KEYS[i]);
        pairs++;
    }
    free(buf);
    if (!pairs) return hl_fail(db, HL_ERR_VALIDATION, "theme file has no preferences");
    /* Zoom back-compat: old files carry only ui.scale, new ones may
     * carry only ui.zoom. Sync the pair so a stale mirror in the DB
     * can never override the imported zoom. ui.zoom wins if both
     * are present and differ. */
    {
        int scale_i = -1, zoom_i = -1;
        for (int i = 0; i < pairs; i++) {
            if (!strcmp(keys[i], "ui.scale")) scale_i = i;
            if (!strcmp(keys[i], "ui.zoom")) zoom_i = i;
        }
        if (zoom_i >= 0 && scale_i >= 0)
            snprintf(vals[scale_i], sizeof vals[scale_i], "%s", vals[zoom_i]);
        else if (zoom_i >= 0 && pairs < 32) {
            snprintf(keys[pairs], sizeof keys[pairs], "ui.scale");
            snprintf(vals[pairs], sizeof vals[pairs], "%s", vals[zoom_i]);
            pairs++;
        } else if (scale_i >= 0 && pairs < 32) {
            snprintf(keys[pairs], sizeof keys[pairs], "ui.zoom");
            snprintf(vals[pairs], sizeof vals[pairs], "%s", vals[scale_i]);
            pairs++;
        }
    }
    if (hl_begin(db)) return HL_ERR;
    int rc = HL_OK;
    for (int i = 0; i < pairs && rc == HL_OK; i++)
        rc = hl_set_setting(db, keys[i], vals[i]);
    if (rc) { hl_rollback(db); return rc; }
    return hl_commit(db);
}

/* --- local auth (PBKDF2-HMAC-SHA256, OpenSSL) --- */
#ifdef HELIUM_HAVE_OPENSSL
static void to_hex(const unsigned char *in, size_t n, char *out) {
    static const char *H = "0123456789abcdef";
    for (size_t i = 0; i < n; i++) {
        out[i * 2] = H[in[i] >> 4];
        out[i * 2 + 1] = H[in[i] & 15];
    }
    out[n * 2] = 0;
}
static int from_hex(const char *in, unsigned char *out, size_t cap) {
    size_t n = strlen(in);
    if (n % 2 || n / 2 > cap) return -1;
    for (size_t i = 0; i < n / 2; i++) {
        unsigned v;
        if (sscanf(in + i * 2, "%2x", &v) != 1) return -1;
        out[i] = (unsigned char)v;
    }
    return (int)(n / 2);
}
int hl_set_user_password(hl_db *db, const char *username, const char *password) {
    if (!username || !*username || !password || strlen(password) < 4)
        return hl_fail(db, HL_ERR_VALIDATION, "username and a 4+ character password required");
    unsigned char salt[16], hash[32];
    if (RAND_bytes(salt, sizeof salt) != 1)
        return hl_fail(db, HL_ERR, "random source unavailable");
    if (PKCS5_PBKDF2_HMAC(password, -1, salt, (int)sizeof salt, 210000,
                          EVP_sha256(), (int)sizeof hash, hash) != 1)
        return hl_fail(db, HL_ERR, "password hashing failed");
    char salt_hex[33], hash_hex[65];
    to_hex(salt, sizeof salt, salt_hex);
    to_hex(hash, sizeof hash, hash_hex);
    sqlite3_stmt *st = hl_prep(db,
        "INSERT INTO users(username,role,password_hash,password_salt) "
        "VALUES(?1,'owner',?2,?3) ON CONFLICT(username) DO UPDATE SET "
        "password_hash=excluded.password_hash,password_salt=excluded.password_salt");
    if (!st) return HL_ERR;
    sqlite3_bind_text(st, 1, username, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 2, hash_hex, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 3, salt_hex, -1, SQLITE_TRANSIENT);
    return hl_step_done(db, st);
}
int hl_verify_user_password(hl_db *db, const char *username, const char *password) {
    sqlite3_stmt *st = hl_prep(db,
        "SELECT password_hash,password_salt FROM users WHERE username=?1 AND active=1");
    if (!st) return HL_ERR;
    sqlite3_bind_text(st, 1, username ? username : "", -1, SQLITE_TRANSIENT);
    char hash_hex[128] = "", salt_hex[128] = "";
    int found = 0;
    if (sqlite3_step(st) == SQLITE_ROW) {
        found = 1;
        copy_text(hash_hex, sizeof hash_hex, st, 0);
        copy_text(salt_hex, sizeof salt_hex, st, 1);
    }
    sqlite3_finalize(st);
    if (!found) return hl_fail(db, HL_ERR_NOT_FOUND, "user not found");
    if (!hash_hex[0]) return HL_OK; /* no password set yet */
    unsigned char salt[32], want[32], got[32];
    int salt_len = from_hex(salt_hex, salt, sizeof salt);
    int want_len = from_hex(hash_hex, want, sizeof want);
    if (salt_len <= 0 || want_len != 32)
        return hl_fail(db, HL_ERR, "stored credential is corrupt");
    if (PKCS5_PBKDF2_HMAC(password ? password : "", -1, salt, salt_len, 210000,
                          EVP_sha256(), 32, got) != 1)
        return HL_ERR;
    unsigned diff = 0;
    for (int i = 0; i < 32; i++) diff |= (unsigned)(got[i] ^ want[i]);
    if (diff) return hl_fail(db, HL_ERR_VALIDATION, "wrong password");
    return HL_OK;
}
#else
int hl_set_user_password(hl_db *db, const char *username, const char *password) {
    (void)username; (void)password;
    return hl_fail(db, HL_ERR, "password hashing not built (OpenSSL not found)");
}
int hl_verify_user_password(hl_db *db, const char *username, const char *password) {
    (void)username; (void)password;
    return hl_fail(db, HL_ERR, "password hashing not built (OpenSSL not found)");
}
#endif
int hl_user_has_password(hl_db *db, const char *username) {
    sqlite3_stmt *st = hl_prep(db,
        "SELECT LENGTH(password_hash) FROM users WHERE username=?1");
    if (!st) return 0;
    sqlite3_bind_text(st, 1, username ? username : "", -1, SQLITE_TRANSIENT);
    int has = 0;
    if (sqlite3_step(st) == SQLITE_ROW) has = sqlite3_column_int64(st, 0) > 0;
    sqlite3_finalize(st);
    return has;
}
int hl_user_role(hl_db *db, const char *username, char *out, size_t cap) {
    sqlite3_stmt *st = hl_prep(db, "SELECT role FROM users WHERE username=?1");
    if (!st) return HL_ERR;
    sqlite3_bind_text(st, 1, username ? username : "", -1, SQLITE_TRANSIENT);
    int rc = HL_ERR_NOT_FOUND;
    if (sqlite3_step(st) == SQLITE_ROW) { copy_text(out, cap, st, 0); rc = HL_OK; }
    sqlite3_finalize(st);
    return rc;
}

/* --- UI Action Contract v2 typed lookups / scoped tables --- */
int hl_find_cheque_by_number(hl_db *db, const char *number, int64_t *out) {
    return find_by_text(db, "SELECT id FROM cheques WHERE number=?1 ORDER BY id DESC LIMIT 1", number, out);
}
int hl_find_cash_by_name(hl_db *db, const char *name, int64_t *out) {
    return find_by_text(db, "SELECT id FROM cash_accounts WHERE name=?1", name, out);
}
int hl_find_warehouse_by_code(hl_db *db, const char *code, int64_t *out) {
    return find_by_text(db, "SELECT id FROM warehouses WHERE code=?1", code, out);
}
int hl_find_account_by_code(hl_db *db, const char *code, int64_t *out) {
    return find_by_text(db, "SELECT id FROM accounts WHERE code=?1", code, out);
}
int hl_find_product_by_name(hl_db *db, const char *name, int64_t *out) {
    return find_by_text(db, "SELECT id FROM products WHERE name=?1 ORDER BY id LIMIT 1", name, out);
}
int hl_create_account(hl_db *db, const char *code, const char *name,
                      const char *grp, const char *nature, int64_t *out_id) {
    if (!code || !*code || !name || !*name)
        return hl_fail(db, HL_ERR_VALIDATION, "account code and name required");
    sqlite3_stmt *st = hl_prep(db,
        "INSERT INTO accounts(code,name,grp,nature) VALUES(?1,?2,?3,?4)");
    if (!st) return HL_ERR;
    sqlite3_bind_text(st, 1, code, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 2, name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 3, grp && *grp ? grp : "دارایی", -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 4, nature && *nature ? nature : "بدهکار", -1, SQLITE_TRANSIENT);
    int rc = hl_step_done(db, st);
    if (rc == HL_OK && out_id) *out_id = sqlite3_last_insert_rowid(db->sq);
    return rc;
}
int hl_create_user(hl_db *db, const char *username, const char *role, int64_t *out_id) {
    if (!username || !*username)
        return hl_fail(db, HL_ERR_VALIDATION, "username required");
    sqlite3_stmt *st = hl_prep(db,
        "INSERT INTO users(username,role,active) VALUES(?1,?2,1)");
    if (!st) return HL_ERR;
    sqlite3_bind_text(st, 1, username, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 2, role && *role ? role : "viewer", -1, SQLITE_TRANSIENT);
    int rc = hl_step_done(db, st);
    if (rc == HL_OK && out_id) *out_id = sqlite3_last_insert_rowid(db->sq);
    return rc;
}
/* Contact-scoped document tabs: tab 1=invoices(sale/purchase/quote),
 * 2=payments, 3=returns. Never falls back to global lists. */
int hl_contact_documents_table(hl_db *db, int64_t contact_id, int tab, hl_table *out) {
    const char *kinds = tab == 2 ? "6" : tab == 3 ? "3,4" : "1,2,5";
    char sql[640];
    snprintf(sql, sizeof sql,
        "SELECT d.number,d.date,CASE d.kind WHEN 1 THEN 'فروش' WHEN 2 THEN 'خرید' "
        "WHEN 3 THEN 'مرجوعی فروش' WHEN 4 THEN 'مرجوعی خرید' WHEN 5 THEN 'پیش‌فاکتور' "
        "WHEN 6 THEN 'دریافت/پرداخت' ELSE 'سند' END,d.total,"
        "CASE d.status WHEN 'posted' THEN 'قطعی' WHEN 'draft' THEN 'پیش‌نویس' ELSE 'باطل' END "
        "FROM documents d WHERE d.contact_id=?1 AND d.kind IN (%s) ORDER BY d.id DESC", kinds);
    return table_from(db, sql, contact_id, "sjsms", out);
}
/* Read-only journal detail lines by journal entry id. */
int hl_journal_lines_table(hl_db *db, int64_t journal_id, hl_table *out) {
    return table_from(db,
        "SELECT a.code,a.name,l.debit,l.credit,COALESCE(c.name,'—'),COALESCE(ca.name,'—') "
        "FROM journal_lines l JOIN accounts a ON a.id=l.account_id "
        "LEFT JOIN contacts c ON c.id=l.contact_id "
        "LEFT JOIN cash_accounts ca ON ca.id=l.cash_account_id "
        "WHERE l.journal_id=?1 ORDER BY l.id", journal_id, "ssmmss", out);
}
int hl_find_journal_by_number(hl_db *db, const char *number, int64_t *out) {
    if (number && number[0] == 'J' && number[1] == '-') {
        *out = atoll(number + 2);
        return *out > 0 ? HL_OK : hl_fail(db, HL_ERR_NOT_FOUND, "record not found");
    }
    return find_by_text(db,
        "SELECT j.id FROM journal_entries j JOIN documents d ON d.id=j.document_id "
        "WHERE d.number=?1 ORDER BY j.id DESC LIMIT 1", number, out);
}
/* Kardex scoped to one product (0 = all products). */
int hl_stock_ledger_table(hl_db *db, int64_t product_id, hl_table *out) {
    return table_from(db,
        "SELECT m.date,COALESCE(d.number,m.kind),"
        "CASE WHEN m.qty_delta_milli>0 THEN m.qty_delta_milli ELSE 0 END,"
        "CASE WHEN m.qty_delta_milli<0 THEN -m.qty_delta_milli ELSE 0 END,"
        "SUM(m.qty_delta_milli) OVER (ORDER BY m.id),"
        "CASE WHEN m.qty_delta_milli<>0 THEN ABS(m.value_delta)*1000/ABS(m.qty_delta_milli) ELSE 0 END "
        "FROM stock_movements m LEFT JOIN documents d ON d.id=m.document_id "
        "WHERE (?1=0 OR m.product_id=?1) ORDER BY m.id", product_id, "jsqqqm", out);
}
