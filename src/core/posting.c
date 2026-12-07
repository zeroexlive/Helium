#include "internal.h"
#include "platform.h"

int hl_check_open_period(hl_db *db, const char *date) {
    if (!date) return hl_fail(db, HL_ERR_VALIDATION, "date required");
    sqlite3_stmt *st = hl_prep(db, "SELECT COUNT(*) FROM fiscal_periods WHERE closed=1 AND ?1 BETWEEN start_date AND end_date");
    if (!st) return HL_ERR;
    sqlite3_bind_text(st, 1, date, -1, SQLITE_TRANSIENT);
    int closed = 0;
    if (sqlite3_step(st) == SQLITE_ROW) closed = sqlite3_column_int(st, 0) > 0;
    sqlite3_finalize(st);
    return closed ? hl_fail(db, HL_ERR_CLOSED_PERIOD, "fiscal period is closed") : HL_OK;
}
int hl_journal_begin(hl_db *db, int64_t doc_id, const char *date, const char *note, int64_t *out_id) {
    char utc[32], jalali[32];
    hl_now_timestamps(utc, sizeof utc, jalali, sizeof jalali);
    sqlite3_stmt *st = hl_prep(db, "INSERT INTO journal_entries(document_id,date,note,created_at,created_at_jalali) VALUES(?1,?2,?3,?4,?5)");
    if (!st) return HL_ERR;
    if (doc_id) sqlite3_bind_int64(st, 1, doc_id); else sqlite3_bind_null(st, 1);
    sqlite3_bind_text(st, 2, date, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 3, note ? note : "", -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 4, utc, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 5, jalali, -1, SQLITE_TRANSIENT);
    int rc = hl_step_done(db, st);
    if (rc == HL_OK) *out_id = sqlite3_last_insert_rowid(db->sq);
    return rc;
}
int hl_journal_line(hl_db *db, int64_t journal_id, const char *code, hl_money debit,
                    hl_money credit, int64_t contact_id, int64_t cash_id) {
    if (debit == 0 && credit == 0) return HL_OK; /* skip zero lines */
    if (debit < 0 || credit < 0) return hl_fail(db, HL_ERR_VALIDATION, "negative journal line");
    int64_t acct = hl_account_id(db, code);
    if (!acct) return hl_fail(db, HL_ERR_NOT_FOUND, "account not found");
    sqlite3_stmt *st = hl_prep(db, "INSERT INTO journal_lines(journal_id,account_id,debit,credit,contact_id,cash_account_id) VALUES(?1,?2,?3,?4,?5,?6)");
    if (!st) return HL_ERR;
    sqlite3_bind_int64(st, 1, journal_id);
    sqlite3_bind_int64(st, 2, acct);
    sqlite3_bind_int64(st, 3, debit);
    sqlite3_bind_int64(st, 4, credit);
    if (contact_id) sqlite3_bind_int64(st, 5, contact_id); else sqlite3_bind_null(st, 5);
    if (cash_id) sqlite3_bind_int64(st, 6, cash_id); else sqlite3_bind_null(st, 6);
    return hl_step_done(db, st);
}
static const char *kind_prefix(int kind) {
    switch (kind) {
    case HL_DOC_SALE: return "F"; case HL_DOC_PURCHASE: return "B";
    case HL_DOC_RETURN_SALE: case HL_DOC_RETURN_PURCHASE: return "R";
    case HL_DOC_QUOTATION: return "Q"; case HL_DOC_PAYMENT: return "P";
    case HL_DOC_EXPENSE: return "E"; case HL_DOC_CHEQUE: return "C";
    default: return "J";
    }
}
int hl_new_document(hl_db *db, int kind, const char *status, int64_t contact_id,
                    int64_t warehouse_id, const char *date, const char *due,
                    hl_money total, hl_money discount, int discount_bps, hl_money tax,
                    int64_t original_id, const char *idem, const char *note,
                    int64_t *out_id, char *number_out, size_t number_cap) {
    if (idem && *idem) {
        sqlite3_stmt *st = hl_prep(db, "SELECT id,number FROM documents WHERE idempotency_key=?1");
        if (st) {
            sqlite3_bind_text(st, 1, idem, -1, SQLITE_TRANSIENT);
            if (sqlite3_step(st) == SQLITE_ROW) {
                *out_id = sqlite3_column_int64(st, 0);
                if (number_out) snprintf(number_out, number_cap, "%s", (const char *)sqlite3_column_text(st, 1));
                sqlite3_finalize(st);
                return HL_OK_DUPLICATE;
            }
            sqlite3_finalize(st);
        }
    }
    hl_exec(db, "INSERT OR IGNORE INTO document_sequences(kind) VALUES(0)");
    sqlite3_stmt *seq = hl_prep(db, "INSERT INTO document_sequences(kind,next_number) VALUES(?1,102) ON CONFLICT(kind) DO UPDATE SET next_number=next_number+1 RETURNING next_number-1");
    if (!seq) return HL_ERR;
    sqlite3_bind_int(seq, 1, kind);
    int64_t num = 101;
    if (sqlite3_step(seq) == SQLITE_ROW) num = sqlite3_column_int64(seq, 0);
    sqlite3_finalize(seq);
    char number[32];
    snprintf(number, sizeof number, "%s-%lld", kind_prefix(kind), (long long)num);
    /* Creator is stamped here from the authenticated session/host
     * connection; assignee defaults to the creator unless the
     * invoice/payment service validated an explicit assignee. */
    int64_t creator = hl_current_user(db, NULL, 0, NULL, 0);
    int64_t assigned = db->pending_assigned_user_id
                           ? db->pending_assigned_user_id : creator;
    char utc[32], jalali[32];
    hl_now_timestamps(utc, sizeof utc, jalali, sizeof jalali);
    sqlite3_stmt *st = hl_prep(db, "INSERT INTO documents(kind,number,status,contact_id,warehouse_id,date,due_date,total,discount,discount_bps,tax,original_document_id,idempotency_key,note,created_at,created_at_jalali,created_by_user_id,assigned_user_id) VALUES(?1,?2,?3,?4,?5,?6,?7,?8,?9,?10,?11,?12,?13,?14,?15,?16,?17,?18)");
    if (!st) return HL_ERR;
    sqlite3_bind_int(st, 1, kind);
    sqlite3_bind_text(st, 2, number, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 3, status, -1, SQLITE_TRANSIENT);
    if (contact_id) sqlite3_bind_int64(st, 4, contact_id); else sqlite3_bind_null(st, 4);
    if (warehouse_id) sqlite3_bind_int64(st, 5, warehouse_id); else sqlite3_bind_null(st, 5);
    sqlite3_bind_text(st, 6, date, -1, SQLITE_TRANSIENT);
    if (due) sqlite3_bind_text(st, 7, due, -1, SQLITE_TRANSIENT); else sqlite3_bind_null(st, 7);
    sqlite3_bind_int64(st, 8, total);
    sqlite3_bind_int64(st, 9, discount);
    sqlite3_bind_int(st, 10, discount_bps);
    sqlite3_bind_int64(st, 11, tax);
    if (original_id) sqlite3_bind_int64(st, 12, original_id); else sqlite3_bind_null(st, 12);
    if (idem && *idem) sqlite3_bind_text(st, 13, idem, -1, SQLITE_TRANSIENT); else sqlite3_bind_null(st, 13);
    sqlite3_bind_text(st, 14, note ? note : "", -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 15, utc, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 16, jalali, -1, SQLITE_TRANSIENT);
    if (creator) sqlite3_bind_int64(st, 17, creator); else sqlite3_bind_null(st, 17);
    if (assigned) sqlite3_bind_int64(st, 18, assigned); else sqlite3_bind_null(st, 18);
    int rc = hl_step_done(db, st);
    if (rc == HL_OK) {
        *out_id = sqlite3_last_insert_rowid(db->sq);
        if (number_out) snprintf(number_out, number_cap, "%s", number);
    }
    return rc;
}
int hl_is_service(hl_db *db, int64_t product_id) {
    return (int)hl_scalar_i64(db, "SELECT is_service FROM products WHERE id=?1", product_id, NULL);
}
static int balance_row(hl_db *db, int64_t product_id, int64_t wh, hl_qty *qty, hl_money *value) {
    sqlite3_stmt *st = hl_prep(db, "SELECT qty_milli,value FROM stock_balances WHERE product_id=?1 AND warehouse_id=?2");
    if (!st) return HL_ERR;
    sqlite3_bind_int64(st, 1, product_id);
    sqlite3_bind_int64(st, 2, wh);
    *qty = 0; *value = 0;
    if (sqlite3_step(st) == SQLITE_ROW) {
        *qty = sqlite3_column_int64(st, 0);
        *value = sqlite3_column_int64(st, 1);
    }
    sqlite3_finalize(st);
    return HL_OK;
}
static int balance_set(hl_db *db, int64_t product_id, int64_t wh, hl_qty qty, hl_money value) {
    sqlite3_stmt *st = hl_prep(db, "INSERT INTO stock_balances(product_id,warehouse_id,qty_milli,value) VALUES(?1,?2,?3,?4) ON CONFLICT(product_id,warehouse_id) DO UPDATE SET qty_milli=excluded.qty_milli,value=excluded.value");
    if (!st) return HL_ERR;
    sqlite3_bind_int64(st, 1, product_id);
    sqlite3_bind_int64(st, 2, wh);
    sqlite3_bind_int64(st, 3, qty);
    sqlite3_bind_int64(st, 4, value);
    return hl_step_done(db, st);
}
int hl_stock_in(hl_db *db, int64_t product_id, int64_t wh, hl_qty qty, hl_money value) {
    hl_qty q; hl_money v;
    int rc = balance_row(db, product_id, wh, &q, &v);
    if (rc) return rc;
    if (hl_add_money(q, qty, &q) || hl_add_money(v, value, &v))
        return hl_fail(db, HL_ERR_OVERFLOW, "stock overflow");
    return balance_set(db, product_id, wh, q, v);
}
int hl_stock_out(hl_db *db, int64_t product_id, int64_t wh, hl_qty qty, hl_money *value_out) {
    hl_qty q; hl_money v;
    int rc = balance_row(db, product_id, wh, &q, &v);
    if (rc) return rc;
    if (qty > q) return hl_fail(db, HL_ERR_NEGATIVE_STOCK, "insufficient stock");
    hl_money out;
    if (qty == q) out = v; /* residual rounding: emptying takes all value */
    else if (hl_plat_mul_div_i64(v, qty, q, &out))
        return hl_fail(db, HL_ERR_OVERFLOW, "cost overflow");
    *value_out = out;
    return balance_set(db, product_id, wh, q - qty, v - out);
}
int hl_stock_move(hl_db *db, int64_t doc_id, int64_t product_id, int64_t wh,
                  hl_qty delta, hl_money value_delta, const char *date, const char *kind) {
    sqlite3_stmt *st = hl_prep(db, "INSERT INTO stock_movements(document_id,product_id,warehouse_id,date,kind,qty_delta_milli,value_delta) VALUES(?1,?2,?3,?4,?5,?6,?7)");
    if (!st) return HL_ERR;
    if (doc_id) sqlite3_bind_int64(st, 1, doc_id); else sqlite3_bind_null(st, 1);
    sqlite3_bind_int64(st, 2, product_id);
    sqlite3_bind_int64(st, 3, wh);
    sqlite3_bind_text(st, 4, date, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 5, kind, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(st, 6, delta);
    sqlite3_bind_int64(st, 7, value_delta);
    return hl_step_done(db, st);
}

/* line_total stored NET of the per-item discount; gross is
 * line_total + discount_amount. */
static int insert_line(hl_db *db, int64_t doc_id, const hl_line *ln,
                       hl_money line_total, hl_money discount_amount,
                       hl_money cost_total, int64_t original_line_id) {
    sqlite3_stmt *st = hl_prep(db, "INSERT INTO document_lines(document_id,product_id,qty_milli,unit_price,discount_bps,discount_amount,line_total,cost_total,original_line_id) VALUES(?1,?2,?3,?4,?5,?6,?7,?8,?9)");
    if (!st) return HL_ERR;
    sqlite3_bind_int64(st, 1, doc_id);
    sqlite3_bind_int64(st, 2, ln->product_id);
    sqlite3_bind_int64(st, 3, ln->qty_milli);
    sqlite3_bind_int64(st, 4, ln->unit_price);
    sqlite3_bind_int(st, 5, ln->discount_bps);
    sqlite3_bind_int64(st, 6, discount_amount);
    sqlite3_bind_int64(st, 7, line_total);
    sqlite3_bind_int64(st, 8, cost_total);
    if (original_line_id) sqlite3_bind_int64(st, 9, original_line_id); else sqlite3_bind_null(st, 9);
    return hl_step_done(db, st);
}

/* Find original line for a return and enforce cumulative eligible qty. */
static int return_original(hl_db *db, const hl_invoice *inv, const hl_line *ln,
                           int64_t *orig_line_id, hl_money *orig_unit_cost_total,
                           hl_qty *orig_qty) {
    sqlite3_stmt *st = hl_prep(db,
        "SELECT id,qty_milli,cost_total,discount_bps FROM document_lines WHERE document_id=?1 AND product_id=?2 ORDER BY id LIMIT 1");
    if (!st) return HL_ERR;
    sqlite3_bind_int64(st, 1, inv->original_document_id);
    sqlite3_bind_int64(st, 2, ln->product_id);
    int found = 0;
    if (sqlite3_step(st) == SQLITE_ROW) {
        found = 1;
        *orig_line_id = sqlite3_column_int64(st, 0);
        *orig_qty = sqlite3_column_int64(st, 1);
        *orig_unit_cost_total = sqlite3_column_int64(st, 2);
        /* A return must carry the original line's item discount. */
        if (ln->discount_bps != sqlite3_column_int(st, 3)) {
            sqlite3_finalize(st);
            return hl_fail(db, HL_ERR_VALIDATION,
                           "return line discount must match original");
        }
    }
    sqlite3_finalize(st);
    if (!found) return hl_fail(db, HL_ERR_OVER_RETURN, "product not on original document");
    int64_t already = hl_scalar_i64(db,
        "SELECT COALESCE(SUM(l.qty_milli),0) FROM document_lines l JOIN documents d ON d.id=l.document_id "
        "WHERE d.original_document_id=?1 AND d.status='posted' AND l.original_line_id IN "
        "(SELECT id FROM document_lines WHERE document_id=?1)", inv->original_document_id, NULL);
    (void)already;
    /* Per-line cumulative check: */
    sqlite3_stmt *st2 = hl_prep(db,
        "SELECT COALESCE(SUM(l.qty_milli),0) FROM document_lines l JOIN documents d ON d.id=l.document_id "
        "WHERE l.original_line_id=?1 AND d.status='posted'");
    int64_t returned = 0;
    if (st2) {
        sqlite3_bind_int64(st2, 1, *orig_line_id);
        if (sqlite3_step(st2) == SQLITE_ROW) returned = sqlite3_column_int64(st2, 0);
        sqlite3_finalize(st2);
    }
    if (returned + ln->qty_milli > *orig_qty)
        return hl_fail(db, HL_ERR_OVER_RETURN, "return quantity exceeds original");
    return HL_OK;
}

static int post_invoice_inner(hl_db *db, const hl_invoice *inv, int draft, int64_t *out_id) {
    if (!inv || !inv->lines || inv->line_count <= 0 || !inv->date)
        return hl_fail(db, HL_ERR_VALIDATION, "invoice needs lines and date");
    if (inv->discount_bps < 0 || inv->discount_bps > 10000 ||
        inv->paid_amount < 0 || inv->tax_bps < 0)
        return hl_fail(db, HL_ERR_VALIDATION, "discount percent/payment/tax out of range");
    int is_return = inv->kind == HL_DOC_RETURN_SALE || inv->kind == HL_DOC_RETURN_PURCHASE;
    if (is_return && !inv->original_document_id)
        return hl_fail(db, HL_ERR_VALIDATION, "return needs original document");
    if (inv->line_count > 64)
        return hl_fail(db, HL_ERR_VALIDATION, "too many lines");
    int rc = hl_check_open_period(db, inv->date);
    if (rc) return rc;
    /* Calculation order: gross line -> per-item discount (half-up
     * per line) -> subtotal -> whole-invoice discount -> tax. */
    hl_money gross_lines[64], item_discounts[64], net_lines[64];
    hl_money subtotal = 0; /* after per-item discounts */
    for (int i = 0; i < inv->line_count; i++) {
        const hl_line *ln = &inv->lines[i];
        if (ln->qty_milli <= 0 || ln->unit_price < 0)
            return hl_fail(db, HL_ERR_VALIDATION, "line qty must be positive");
        if (ln->discount_bps < 0 || ln->discount_bps > 10000)
            return hl_fail(db, HL_ERR_VALIDATION,
                           "item discount percent out of range");
        if (hl_mul_qty_price(ln->qty_milli, ln->unit_price, &gross_lines[i]) ||
            hl_discount_amount(gross_lines[i], ln->discount_bps,
                               &item_discounts[i]) != HL_OK)
            return hl_fail(db, HL_ERR_OVERFLOW, "invoice total overflow");
        net_lines[i] = gross_lines[i] - item_discounts[i];
        if (hl_add_money(subtotal, net_lines[i], &subtotal))
            return hl_fail(db, HL_ERR_OVERFLOW, "invoice total overflow");
    }
    if (is_return) {
        /* Validate item discount against the original even for drafts
         * (posted returns re-check in return_original). */
        for (int i = 0; i < inv->line_count; i++) {
            int orig_bps = 0;
            rc = hl_document_line_discount_bps(db, inv->original_document_id,
                                               inv->lines[i].product_id,
                                               &orig_bps);
            if (rc == HL_OK && orig_bps != inv->lines[i].discount_bps)
                return hl_fail(db, HL_ERR_VALIDATION,
                               "return line discount must match original");
            if (rc != HL_OK && rc != HL_ERR_NOT_FOUND) return rc;
            rc = HL_OK;
        }
    }
    /* Whole-invoice discount is a percent of the subtotal after
     * per-item discounts (half-up); tax after both discounts.
     * documents.discount stores this whole-invoice amount only. */
    hl_money discount_amt = 0;
    if (hl_discount_amount(subtotal, inv->discount_bps, &discount_amt) != HL_OK)
        return hl_fail(db, HL_ERR_VALIDATION, "discount percent out of range");
    hl_money net = subtotal - discount_amt;
    hl_money tax = net / 10000 * inv->tax_bps +
                   (net % 10000) * inv->tax_bps / 10000;
    hl_money total;
    if (hl_add_money(net, tax, &total)) return hl_fail(db, HL_ERR_OVERFLOW, "overflow");
    if (inv->paid_amount > total)
        return hl_fail(db, HL_ERR_VALIDATION, "paid amount exceeds total");

    int64_t doc_id = 0;
    rc = hl_new_document(db, inv->kind, draft ? "draft" : "posted", inv->contact_id,
                         inv->warehouse_id, inv->date, inv->due_date, total,
                         discount_amt, inv->discount_bps, tax, inv->original_document_id,
                         inv->idempotency_key, inv->note, &doc_id, NULL, 0);
    if (rc == HL_OK_DUPLICATE) { *out_id = doc_id; return HL_OK_DUPLICATE; }
    if (rc) return rc;
    *out_id = doc_id;
    if (draft) {
        for (int i = 0; i < inv->line_count; i++) {
            rc = insert_line(db, doc_id, &inv->lines[i], net_lines[i],
                             item_discounts[i], 0, 0);
            if (rc) return rc;
        }
        return hl_audit(db, "پیش‌نویس", doc_id, inv->note);
    }

    /* Stock effects first (may fail -> caller rolls back everything). */
    hl_money total_cost = 0;
    hl_money line_costs[64];
    int64_t orig_lines[64];
    /* Per-line whole-invoice discount shares (floor of line percent; residual to
     * last line) sum exactly to discount_amt, integer-only. */
    hl_money discount_shares[64];
    {
        hl_money allocated = 0;
        for (int i = 0; i < inv->line_count; i++) {
            hl_money lt = net_lines[i];
            discount_shares[i] = lt / 10000 * inv->discount_bps +
                (lt % 10000) * inv->discount_bps / 10000;
            allocated += discount_shares[i];
        }
        if (inv->line_count > 0)
            discount_shares[inv->line_count - 1] += discount_amt - allocated;
    }
    for (int i = 0; i < inv->line_count; i++) {
        const hl_line *ln = &inv->lines[i];
        hl_money lt = net_lines[i];
        line_costs[i] = 0; orig_lines[i] = 0;
        if (!hl_is_service(db, ln->product_id)) {
            if (inv->kind == HL_DOC_SALE) {
                rc = hl_stock_out(db, ln->product_id, inv->warehouse_id, ln->qty_milli, &line_costs[i]);
                if (rc) return rc;
                rc = hl_stock_move(db, doc_id, ln->product_id, inv->warehouse_id, -ln->qty_milli, -line_costs[i], inv->date, "sale");
            } else if (inv->kind == HL_DOC_PURCHASE) {
                /* Inventory value = net of item discount and the
                 * allocated whole-invoice discount share. */
                line_costs[i] = lt - discount_shares[i];
                rc = hl_stock_in(db, ln->product_id, inv->warehouse_id, ln->qty_milli, line_costs[i]);
                if (!rc) rc = hl_stock_move(db, doc_id, ln->product_id, inv->warehouse_id, ln->qty_milli, line_costs[i], inv->date, "purchase");
            } else if (inv->kind == HL_DOC_RETURN_SALE) {
                hl_money orig_cost; hl_qty orig_qty;
                rc = return_original(db, inv, ln, &orig_lines[i], &orig_cost, &orig_qty);
                if (rc) return rc;
                if (orig_qty) {
                    if (hl_plat_mul_div_i64(orig_cost, ln->qty_milli,
                                            orig_qty, &line_costs[i]))
                        return hl_fail(db, HL_ERR_OVERFLOW, "cost overflow");
                } else line_costs[i] = 0;
                rc = hl_stock_in(db, ln->product_id, inv->warehouse_id, ln->qty_milli, line_costs[i]);
                if (!rc) rc = hl_stock_move(db, doc_id, ln->product_id, inv->warehouse_id, ln->qty_milli, line_costs[i], inv->date, "return_sale");
            } else if (inv->kind == HL_DOC_RETURN_PURCHASE) {
                hl_money orig_cost; hl_qty orig_qty;
                rc = return_original(db, inv, ln, &orig_lines[i], &orig_cost, &orig_qty);
                if (rc) return rc;
                rc = hl_stock_out(db, ln->product_id, inv->warehouse_id, ln->qty_milli, &line_costs[i]);
                if (rc) return rc;
                rc = hl_stock_move(db, doc_id, ln->product_id, inv->warehouse_id, -ln->qty_milli, -line_costs[i], inv->date, "return_purchase");
            }
            if (rc) return rc;
        } else if (is_return) {
            hl_money oc; hl_qty oq;
            rc = return_original(db, inv, ln, &orig_lines[i], &oc, &oq);
            if (rc) return rc;
        }
        if (hl_add_money(total_cost, line_costs[i], &total_cost))
            return hl_fail(db, HL_ERR_OVERFLOW, "cost overflow");
        rc = insert_line(db, doc_id, ln, lt, item_discounts[i],
                         line_costs[i], orig_lines[i]);
        if (rc) return rc;
    }

    int64_t jid;
    rc = hl_journal_begin(db, doc_id, inv->date, inv->note, &jid);
    if (rc) return rc;
    int64_t contact = inv->contact_id;
    if (inv->kind == HL_DOC_SALE) {
        rc = hl_journal_line(db, jid, "1300", total, 0, contact, 0);
        if (!rc) rc = hl_journal_line(db, jid, "4100", 0, net, 0, 0);
        if (!rc) rc = hl_journal_line(db, jid, "2300", 0, tax, 0, 0);
        if (!rc) rc = hl_journal_line(db, jid, "5100", total_cost, 0, 0, 0);
        if (!rc) rc = hl_journal_line(db, jid, "1400", 0, total_cost, 0, 0);
    } else if (inv->kind == HL_DOC_PURCHASE) {
        rc = hl_journal_line(db, jid, "1400", total_cost, 0, 0, 0);
        if (!rc) rc = hl_journal_line(db, jid, "1500", tax, 0, 0, 0);
        /* Service lines expense directly so the journal stays balanced. */
        hl_money service_net = net - total_cost;
        if (!rc && service_net > 0) rc = hl_journal_line(db, jid, "5200", service_net, 0, 0, 0);
        if (!rc) rc = hl_journal_line(db, jid, "2100", 0, total, contact, 0);
    } else if (inv->kind == HL_DOC_RETURN_SALE) {
        rc = hl_journal_line(db, jid, "4110", net, 0, 0, 0);
        if (!rc) rc = hl_journal_line(db, jid, "2300", tax, 0, 0, 0);
        if (!rc) rc = hl_journal_line(db, jid, "1300", 0, total, contact, 0);
        if (!rc) rc = hl_journal_line(db, jid, "1400", total_cost, 0, 0, 0);
        if (!rc) rc = hl_journal_line(db, jid, "5100", 0, total_cost, 0, 0);
    } else if (inv->kind == HL_DOC_RETURN_PURCHASE) {
        rc = hl_journal_line(db, jid, "2100", total, 0, contact, 0);
        if (!rc) rc = hl_journal_line(db, jid, "1400", 0, total_cost, 0, 0);
        if (!rc) rc = hl_journal_line(db, jid, "1500", 0, tax, 0, 0);
        hl_money diff = net - total_cost; /* valuation difference */
        if (!rc && diff > 0) rc = hl_journal_line(db, jid, "5300", 0, diff, 0, 0);
        if (!rc && diff < 0) rc = hl_journal_line(db, jid, "5300", -diff, 0, 0, 0);
    }
    if (rc) return rc;

    if (inv->paid_amount > 0) {
        int is_receipt = (inv->kind == HL_DOC_SALE || inv->kind == HL_DOC_RETURN_PURCHASE);
        int64_t pay_doc;
        /* Inline settlement journal on the same document. */
        int64_t j2;
        rc = hl_journal_begin(db, doc_id, inv->date, "تسویه نقدی", &j2);
        if (rc) return rc;
        if (is_receipt) {
            rc = hl_journal_line(db, j2, "1100", inv->paid_amount, 0, 0, inv->cash_account_id);
            if (!rc) rc = hl_journal_line(db, j2, inv->kind == HL_DOC_SALE ? "1300" : "2100",
                                         0, inv->paid_amount, contact, 0);
        } else {
            rc = hl_journal_line(db, j2, inv->kind == HL_DOC_PURCHASE ? "2100" : "1300",
                                 inv->paid_amount, 0, contact, 0);
            if (!rc) rc = hl_journal_line(db, j2, "1100", 0, inv->paid_amount, 0, inv->cash_account_id);
        }
        if (rc) return rc;
        (void)pay_doc;
        /* Record the inline settlement on the invoice so paid/
         * remaining and the assignee timeline count it exactly once
         * as a related receipt/payment event. */
        sqlite3_stmt *up = hl_prep(db,
            "UPDATE documents SET immediate_paid_amount=?1,"
            "immediate_cash_account_id=?2 WHERE id=?3");
        if (!up) return HL_ERR;
        sqlite3_bind_int64(up, 1, inv->paid_amount);
        if (inv->cash_account_id) sqlite3_bind_int64(up, 2, inv->cash_account_id);
        else sqlite3_bind_null(up, 2);
        sqlite3_bind_int64(up, 3, doc_id);
        rc = hl_step_done(db, up);
        if (rc) return rc;
    }
    return hl_audit(db, "ثبت قطعی", doc_id, inv->note);
}
static int post_invoice_assigned(hl_db *db, const hl_invoice *inv,
                                 int draft, int64_t *out_id) {
    int64_t assigned = 0;
    int rc = hl_validate_assignee(db, inv ? inv->assigned_user_id : 0,
                                  &assigned);
    if (rc) return rc;
    if (hl_begin(db)) return HL_ERR;
    db->pending_assigned_user_id = assigned;
    rc = post_invoice_inner(db, inv, draft, out_id);
    db->pending_assigned_user_id = 0;
    if (rc == HL_OK || rc == HL_OK_DUPLICATE) { if (hl_commit(db)) return HL_ERR; return rc; }
    hl_rollback(db);
    return rc;
}
int hl_post_invoice(hl_db *db, const hl_invoice *inv, int64_t *out_id) {
    int draft = inv && inv->kind == HL_DOC_QUOTATION;
    return post_invoice_assigned(db, inv, draft, out_id);
}
int hl_create_draft(hl_db *db, const hl_invoice *inv, int64_t *out_id) {
    return post_invoice_assigned(db, inv, 1, out_id);
}

int hl_post_payment(hl_db *db, int is_receipt, int64_t contact_id, int64_t cash_id,
                    hl_money amount, const char *date, int64_t alloc_doc,
                    const char *idem, int64_t *out_id) {
    return hl_post_payment_assigned(db, is_receipt, contact_id, cash_id,
                                    amount, date, alloc_doc, 0, idem, out_id);
}
int hl_post_payment_assigned(hl_db *db, int is_receipt, int64_t contact_id,
                             int64_t cash_id, hl_money amount,
                             const char *date, int64_t alloc_doc,
                             int64_t assigned_user_id, const char *idem,
                             int64_t *out_id) {
    if (amount <= 0) return hl_fail(db, HL_ERR_VALIDATION, "amount must be positive");
    int64_t assigned = 0;
    int vrc = hl_validate_assignee(db, assigned_user_id, &assigned);
    if (vrc) return vrc;
    if (hl_begin(db)) return HL_ERR;
    int rc = hl_check_open_period(db, date);
    int64_t doc_id = 0;
    if (!rc && alloc_doc) {
        int64_t total = hl_scalar_i64(db, "SELECT total FROM documents WHERE id=?1 AND status='posted'", alloc_doc, NULL);
        int64_t allocated = hl_scalar_i64(db, "SELECT COALESCE(SUM(amount),0)+(SELECT immediate_paid_amount FROM documents WHERE id=?1) FROM payment_allocations WHERE document_id=?1", alloc_doc, NULL);
        if (allocated + amount > total) rc = hl_fail(db, HL_ERR_OVER_ALLOCATION, "allocation exceeds open amount");
    }
    db->pending_assigned_user_id = assigned;
    if (!rc) rc = hl_new_document(db, HL_DOC_PAYMENT, "posted", contact_id, 0, date, NULL,
                                  amount, 0, 0, 0, 0, idem, is_receipt ? "دریافت" : "پرداخت",
                                  &doc_id, NULL, 0);
    db->pending_assigned_user_id = 0;
    if (rc == HL_OK_DUPLICATE) { hl_commit(db); *out_id = doc_id; return HL_OK_DUPLICATE; }
    int64_t jid = 0, pay_id = 0;
    if (!rc) rc = hl_journal_begin(db, doc_id, date, is_receipt ? "دریافت وجه" : "پرداخت وجه", &jid);
    if (!rc && is_receipt) {
        rc = hl_journal_line(db, jid, "1100", amount, 0, 0, cash_id);
        if (!rc) rc = hl_journal_line(db, jid, "1300", 0, amount, contact_id, 0);
    } else if (!rc) {
        rc = hl_journal_line(db, jid, "2100", amount, 0, contact_id, 0);
        if (!rc) rc = hl_journal_line(db, jid, "1100", 0, amount, 0, cash_id);
    }
    if (!rc) {
        /* Payment event timestamp = its document timestamp. */
        char utc[32] = "", jalali[32] = "";
        sqlite3_stmt *ts = hl_prep(db, "SELECT created_at,created_at_jalali FROM documents WHERE id=?1");
        if (ts) {
            sqlite3_bind_int64(ts, 1, doc_id);
            if (sqlite3_step(ts) == SQLITE_ROW) {
                snprintf(utc, sizeof utc, "%s", (const char *)sqlite3_column_text(ts, 0));
                snprintf(jalali, sizeof jalali, "%s", (const char *)sqlite3_column_text(ts, 1));
            }
            sqlite3_finalize(ts);
        }
        if (!utc[0]) hl_now_timestamps(utc, sizeof utc, jalali, sizeof jalali);
        int64_t creator = hl_current_user(db, NULL, 0, NULL, 0);
        sqlite3_stmt *st = hl_prep(db, "INSERT INTO payments(document_id,contact_id,cash_account_id,is_receipt,amount,date,created_at,created_at_jalali,created_by_user_id,assigned_user_id) VALUES(?1,?2,?3,?4,?5,?6,?7,?8,?9,?10)");
        if (!st) rc = HL_ERR;
        else {
            sqlite3_bind_int64(st, 1, doc_id);
            sqlite3_bind_int64(st, 2, contact_id);
            sqlite3_bind_int64(st, 3, cash_id);
            sqlite3_bind_int(st, 4, is_receipt ? 1 : 0);
            sqlite3_bind_int64(st, 5, amount);
            sqlite3_bind_text(st, 6, date, -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(st, 7, utc, -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(st, 8, jalali, -1, SQLITE_TRANSIENT);
            if (creator) sqlite3_bind_int64(st, 9, creator); else sqlite3_bind_null(st, 9);
            if (assigned) sqlite3_bind_int64(st, 10, assigned); else sqlite3_bind_null(st, 10);
            rc = hl_step_done(db, st);
            pay_id = sqlite3_last_insert_rowid(db->sq);
        }
    }
    if (!rc && alloc_doc) {
        sqlite3_stmt *st = hl_prep(db, "INSERT INTO payment_allocations(payment_id,document_id,amount) VALUES(?1,?2,?3)");
        if (!st) rc = HL_ERR;
        else {
            sqlite3_bind_int64(st, 1, pay_id);
            sqlite3_bind_int64(st, 2, alloc_doc);
            sqlite3_bind_int64(st, 3, amount);
            rc = hl_step_done(db, st);
        }
    }
    if (!rc) rc = hl_audit(db, is_receipt ? "دریافت" : "پرداخت", doc_id, "");
    if (rc) { hl_rollback(db); return rc; }
    if (hl_commit(db)) return HL_ERR;
    *out_id = doc_id;
    return HL_OK;
}
int hl_post_expense(hl_db *db, int is_income, const char *category, int64_t cash_id,
                    hl_money amount, const char *date, int64_t contact_id, int64_t *out_id) {
    if (amount <= 0) return hl_fail(db, HL_ERR_VALIDATION, "amount must be positive");
    if (hl_begin(db)) return HL_ERR;
    int rc = hl_check_open_period(db, date);
    int64_t doc_id = 0, jid = 0;
    if (!rc) rc = hl_new_document(db, HL_DOC_EXPENSE, "posted", contact_id, 0, date, NULL,
                                  amount, 0, 0, 0, 0, NULL, category, &doc_id, NULL, 0);
    if (!rc) rc = hl_journal_begin(db, doc_id, date, category, &jid);
    if (!rc && is_income) {
        rc = hl_journal_line(db, jid, "1100", amount, 0, 0, cash_id);
        if (!rc) rc = hl_journal_line(db, jid, "4200", 0, amount, contact_id, 0);
    } else if (!rc) {
        rc = hl_journal_line(db, jid, "5200", amount, 0, contact_id, 0);
        if (!rc) rc = hl_journal_line(db, jid, "1100", 0, amount, 0, cash_id);
    }
    if (!rc) rc = hl_audit(db, is_income ? "درآمد" : "هزینه", doc_id, category);
    if (rc) { hl_rollback(db); return rc; }
    if (hl_commit(db)) return HL_ERR;
    *out_id = doc_id;
    return HL_OK;
}
int hl_cash_transfer(hl_db *db, int64_t from_cash, int64_t to_cash, hl_money amount,
                     const char *date, int64_t *out_id) {
    if (amount <= 0 || from_cash == to_cash) return hl_fail(db, HL_ERR_VALIDATION, "invalid transfer");
    if (hl_begin(db)) return HL_ERR;
    int rc = hl_check_open_period(db, date);
    int64_t doc_id = 0, jid = 0;
    if (!rc) rc = hl_new_document(db, HL_DOC_TRANSFER_CASH, "posted", 0, 0, date, NULL, amount, 0, 0, 0, 0, NULL, "انتقال وجه", &doc_id, NULL, 0);
    if (!rc) rc = hl_journal_begin(db, doc_id, date, "انتقال وجه", &jid);
    if (!rc) rc = hl_journal_line(db, jid, "1100", amount, 0, 0, to_cash);
    if (!rc) rc = hl_journal_line(db, jid, "1100", 0, amount, 0, from_cash);
    if (!rc) rc = hl_audit(db, "انتقال وجه", doc_id, "");
    if (rc) { hl_rollback(db); return rc; }
    if (hl_commit(db)) return HL_ERR;
    *out_id = doc_id;
    return HL_OK;
}
static int stock_adjust_inner(hl_db *db, int64_t product_id, int64_t wh, hl_qty delta,
                              hl_money unit_cost, const char *date, const char *reason,
                              const char *contra_code, int64_t *out_id) {
    if (delta == 0) return hl_fail(db, HL_ERR_VALIDATION, "zero adjustment");
    int rc = hl_check_open_period(db, date);
    int64_t doc_id = 0, jid = 0;
    hl_money value = 0;
    if (!rc && delta > 0) {
        if (hl_mul_qty_price(delta, unit_cost, &value)) rc = HL_ERR_OVERFLOW;
        if (!rc) rc = hl_stock_in(db, product_id, wh, delta, value);
    } else if (!rc) {
        rc = hl_stock_out(db, product_id, wh, -delta, &value);
    }
    if (!rc) rc = hl_new_document(db, HL_DOC_STOCK, "posted", 0, wh, date, NULL, value, 0, 0, 0, 0, NULL, reason, &doc_id, NULL, 0);
    if (!rc) rc = hl_stock_move(db, doc_id, product_id, wh, delta, delta > 0 ? value : -value, date, reason ? reason : "adjust");
    if (!rc) rc = hl_journal_begin(db, doc_id, date, reason, &jid);
    if (!rc && delta > 0) {
        rc = hl_journal_line(db, jid, "1400", value, 0, 0, 0);
        if (!rc) rc = hl_journal_line(db, jid, contra_code, 0, value, 0, 0);
    } else if (!rc) {
        rc = hl_journal_line(db, jid, contra_code, value, 0, 0, 0);
        if (!rc) rc = hl_journal_line(db, jid, "1400", 0, value, 0, 0);
    }
    if (!rc) rc = hl_audit(db, "تعدیل موجودی", doc_id, reason);
    if (!rc) *out_id = doc_id;
    return rc;
}
int hl_stock_adjust(hl_db *db, int64_t product_id, int64_t wh, hl_qty delta,
                    hl_money unit_cost, const char *date, const char *reason, int64_t *out_id) {
    if (hl_begin(db)) return HL_ERR;
    int rc = stock_adjust_inner(db, product_id, wh, delta, unit_cost, date, reason, "5300", out_id);
    if (rc) { hl_rollback(db); return rc; }
    return hl_commit(db);
}
int hl_opening_stock(hl_db *db, int64_t product_id, int64_t wh, hl_qty qty,
                     hl_money unit_cost, const char *date, int64_t *out_id) {
    if (qty <= 0) return hl_fail(db, HL_ERR_VALIDATION, "opening qty must be positive");
    if (hl_begin(db)) return HL_ERR;
    int rc = stock_adjust_inner(db, product_id, wh, qty, unit_cost, date, "افتتاحیه", "3100", out_id);
    if (rc) { hl_rollback(db); return rc; }
    return hl_commit(db);
}
int hl_stock_transfer(hl_db *db, int64_t product_id, int64_t from_wh, int64_t to_wh,
                      hl_qty qty, const char *date, int64_t *out_id) {
    if (qty <= 0 || from_wh == to_wh) return hl_fail(db, HL_ERR_VALIDATION, "invalid transfer");
    if (hl_begin(db)) return HL_ERR;
    int rc = hl_check_open_period(db, date);
    hl_money value = 0; int64_t doc_id = 0;
    if (!rc) rc = hl_stock_out(db, product_id, from_wh, qty, &value);
    if (!rc) rc = hl_stock_in(db, product_id, to_wh, qty, value);
    if (!rc) rc = hl_new_document(db, HL_DOC_STOCK, "posted", 0, from_wh, date, NULL, value, 0, 0, 0, 0, NULL, "انتقال انبار", &doc_id, NULL, 0);
    if (!rc) rc = hl_stock_move(db, doc_id, product_id, from_wh, -qty, -value, date, "transfer_out");
    if (!rc) rc = hl_stock_move(db, doc_id, product_id, to_wh, qty, value, date, "transfer_in");
    if (!rc) rc = hl_audit(db, "انتقال انبار", doc_id, "");
    if (rc) { hl_rollback(db); return rc; }
    if (hl_commit(db)) return HL_ERR;
    *out_id = doc_id;
    return HL_OK;
}
int hl_create_cheque(hl_db *db, int is_received, int64_t contact_id, const char *number,
                     const char *bank, hl_money amount, const char *due_date, int64_t *out_id) {
    if (amount <= 0) return hl_fail(db, HL_ERR_VALIDATION, "amount must be positive");
    if (hl_begin(db)) return HL_ERR;
    int rc = hl_check_open_period(db, due_date);
    int64_t doc_id = 0, jid = 0;
    if (!rc) rc = hl_new_document(db, HL_DOC_CHEQUE, "posted", contact_id, 0, due_date, due_date, amount, 0, 0, 0, 0, NULL, number, &doc_id, NULL, 0);
    if (!rc) rc = hl_journal_begin(db, doc_id, due_date, "ثبت چک", &jid);
    if (!rc && is_received) {
        rc = hl_journal_line(db, jid, "1200", amount, 0, contact_id, 0);
        if (!rc) rc = hl_journal_line(db, jid, "1300", 0, amount, contact_id, 0);
    } else if (!rc) {
        rc = hl_journal_line(db, jid, "2100", amount, 0, contact_id, 0);
        if (!rc) rc = hl_journal_line(db, jid, "2200", 0, amount, contact_id, 0);
    }
    if (!rc) {
        sqlite3_stmt *st = hl_prep(db, "INSERT INTO cheques(document_id,contact_id,is_received,number,bank,amount,due_date) VALUES(?1,?2,?3,?4,?5,?6,?7)");
        if (!st) rc = HL_ERR;
        else {
            sqlite3_bind_int64(st, 1, doc_id);
            sqlite3_bind_int64(st, 2, contact_id);
            sqlite3_bind_int(st, 3, is_received ? 1 : 0);
            sqlite3_bind_text(st, 4, number, -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(st, 5, bank ? bank : "", -1, SQLITE_TRANSIENT);
            sqlite3_bind_int64(st, 6, amount);
            sqlite3_bind_text(st, 7, due_date, -1, SQLITE_TRANSIENT);
            rc = hl_step_done(db, st);
            if (!rc) *out_id = sqlite3_last_insert_rowid(db->sq);
        }
    }
    if (!rc) rc = hl_audit(db, "ثبت چک", doc_id, number);
    if (rc) { hl_rollback(db); return rc; }
    return hl_commit(db);
}
int hl_settle_cheque(hl_db *db, int64_t cheque_id, int64_t cash_id, const char *date) {
    if (hl_begin(db)) return HL_ERR;
    sqlite3_stmt *st = hl_prep(db, "SELECT is_received,amount,contact_id,document_id,status FROM cheques WHERE id=?1");
    int is_recv = 0, found = 0; hl_money amount = 0; int64_t contact = 0, doc_id = 0;
    char status[32] = "";
    if (st) {
        sqlite3_bind_int64(st, 1, cheque_id);
        if (sqlite3_step(st) == SQLITE_ROW) {
            found = 1; is_recv = sqlite3_column_int(st, 0);
            amount = sqlite3_column_int64(st, 1);
            contact = sqlite3_column_int64(st, 2);
            doc_id = sqlite3_column_int64(st, 3);
            snprintf(status, sizeof status, "%s", (const char *)sqlite3_column_text(st, 4));
        }
        sqlite3_finalize(st);
    }
    int rc = HL_OK;
    if (!found) rc = hl_fail(db, HL_ERR_NOT_FOUND, "cheque not found");
    else if (strcmp(status, "open") != 0) rc = hl_fail(db, HL_ERR_VALIDATION, "cheque not open");
    int64_t jid = 0;
    if (!rc) rc = hl_journal_begin(db, doc_id, date, "وصول چک", &jid);
    if (!rc && is_recv) {
        rc = hl_journal_line(db, jid, "1100", amount, 0, 0, cash_id);
        if (!rc) rc = hl_journal_line(db, jid, "1200", 0, amount, contact, 0);
    } else if (!rc) {
        rc = hl_journal_line(db, jid, "2200", amount, 0, contact, 0);
        if (!rc) rc = hl_journal_line(db, jid, "1100", 0, amount, 0, cash_id);
    }
    if (!rc) {
        sqlite3_stmt *u = hl_prep(db, "UPDATE cheques SET status='settled' WHERE id=?1");
        if (!u) rc = HL_ERR;
        else { sqlite3_bind_int64(u, 1, cheque_id); rc = hl_step_done(db, u); }
    }
    if (!rc) rc = hl_audit(db, "وصول چک", doc_id, "");
    if (rc) { hl_rollback(db); return rc; }
    return hl_commit(db);
}
int hl_manual_journal(hl_db *db, const char *debit_code, const char *credit_code,
                      hl_money amount, const char *date, const char *note, int64_t *out_id) {
    if (amount <= 0) return hl_fail(db, HL_ERR_VALIDATION, "amount must be positive");
    if (hl_begin(db)) return HL_ERR;
    int rc = hl_check_open_period(db, date);
    int64_t doc_id = 0, jid = 0;
    if (!rc) rc = hl_new_document(db, HL_DOC_MANUAL, "posted", 0, 0, date, NULL, amount, 0, 0, 0, 0, NULL, note, &doc_id, NULL, 0);
    if (!rc) rc = hl_journal_begin(db, doc_id, date, note, &jid);
    if (!rc) rc = hl_journal_line(db, jid, debit_code, amount, 0, 0, 0);
    if (!rc) rc = hl_journal_line(db, jid, credit_code, 0, amount, 0, 0);
    if (!rc) rc = hl_audit(db, "سند دستی", doc_id, note);
    if (rc) { hl_rollback(db); return rc; }
    if (hl_commit(db)) return HL_ERR;
    *out_id = doc_id;
    return HL_OK;
}
int hl_opening_balance(hl_db *db, int64_t contact_id, hl_money debit_minus_credit,
                       const char *date, int64_t *out_id) {
    if (debit_minus_credit == 0) return hl_fail(db, HL_ERR_VALIDATION, "zero opening balance");
    if (hl_begin(db)) return HL_ERR;
    int rc = hl_check_open_period(db, date);
    int64_t doc_id = 0, jid = 0;
    hl_money amount = debit_minus_credit > 0 ? debit_minus_credit : -debit_minus_credit;
    if (!rc) rc = hl_new_document(db, HL_DOC_OPENING, "posted", contact_id, 0, date, NULL,
                                  amount, 0, 0, 0, 0, NULL, "مانده افتتاحیه", &doc_id, NULL, 0);
    if (!rc) rc = hl_journal_begin(db, doc_id, date, "مانده افتتاحیه", &jid);
    if (!rc && debit_minus_credit > 0) {
        rc = hl_journal_line(db, jid, "1300", amount, 0, contact_id, 0);
        if (!rc) rc = hl_journal_line(db, jid, "3100", 0, amount, 0, 0);
    } else if (!rc) {
        rc = hl_journal_line(db, jid, "3100", amount, 0, 0, 0);
        if (!rc) rc = hl_journal_line(db, jid, "2100", 0, amount, contact_id, 0);
    }
    if (!rc) rc = hl_audit(db, "مانده افتتاحیه", doc_id, "");
    if (rc) { hl_rollback(db); return rc; }
    if (hl_commit(db)) return HL_ERR;
    *out_id = doc_id;
    return HL_OK;
}
int hl_close_fiscal_period(hl_db *db, const char *name, const char *start, const char *end) {
    sqlite3_stmt *st = hl_prep(db, "INSERT INTO fiscal_periods(name,start_date,end_date,closed) VALUES(?1,?2,?3,1)");
    if (!st) return HL_ERR;
    sqlite3_bind_text(st, 1, name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 2, start, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 3, end, -1, SQLITE_TRANSIENT);
    return hl_step_done(db, st);
}
int hl_void_document(hl_db *db, int64_t document_id, const char *reason) {
    if (hl_begin(db)) return HL_ERR;
    char status[32] = "", date[32] = "";
    sqlite3_stmt *st = hl_prep(db, "SELECT status,date FROM documents WHERE id=?1");
    if (st) {
        sqlite3_bind_int64(st, 1, document_id);
        if (sqlite3_step(st) == SQLITE_ROW) {
            snprintf(status, sizeof status, "%s", (const char *)sqlite3_column_text(st, 0));
            snprintf(date, sizeof date, "%s", (const char *)sqlite3_column_text(st, 1));
        }
        sqlite3_finalize(st);
    }
    int rc = HL_OK;
    if (strcmp(status, "posted") != 0) rc = hl_fail(db, HL_ERR_VALIDATION, "only posted documents can be voided");
    /* Dependency check: posted returns or payment allocations against this
     * document must be corrected first; never silently orphan them. */
    if (!rc) {
        int64_t deps = hl_scalar_i64(db,
            "SELECT (SELECT COUNT(*) FROM documents WHERE original_document_id=?1 AND status='posted')"
            "+(SELECT COUNT(*) FROM payment_allocations WHERE document_id=?1)",
            document_id, NULL);
        if (deps > 0)
            rc = hl_fail(db, HL_ERR_VALIDATION,
                         "document has dependent returns/allocations; correct them first");
    }
    /* Reverse stock movements (inbound reversal may fail if stock was consumed). */
    if (!rc) {
        sqlite3_stmt *mv = hl_prep(db, "SELECT product_id,warehouse_id,qty_delta_milli,value_delta FROM stock_movements WHERE document_id=?1 ORDER BY id DESC");
        typedef struct { int64_t p, w; hl_qty q; hl_money v; } Move;
        Move moves[128]; int n = 0;
        if (mv) {
            sqlite3_bind_int64(mv, 1, document_id);
            while (sqlite3_step(mv) == SQLITE_ROW && n < 128) {
                moves[n].p = sqlite3_column_int64(mv, 0);
                moves[n].w = sqlite3_column_int64(mv, 1);
                moves[n].q = sqlite3_column_int64(mv, 2);
                moves[n].v = sqlite3_column_int64(mv, 3);
                n++;
            }
            sqlite3_finalize(mv);
        }
        for (int i = 0; i < n && !rc; i++) {
            if (moves[i].q > 0) { /* was inbound: take it back out at recorded value */
                hl_money outv;
                rc = hl_stock_out(db, moves[i].p, moves[i].w, moves[i].q, &outv);
                if (!rc) rc = hl_stock_move(db, document_id, moves[i].p, moves[i].w, -moves[i].q, -moves[i].v, date, "void");
            } else if (moves[i].q < 0) {
                rc = hl_stock_in(db, moves[i].p, moves[i].w, -moves[i].q, -moves[i].v);
                if (!rc) rc = hl_stock_move(db, document_id, moves[i].p, moves[i].w, -moves[i].q, -moves[i].v, date, "void");
            }
        }
    }
    /* Reverse every journal of the document. */
    if (!rc) {
        sqlite3_stmt *js = hl_prep(db, "SELECT id FROM journal_entries WHERE document_id=?1 AND reversal_of IS NULL");
        int64_t jids[32]; int nj = 0;
        if (js) {
            sqlite3_bind_int64(js, 1, document_id);
            while (sqlite3_step(js) == SQLITE_ROW && nj < 32) jids[nj++] = sqlite3_column_int64(js, 0);
            sqlite3_finalize(js);
        }
        for (int i = 0; i < nj && !rc; i++) {
            int64_t rjid;
            rc = hl_journal_begin(db, document_id, date, reason ? reason : "ابطال سند", &rjid);
            if (rc) break;
            sqlite3_stmt *u = hl_prep(db, "UPDATE journal_entries SET reversal_of=?1 WHERE id=?2");
            if (u) { sqlite3_bind_int64(u, 1, jids[i]); sqlite3_bind_int64(u, 2, rjid); hl_step_done(db, u); }
            sqlite3_stmt *ls = hl_prep(db, "SELECT account_id,debit,credit,contact_id,cash_account_id FROM journal_lines WHERE journal_id=?1");
            typedef struct { int64_t a, c, cash; hl_money d, cr; } JL;
            JL lines[64]; int nl = 0;
            if (ls) {
                sqlite3_bind_int64(ls, 1, jids[i]);
                while (sqlite3_step(ls) == SQLITE_ROW && nl < 64) {
                    lines[nl].a = sqlite3_column_int64(ls, 0);
                    lines[nl].d = sqlite3_column_int64(ls, 1);
                    lines[nl].cr = sqlite3_column_int64(ls, 2);
                    lines[nl].c = sqlite3_column_type(ls, 3) == SQLITE_NULL ? 0 : sqlite3_column_int64(ls, 3);
                    lines[nl].cash = sqlite3_column_type(ls, 4) == SQLITE_NULL ? 0 : sqlite3_column_int64(ls, 4);
                    nl++;
                }
                sqlite3_finalize(ls);
            }
            for (int k = 0; k < nl && !rc; k++) {
                sqlite3_stmt *ins = hl_prep(db, "INSERT INTO journal_lines(journal_id,account_id,debit,credit,contact_id,cash_account_id) VALUES(?1,?2,?3,?4,?5,?6)");
                if (!ins) { rc = HL_ERR; break; }
                sqlite3_bind_int64(ins, 1, rjid);
                sqlite3_bind_int64(ins, 2, lines[k].a);
                sqlite3_bind_int64(ins, 3, lines[k].cr);
                sqlite3_bind_int64(ins, 4, lines[k].d);
                if (lines[k].c) sqlite3_bind_int64(ins, 5, lines[k].c); else sqlite3_bind_null(ins, 5);
                if (lines[k].cash) sqlite3_bind_int64(ins, 6, lines[k].cash); else sqlite3_bind_null(ins, 6);
                rc = hl_step_done(db, ins);
            }
        }
    }
    if (!rc) {
        sqlite3_stmt *u = hl_prep(db, "UPDATE documents SET status='voided' WHERE id=?1");
        if (!u) rc = HL_ERR;
        else { sqlite3_bind_int64(u, 1, document_id); rc = hl_step_done(db, u); }
    }
    if (!rc) rc = hl_audit(db, "ابطال سند", document_id, reason);
    if (rc) { hl_rollback(db); return rc; }
    return hl_commit(db);
}
