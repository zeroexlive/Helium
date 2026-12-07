/* Functional-spec services: normalized global search, picker lists,
 * document actions, notifications, visual-preference theme JSON and
 * local password auth. All business data comes from SQLite; the only
 * literals here are labels/keys, never business rows. */
#include "internal.h"
#include <ctype.h>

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
            else if (f == 'p') hl_format_percent_bps(buf, sizeof buf, sqlite3_column_int(st, c));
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
        "SELECT p.name,l.qty_milli,l.unit_price,l.discount_bps,"
        "l.discount_amount,l.line_total "
        "FROM document_lines l JOIN products p ON p.id=l.product_id "
        "WHERE l.document_id=?1 ORDER BY l.id", document_id, "sqmpmm", out);
}
int hl_document_info_get(hl_db *db, int64_t document_id, hl_document_info *o) {
    memset(o, 0, sizeof *o);
    sqlite3_stmt *st = hl_prep(db,
        "SELECT d.id,d.kind,d.number,d.status,d.date,COALESCE(d.due_date,''),"
        "COALESCE(c.name,'—'),COALESCE(w.name,'—'),COALESCE(d.contact_id,0),"
        "COALESCE(d.warehouse_id,0),COALESCE(d.original_document_id,0),"
        "d.total,d.discount,"
        "COALESCE((SELECT SUM(discount_amount) FROM document_lines "
        "WHERE document_id=d.id),0),d.discount_bps,d.tax,"
        "COALESCE((SELECT SUM(amount) FROM payment_allocations WHERE document_id=d.id),0)"
        "+d.immediate_paid_amount,d.immediate_paid_amount,"
        "COALESCE(d.created_by_user_id,0),COALESCE(d.assigned_user_id,0),"
        "COALESCE(NULLIF(cu.display_name,''),cu.username,'نامشخص'),"
        "COALESCE(NULLIF(au.display_name,''),au.username,'بدون مسئول'),"
        "d.created_at,d.created_at_jalali,"
        "d.note FROM documents d LEFT JOIN contacts c ON c.id=d.contact_id "
        "LEFT JOIN warehouses w ON w.id=d.warehouse_id "
        "LEFT JOIN users cu ON cu.id=d.created_by_user_id "
        "LEFT JOIN users au ON au.id=d.assigned_user_id WHERE d.id=?1");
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
        o->item_discount = sqlite3_column_int64(st, 13);
        o->discount_bps = sqlite3_column_int(st, 14);
        o->tax = sqlite3_column_int64(st, 15);
        o->paid = sqlite3_column_int64(st, 16);
        o->immediate_paid = sqlite3_column_int64(st, 17);
        o->created_by_user_id = sqlite3_column_int64(st, 18);
        o->assigned_user_id = sqlite3_column_int64(st, 19);
        copy_text(o->created_by, sizeof o->created_by, st, 20);
        copy_text(o->assigned_to, sizeof o->assigned_to, st, 21);
        copy_text(o->created_at, sizeof o->created_at, st, 22);
        copy_text(o->created_at_jalali, sizeof o->created_at_jalali, st, 23);
        copy_text(o->note, sizeof o->note, st, 24);
        o->remaining = o->total - o->paid;
        rc = HL_OK;
    }
    sqlite3_finalize(st);
    if (rc != HL_OK) hl_fail(db, rc, "document not found");
    return rc;
}
int hl_document_line_discount_bps(hl_db *db, int64_t document_id,
                                  int64_t product_id, int *out_bps) {
    sqlite3_stmt *st = hl_prep(db,
        "SELECT discount_bps FROM document_lines "
        "WHERE document_id=?1 AND product_id=?2 ORDER BY id LIMIT 1");
    if (!st) return HL_ERR;
    sqlite3_bind_int64(st, 1, document_id);
    sqlite3_bind_int64(st, 2, product_id);
    int rc = HL_ERR_NOT_FOUND;
    if (sqlite3_step(st) == SQLITE_ROW) {
        if (out_bps) *out_bps = sqlite3_column_int(st, 0);
        rc = HL_OK;
    }
    sqlite3_finalize(st);
    if (rc != HL_OK) hl_fail(db, rc, "product not on original document");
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
        "SELECT product_id,qty_milli,unit_price,discount_bps "
        "FROM document_lines "
        "WHERE document_id=?1 ORDER BY id");
    if (!st) return HL_ERR;
    sqlite3_bind_int64(st, 1, document_id);
    while (sqlite3_step(st) == SQLITE_ROW && n < 64) {
        lines[n].product_id = sqlite3_column_int64(st, 0);
        lines[n].qty_milli = sqlite3_column_int64(st, 1);
        lines[n].unit_price = sqlite3_column_int64(st, 2);
        lines[n].discount_bps = sqlite3_column_int(st, 3);
        n++;
    }
    sqlite3_finalize(st);
    if (!n) return hl_fail(db, HL_ERR_VALIDATION, "document has no lines");
    int kind = info.kind == HL_DOC_RETURN_SALE ? HL_DOC_SALE :
               info.kind == HL_DOC_RETURN_PURCHASE ? HL_DOC_PURCHASE : info.kind;
    hl_invoice inv = {.kind = kind, .contact_id = info.contact_id,
        .warehouse_id = info.warehouse_id, .date = info.date,
        .due_date = info.due_date[0] ? info.due_date : NULL,
        .discount_bps = info.discount_bps,
        .assigned_user_id = info.assigned_user_id, .note = info.note,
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
        /* memmove: source and destination are rows of the same array,
         * so snprintf's restrict contract does not hold here. */
        if (zoom_i >= 0 && scale_i >= 0)
            memmove(vals[scale_i], vals[zoom_i], sizeof vals[0]);
        else if (zoom_i >= 0 && pairs < 32) {
            snprintf(keys[pairs], sizeof keys[pairs], "ui.scale");
            memmove(vals[pairs], vals[zoom_i], sizeof vals[0]);
            pairs++;
        } else if (scale_i >= 0 && pairs < 32) {
            snprintf(keys[pairs], sizeof keys[pairs], "ui.zoom");
            memmove(vals[pairs], vals[scale_i], sizeof vals[0]);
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

/* Local auth lives in auth.c (Argon2id/libsodium, PBKDF2 fallback). */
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
    if (role && *role && strcmp(role, "owner") && strcmp(role, "accountant") &&
        strcmp(role, "viewer"))
        return hl_fail(db, HL_ERR_VALIDATION,
                       "role must be owner, accountant or viewer");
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

/* --- User profiles --------------------------------------------------- */
int hl_list_assignable_users(hl_db *db, hl_named *out, int cap, int *count) {
    return list_named(db,
        "SELECT id,COALESCE(NULLIF(display_name,''),username),"
        "username||' · '||CASE role WHEN 'owner' THEN 'مالک' "
        "WHEN 'accountant' THEN 'حسابدار' ELSE 'مشاهده‌گر' END,0,"
        "CASE WHEN LENGTH(password_hash)>0 THEN 1 ELSE 0 END "
        "FROM users WHERE active=1 ORDER BY id", out, cap, count);
}
static int profile_authorize(hl_db *db, int64_t user_id) {
    if (user_id > 0 &&
        !hl_scalar_i64(db, "SELECT COUNT(*) FROM users WHERE id=?1",
                       user_id, NULL))
        return hl_fail(db, HL_ERR_NOT_FOUND, "user not found");
    char role[32] = "";
    int64_t current = hl_current_user(db, NULL, 0, role, sizeof role);
    if (current && (!strcmp(role, "owner") || current == user_id))
        return HL_OK;
    return hl_fail(db, HL_ERR_PERMISSION, "permission denied");
}
static int64_t profile_scalar(hl_db *db, const char *sql, int64_t user_id) {
    sqlite3_stmt *st = hl_prep(db, sql);
    int64_t v = 0;
    if (!st) return 0;
    sqlite3_bind_int64(st, 1, user_id);
    if (sqlite3_step(st) == SQLITE_ROW) v = sqlite3_column_int64(st, 0);
    sqlite3_finalize(st);
    return v;
}
/* Assigned-to-target predicate for alias columns: ?1 = user id,
 * 0 means the unassigned (NULL) bucket. */
#define ASSIGNED_IS(col) "((?1>0 AND " col "=?1) OR (?1=0 AND " col " IS NULL))"
static int fill_profile(hl_db *db, int64_t user_id, hl_user_profile *out) {
    memset(out, 0, sizeof *out);
    out->id = user_id;
    if (user_id > 0) {
        sqlite3_stmt *st = hl_prep(db,
            "SELECT username,COALESCE(NULLIF(display_name,''),username),"
            "role,active,LENGTH(password_hash)>0 FROM users WHERE id=?1");
        if (!st) return HL_ERR;
        sqlite3_bind_int64(st, 1, user_id);
        int found = sqlite3_step(st) == SQLITE_ROW;
        if (found) {
            copy_text(out->username, sizeof out->username, st, 0);
            copy_text(out->display_name, sizeof out->display_name, st, 1);
            copy_text(out->role, sizeof out->role, st, 2);
            out->active = sqlite3_column_int(st, 3);
            out->protected_account = sqlite3_column_int(st, 4);
        }
        sqlite3_finalize(st);
        if (!found) return hl_fail(db, HL_ERR_NOT_FOUND, "user not found");
    } else {
        snprintf(out->username, sizeof out->username, "unassigned");
        snprintf(out->display_name, sizeof out->display_name,
                 "بدون مسئول / نامشخص");
        out->active = 1;
    }
    out->invoice_count = (int)profile_scalar(db,
        "SELECT COUNT(*) FROM documents WHERE kind IN (1,2,5) "
        "AND status<>'void' AND " ASSIGNED_IS("assigned_user_id"), user_id);
    out->invoice_total = profile_scalar(db,
        "SELECT COALESCE(SUM(total),0) FROM documents WHERE kind IN (1,2) "
        "AND status='posted' AND " ASSIGNED_IS("assigned_user_id"), user_id);
    out->return_count = (int)profile_scalar(db,
        "SELECT COUNT(*) FROM documents WHERE kind IN (3,4) "
        "AND status<>'void' AND " ASSIGNED_IS("assigned_user_id"), user_id);
    out->receipt_count = (int)profile_scalar(db,
        "SELECT (SELECT COUNT(*) FROM payments WHERE is_receipt=1 AND "
        ASSIGNED_IS("assigned_user_id") ") + "
        "(SELECT COUNT(*) FROM documents WHERE immediate_paid_amount>0 "
        "AND kind IN (1,4) AND status='posted' AND "
        ASSIGNED_IS("assigned_user_id") ")", user_id);
    out->payment_count = (int)profile_scalar(db,
        "SELECT (SELECT COUNT(*) FROM payments WHERE is_receipt=0 AND "
        ASSIGNED_IS("assigned_user_id") ") + "
        "(SELECT COUNT(*) FROM documents WHERE immediate_paid_amount>0 "
        "AND kind IN (2,3) AND status='posted' AND "
        ASSIGNED_IS("assigned_user_id") ")", user_id);
    out->receipt_total = profile_scalar(db,
        "SELECT (SELECT COALESCE(SUM(amount),0) FROM payments "
        "WHERE is_receipt=1 AND " ASSIGNED_IS("assigned_user_id") ") + "
        "(SELECT COALESCE(SUM(immediate_paid_amount),0) FROM documents "
        "WHERE kind IN (1,4) AND status='posted' AND "
        ASSIGNED_IS("assigned_user_id") ")", user_id);
    out->payment_total = profile_scalar(db,
        "SELECT (SELECT COALESCE(SUM(amount),0) FROM payments "
        "WHERE is_receipt=0 AND " ASSIGNED_IS("assigned_user_id") ") + "
        "(SELECT COALESCE(SUM(immediate_paid_amount),0) FROM documents "
        "WHERE kind IN (2,3) AND status='posted' AND "
        ASSIGNED_IS("assigned_user_id") ")", user_id);
    out->standalone_count = (int)profile_scalar(db,
        "SELECT COUNT(*) FROM payments p WHERE " ASSIGNED_IS("p.assigned_user_id")
        " AND NOT EXISTS(SELECT 1 FROM payment_allocations a "
        "WHERE a.payment_id=p.id)", user_id);
    out->open_amount = profile_scalar(db,
        "SELECT COALESCE(SUM(MAX(total-immediate_paid_amount-COALESCE("
        "(SELECT SUM(amount) FROM payment_allocations "
        "WHERE document_id=documents.id),0),0)),0) FROM documents "
        "WHERE kind IN (1,2) AND status='posted' AND "
        ASSIGNED_IS("assigned_user_id"), user_id);
    return HL_OK;
}
int hl_user_profile_get(hl_db *db, int64_t user_id, hl_user_profile *out) {
    if (!out) return hl_fail(db, HL_ERR_VALIDATION, "profile out required");
    int rc = profile_authorize(db, user_id);
    if (rc) return rc;
    return fill_profile(db, user_id, out);
}
int hl_list_user_profiles(hl_db *db, hl_user_profile *out, int cap,
                          int *count) {
    if (count) *count = 0;
    char role[32] = "";
    int64_t current = hl_current_user(db, NULL, 0, role, sizeof role);
    if (!current)
        return hl_fail(db, HL_ERR_PERMISSION, "permission denied");
    int n = 0;
    if (strcmp(role, "owner")) {
        if (cap > 0 && fill_profile(db, current, &out[0]) == HL_OK) n = 1;
        if (count) *count = n;
        return HL_OK;
    }
    sqlite3_stmt *st = hl_prep(db, "SELECT id FROM users ORDER BY id");
    if (!st) return HL_ERR;
    int64_t ids[256]; int nids = 0;
    while (sqlite3_step(st) == SQLITE_ROW && nids < 256)
        ids[nids++] = sqlite3_column_int64(st, 0);
    sqlite3_finalize(st);
    for (int i = 0; i < nids && n < cap; i++)
        if (fill_profile(db, ids[i], &out[n]) == HL_OK) n++;
    int64_t unassigned = profile_scalar(db,
        "SELECT (SELECT COUNT(*) FROM documents WHERE assigned_user_id IS NULL)"
        "+(SELECT COUNT(*) FROM payments WHERE assigned_user_id IS NULL)", 0);
    if (unassigned > 0 && n < cap &&
        fill_profile(db, 0, &out[n]) == HL_OK) n++;
    if (count) *count = n;
    return HL_OK;
}

typedef struct {
    hl_profile_event ev;
    char group_created[32];
    int64_t group_id;
    int seq;        /* 0 invoice, 1 related, 2 standalone */
    int descending;
} ProfileRow;
static int profile_row_cmp(const void *pa, const void *pb) {
    const ProfileRow *a = pa, *b = pb;
    int desc = a->descending ? -1 : 1;
    int a_stand = a->seq == 2, b_stand = b->seq == 2;
    if (a_stand != b_stand) return desc * (a_stand ? 1 : -1);
    int c = strcmp(a->group_created, b->group_created);
    if (c) return desc * c;
    if (a->group_id != b->group_id)
        return desc * (a->group_id < b->group_id ? -1 : 1);
    if (a->seq != b->seq) return a->seq < b->seq ? -1 : 1;
    c = strcmp(a->ev.created_at, b->ev.created_at);
    if (c) return desc * c;
    if (a->ev.document_id != b->ev.document_id)
        return desc * (a->ev.document_id < b->ev.document_id ? -1 : 1);
    return a->ev.type - b->ev.type;
}
typedef struct { ProfileRow *rows; size_t n, cap; int descending; } RowBag;
static int bag_push(RowBag *bag, const ProfileRow *row) {
    if (bag->n == bag->cap) {
        size_t ncap = bag->cap ? bag->cap * 2 : 64;
        ProfileRow *grown = realloc(bag->rows, ncap * sizeof *grown);
        if (!grown) return HL_ERR;
        bag->rows = grown; bag->cap = ncap;
    }
    bag->rows[bag->n] = *row;
    bag->rows[bag->n].descending = bag->descending;
    bag->n++;
    return HL_OK;
}
/* Shared event columns:
 * 0 doc_id 1 related_id 2 kind 3 is_receipt 4 number 5 contact
 * 6 cash 7 status 8 creator_id 9 assigned_id 10 creator 11 assigned
 * 12 total 13 amount 14 remaining 15 created_at 16 jalali
 * 17 group_created 18 group_id */
static int collect_events(hl_db *db, const char *sql, int64_t user_id,
                          int type, int seq, RowBag *bag) {
    sqlite3_stmt *st = hl_prep(db, sql);
    if (!st) return HL_ERR;
    sqlite3_bind_int64(st, 1, user_id);
    int rc = HL_OK;
    while (sqlite3_step(st) == SQLITE_ROW) {
        ProfileRow row;
        memset(&row, 0, sizeof row);
        row.seq = seq;
        row.ev.type = type;
        row.ev.document_id = sqlite3_column_int64(st, 0);
        row.ev.related_document_id = sqlite3_column_int64(st, 1);
        row.ev.kind = sqlite3_column_int(st, 2);
        row.ev.is_receipt = sqlite3_column_int(st, 3);
        copy_text(row.ev.number, sizeof row.ev.number, st, 4);
        copy_text(row.ev.contact, sizeof row.ev.contact, st, 5);
        copy_text(row.ev.cash_account, sizeof row.ev.cash_account, st, 6);
        copy_text(row.ev.status, sizeof row.ev.status, st, 7);
        row.ev.created_by_user_id = sqlite3_column_int64(st, 8);
        row.ev.assigned_user_id = sqlite3_column_int64(st, 9);
        copy_text(row.ev.created_by, sizeof row.ev.created_by, st, 10);
        copy_text(row.ev.assigned_to, sizeof row.ev.assigned_to, st, 11);
        row.ev.total = sqlite3_column_int64(st, 12);
        row.ev.amount = sqlite3_column_int64(st, 13);
        row.ev.remaining = sqlite3_column_int64(st, 14);
        copy_text(row.ev.created_at, sizeof row.ev.created_at, st, 15);
        copy_text(row.ev.created_at_jalali,
                  sizeof row.ev.created_at_jalali, st, 16);
        copy_text(row.group_created, sizeof row.group_created, st, 17);
        row.group_id = sqlite3_column_int64(st, 18);
        rc = bag_push(bag, &row);
        if (rc) break;
    }
    sqlite3_finalize(st);
    return rc;
}
#define USER_NAMES(alias) \
    "COALESCE(NULLIF(" alias "u.display_name,'')," alias "u.username,'نامشخص')," \
    "COALESCE(NULLIF(" alias "a.display_name,'')," alias "a.username,'بدون مسئول'),"
int hl_user_profile_timeline(hl_db *db, int64_t user_id, int filter,
                             int descending, hl_profile_event *out, int cap,
                             int *count) {
    if (count) *count = 0;
    if (filter < HL_PROFILE_ALL || filter > HL_PROFILE_RECEIPTS)
        return hl_fail(db, HL_ERR_VALIDATION, "invalid profile filter");
    int rc = profile_authorize(db, user_id);
    if (rc) return rc;
    RowBag bag = {0};
    bag.descending = descending ? 1 : 0;
    /* Invoice groups: assigned to the profile, or carrying a related
     * payment/return assigned to the profile. */
    rc = collect_events(db,
        "SELECT d.id,d.id,d.kind,0,d.number,COALESCE(c.name,'—'),'',d.status,"
        "COALESCE(d.created_by_user_id,0),COALESCE(d.assigned_user_id,0),"
        USER_NAMES("c")
        "d.total,d.total,"
        "d.total-d.immediate_paid_amount-COALESCE((SELECT SUM(amount) "
        "FROM payment_allocations WHERE document_id=d.id),0),"
        "d.created_at,d.created_at_jalali,d.created_at,d.id "
        "FROM documents d LEFT JOIN contacts c ON c.id=d.contact_id "
        "LEFT JOIN users cu ON cu.id=d.created_by_user_id "
        "LEFT JOIN users ca ON ca.id=d.assigned_user_id "
        "WHERE d.kind IN (1,2,5) AND ("
        ASSIGNED_IS("d.assigned_user_id")
        " OR EXISTS(SELECT 1 FROM payment_allocations a "
        "   JOIN payments p ON p.id=a.payment_id WHERE a.document_id=d.id AND "
        ASSIGNED_IS("p.assigned_user_id") ")"
        " OR EXISTS(SELECT 1 FROM documents r WHERE r.original_document_id=d.id "
        "   AND r.kind IN (3,4) AND " ASSIGNED_IS("r.assigned_user_id") "))",
        user_id, HL_PROFILE_EVENT_INVOICE, 0, &bag);
    if (!rc) rc = collect_events(db,
        "SELECT pd.id,d.id,6,p.is_receipt,pd.number,COALESCE(c.name,'—'),"
        "COALESCE(ca2.name,'—'),pd.status,"
        "COALESCE(p.created_by_user_id,0),COALESCE(p.assigned_user_id,0),"
        "COALESCE(NULLIF(cu.display_name,''),cu.username,'نامشخص'),"
        "COALESCE(NULLIF(au.display_name,''),au.username,'بدون مسئول'),"
        "p.amount,a.amount,0,p.created_at,p.created_at_jalali,"
        "d.created_at,d.id "
        "FROM payment_allocations a "
        "JOIN payments p ON p.id=a.payment_id "
        "JOIN documents pd ON pd.id=p.document_id "
        "JOIN documents d ON d.id=a.document_id "
        "LEFT JOIN contacts c ON c.id=p.contact_id "
        "LEFT JOIN cash_accounts ca2 ON ca2.id=p.cash_account_id "
        "LEFT JOIN users cu ON cu.id=p.created_by_user_id "
        "LEFT JOIN users au ON au.id=p.assigned_user_id "
        "WHERE (" ASSIGNED_IS("d.assigned_user_id") " OR "
        ASSIGNED_IS("p.assigned_user_id") ")",
        user_id, HL_PROFILE_EVENT_PAYMENT, 1, &bag);
    if (!rc) rc = collect_events(db,
        "SELECT d.id,d.id,d.kind,"
        "CASE WHEN d.kind IN (1,4) THEN 1 ELSE 0 END,"
        "d.number,COALESCE(c.name,'—'),COALESCE(ca2.name,'—'),d.status,"
        "COALESCE(d.created_by_user_id,0),COALESCE(d.assigned_user_id,0),"
        "COALESCE(NULLIF(cu.display_name,''),cu.username,'نامشخص'),"
        "COALESCE(NULLIF(au.display_name,''),au.username,'بدون مسئول'),"
        "d.total,d.immediate_paid_amount,0,"
        "d.created_at,d.created_at_jalali,d.created_at,d.id "
        "FROM documents d LEFT JOIN contacts c ON c.id=d.contact_id "
        "LEFT JOIN cash_accounts ca2 ON ca2.id=d.immediate_cash_account_id "
        "LEFT JOIN users cu ON cu.id=d.created_by_user_id "
        "LEFT JOIN users au ON au.id=d.assigned_user_id "
        "WHERE d.immediate_paid_amount>0 AND d.status='posted' AND "
        ASSIGNED_IS("d.assigned_user_id"),
        user_id, HL_PROFILE_EVENT_IMMEDIATE, 1, &bag);
    if (!rc) rc = collect_events(db,
        "SELECT r.id,d.id,r.kind,0,r.number,COALESCE(c.name,'—'),'',r.status,"
        "COALESCE(r.created_by_user_id,0),COALESCE(r.assigned_user_id,0),"
        "COALESCE(NULLIF(cu.display_name,''),cu.username,'نامشخص'),"
        "COALESCE(NULLIF(au.display_name,''),au.username,'بدون مسئول'),"
        "r.total,r.total,0,r.created_at,r.created_at_jalali,"
        "d.created_at,d.id "
        "FROM documents r JOIN documents d ON d.id=r.original_document_id "
        "LEFT JOIN contacts c ON c.id=r.contact_id "
        "LEFT JOIN users cu ON cu.id=r.created_by_user_id "
        "LEFT JOIN users au ON au.id=r.assigned_user_id "
        "WHERE r.kind IN (3,4) AND (" ASSIGNED_IS("d.assigned_user_id")
        " OR " ASSIGNED_IS("r.assigned_user_id") ")",
        user_id, HL_PROFILE_EVENT_RETURN, 1, &bag);
    if (!rc) rc = collect_events(db,
        "SELECT pd.id,0,6,p.is_receipt,pd.number,COALESCE(c.name,'—'),"
        "COALESCE(ca2.name,'—'),pd.status,"
        "COALESCE(p.created_by_user_id,0),COALESCE(p.assigned_user_id,0),"
        "COALESCE(NULLIF(cu.display_name,''),cu.username,'نامشخص'),"
        "COALESCE(NULLIF(au.display_name,''),au.username,'بدون مسئول'),"
        "p.amount,p.amount,0,p.created_at,p.created_at_jalali,"
        "p.created_at,pd.id "
        "FROM payments p JOIN documents pd ON pd.id=p.document_id "
        "LEFT JOIN contacts c ON c.id=p.contact_id "
        "LEFT JOIN cash_accounts ca2 ON ca2.id=p.cash_account_id "
        "LEFT JOIN users cu ON cu.id=p.created_by_user_id "
        "LEFT JOIN users au ON au.id=p.assigned_user_id "
        "WHERE " ASSIGNED_IS("p.assigned_user_id")
        " AND NOT EXISTS(SELECT 1 FROM payment_allocations a "
        "WHERE a.payment_id=p.id)",
        user_id, HL_PROFILE_EVENT_PAYMENT, 2, &bag);
    if (rc) { free(bag.rows); return rc; }
    if (bag.n > 1) qsort(bag.rows, bag.n, sizeof *bag.rows, profile_row_cmp);
    int n = 0;
    for (size_t i = 0; i < bag.n && n < cap; i++) {
        int type = bag.rows[i].ev.type;
        if (filter == HL_PROFILE_INVOICES &&
            type != HL_PROFILE_EVENT_INVOICE &&
            type != HL_PROFILE_EVENT_RETURN) continue;
        if (filter == HL_PROFILE_RECEIPTS &&
            type != HL_PROFILE_EVENT_PAYMENT &&
            type != HL_PROFILE_EVENT_IMMEDIATE) continue;
        if (out) out[n] = bag.rows[i].ev;
        n++;
    }
    free(bag.rows);
    if (count) *count = n;
    return HL_OK;
}
