#include "internal.h"

int hl_contact_balance(hl_db *db, int64_t contact_id, hl_money *out) {
    *out = hl_scalar_i64(db,
        "SELECT COALESCE(SUM(debit-credit),0) FROM journal_lines WHERE contact_id=?1",
        contact_id, NULL);
    return HL_OK;
}
int hl_stock(hl_db *db, int64_t product_id, int64_t wh, hl_qty *qty, hl_money *value) {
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
static hl_money account_net(hl_db *db, const char *code, int debit_nature) {
    sqlite3_stmt *st = hl_prep(db,
        "SELECT COALESCE(SUM(l.debit-l.credit),0) FROM journal_lines l JOIN accounts a ON a.id=l.account_id WHERE a.code=?1");
    hl_money v = 0;
    if (st) {
        sqlite3_bind_text(st, 1, code, -1, SQLITE_TRANSIENT);
        if (sqlite3_step(st) == SQLITE_ROW) v = sqlite3_column_int64(st, 0);
        sqlite3_finalize(st);
    }
    return debit_nature ? v : -v;
}
int hl_net_sales(hl_db *db, hl_money *out) {
    *out = account_net(db, "4100", 0) - account_net(db, "4110", 1);
    return HL_OK;
}
int hl_cogs(hl_db *db, hl_money *out) {
    *out = account_net(db, "5100", 1);
    return HL_OK;
}
int hl_journals_balanced(hl_db *db, int *balanced) {
    int64_t bad = hl_scalar_i64(db,
        "SELECT COUNT(*) FROM (SELECT journal_id FROM journal_lines GROUP BY journal_id "
        "HAVING SUM(debit)<>SUM(credit))", 0, NULL);
    *balanced = bad == 0;
    return HL_OK;
}
int hl_dashboard_data(hl_db *db, hl_dashboard *out) {
    memset(out, 0, sizeof *out);
    hl_net_sales(db, &out->net_sales);
    out->receivable = account_net(db, "1300", 1);
    out->payable = account_net(db, "2100", 0);
    out->inventory_value = hl_scalar_i64(db, "SELECT COALESCE(SUM(value),0) FROM stock_balances", 0, NULL);
    out->low_stock_count = (int)hl_scalar_i64(db,
        "SELECT COUNT(*) FROM products p LEFT JOIN stock_balances b ON b.product_id=p.id "
        "WHERE p.is_service=0 AND COALESCE(b.qty_milli,0)<=p.low_stock_milli", 0, NULL);
    out->overdue_count = (int)hl_scalar_i64(db,
        "SELECT COUNT(*) FROM documents WHERE status='posted' AND due_date IS NOT NULL AND due_date<date('now') AND kind IN (1,2)", 0, NULL);
    return HL_OK;
}
int hl_list_products(hl_db *db, hl_product_info *out, int cap, int *count) {
    sqlite3_stmt *st = hl_prep(db,
        "SELECT p.id,p.name,p.sale_price,p.purchase_price,COALESCE(SUM(b.qty_milli),0) "
        "FROM products p LEFT JOIN stock_balances b ON b.product_id=p.id "
        "WHERE p.active=1 GROUP BY p.id ORDER BY p.id");
    if (!st) return HL_ERR;
    int n = 0;
    while (sqlite3_step(st) == SQLITE_ROW && n < cap) {
        out[n].id = sqlite3_column_int64(st, 0);
        snprintf(out[n].name, sizeof out[n].name, "%s", (const char *)sqlite3_column_text(st, 1));
        out[n].sale_price = sqlite3_column_int64(st, 2);
        out[n].purchase_price = sqlite3_column_int64(st, 3);
        out[n].stock_milli = sqlite3_column_int64(st, 4);
        n++;
    }
    sqlite3_finalize(st);
    *count = n;
    return HL_OK;
}

/* Gregorian -> Jalali (standard arithmetic calendar algorithm). */
static int jdiv(int a, int b) { return a / b; }
static int jmod(int a, int b) { return a - jdiv(a, b) * b; }
static void jal_cal(int jy, int *leap, int *gy, int *march) {
    static const int breaks[] = {-61,9,38,199,426,686,756,818,1111,1181,1210,
        1635,2060,2097,2192,2262,2324,2394,2456,3178};
    int leap_j = -14, jp = breaks[0], jump = 0;
    *gy = jy + 621;
    for (int i = 1; i < 20; i++) {
        int jm = breaks[i];
        jump = jm - jp;
        if (jy < jm) break;
        leap_j += jdiv(jump, 33) * 8 + jdiv(jmod(jump, 33), 4);
        jp = jm;
    }
    int n = jy - jp;
    leap_j += jdiv(n, 33) * 8 + jdiv(jmod(n, 33) + 3, 4);
    if (jmod(jump, 33) == 4 && jump - n == 4) leap_j++;
    int leap_g = jdiv(*gy, 4) - jdiv((jdiv(*gy, 100) + 1) * 3, 4) - 150;
    *march = 20 + leap_j - leap_g;
    if (jump - n < 6) n = n - jump + jdiv(jump + 4, 33) * 33;
    *leap = jmod(jmod(n + 1, 33) - 1, 4);
    if (*leap == -1) *leap = 4;
}
static long g2d(int gy, int gm, int gd) {
    long d = (gy + jdiv(gm - 8, 6) + 100100L) * 1461 / 4
           + (153L * jmod(gm + 9, 12) + 2) / 5 + gd - 34840408L;
    d = d - (gy + 100100 + jdiv(gm - 8, 6)) / 100 * 3 / 4 + 752;
    return d;
}
static void greg_to_jalali(int gy, int gm, int gd, int *jy, int *jm, int *jd) {
    long jdn = g2d(gy, gm, gd);
    long gy2 = 4 * jdn + 139361631L;
    gy2 = gy2 + (4 * jdn + 183187720L) / 146097 * 3 / 4 * 4 - 3908;
    long i = (jmod((int)(gy2 % 1461), 1461) / 4) * 5 + 308;
    int gd2 = (int)((i % 153) / 5) + 1;
    int gm2 = (int)((i / 153) % 12) + 1;
    int gy3 = (int)(gy2 / 1461) - 100100 + jdiv(8 - gm2, 6);
    (void)gd2; (void)gm2;
    int y = gy3 - 621, leap, gy4, march;
    jal_cal(y, &leap, &gy4, &march);
    long jdn1f = g2d(gy4, 3, march);
    long k = jdn - jdn1f;
    if (k >= 0) {
        if (k <= 185) { *jm = 1 + (int)(k / 31); *jd = (int)(k % 31) + 1; }
        else { k -= 186; *jm = 7 + (int)(k / 30); *jd = (int)(k % 30) + 1; }
    } else {
        y--; k += 179;
        if (leap == 1) k++;
        *jm = 7 + (int)(k / 30); *jd = (int)(k % 30) + 1;
    }
    *jy = y;
}
void hl_fmt_date_fa(char *buf, size_t cap, const char *iso) {
    int gy, gm, gd;
    if (!iso || sscanf(iso, "%d-%d-%d", &gy, &gm, &gd) != 3) {
        snprintf(buf, cap, "%s", iso ? iso : "—");
        return;
    }
    int jy, jm, jd;
    greg_to_jalali(gy, gm, gd, &jy, &jm, &jd);
    char a[32], b[32], c[32];
    hl_format_money(a, sizeof a, jy);
    /* strip thousands separator effect by formatting plain then converting digits */
    char plain[32];
    snprintf(plain, sizeof plain, "%04d/%02d/%02d", jy, jm, jd);
    size_t o = 0;
    static const char *FA[] = {"۰","۱","۲","۳","۴","۵","۶","۷","۸","۹"};
    for (const char *p = plain; *p && o + 3 < cap; p++) {
        if (*p >= '0' && *p <= '9') { memcpy(buf + o, FA[*p - '0'], 2); o += 2; }
        else buf[o++] = *p;
    }
    buf[o] = 0;
    (void)a; (void)b; (void)c;
}

typedef struct { const char *route; const char *sql; const char *fmt; } RouteQuery;
static const char *DOC_COLS =
    "SELECT d.number,d.date,COALESCE(c.name,'—'),d.total,"
    "d.total-COALESCE((SELECT SUM(amount) FROM payment_allocations WHERE document_id=d.id),0),"
    "CASE d.status WHEN 'posted' THEN 'قطعی' WHEN 'draft' THEN 'پیش‌نویس' ELSE 'باطل' END "
    "FROM documents d LEFT JOIN contacts c ON c.id=d.contact_id ";
static const RouteQuery QUERIES[] = {
    {"contacts",
     "SELECT code,name,COALESCE(NULLIF(mobile,''),phone),CASE kind WHEN 'customer' THEN 'مشتری' WHEN 'supplier' THEN 'تأمین‌کننده' ELSE 'هر دو' END,"
     "COALESCE((SELECT SUM(debit-credit) FROM journal_lines WHERE contact_id=contacts.id),0),"
     "CASE WHEN archived THEN 'غیرفعال' ELSE 'فعال' END FROM contacts ORDER BY code", "ssssms"},
    {"contact",
     "SELECT j.date,COALESCE(d.number,'—'),j.note,l.debit,l.credit,"
     "SUM(l.debit-l.credit) OVER (ORDER BY j.id,l.id) FROM journal_lines l "
     "JOIN journal_entries j ON j.id=l.journal_id LEFT JOIN documents d ON d.id=j.document_id "
     "WHERE l.contact_id=(SELECT id FROM contacts ORDER BY id LIMIT 1) ORDER BY j.id,l.id", "jssmmm"},
    {"sales", NULL, "sjsmms"}, {"purchases", NULL, "sjsmms"}, {"returns", NULL, "sjsmms"},
    {"products",
     "SELECT sku,name,unit,COALESCE((SELECT SUM(qty_milli) FROM stock_balances WHERE product_id=products.id),0),sale_price,"
     "CASE WHEN is_service THEN 'خدمت' WHEN COALESCE((SELECT SUM(qty_milli) FROM stock_balances WHERE product_id=products.id),0)<=0 THEN 'ناموجود' "
     "WHEN COALESCE((SELECT SUM(qty_milli) FROM stock_balances WHERE product_id=products.id),0)<=low_stock_milli THEN 'کمبود' ELSE 'موجود' END "
     "FROM products ORDER BY id", "sssqms"},
    {"inventory",
     "SELECT p.name,w.name,b.qty_milli,p.low_stock_milli,"
     "CASE WHEN b.qty_milli>0 THEN b.value*1000/b.qty_milli ELSE 0 END,b.value "
     "FROM stock_balances b JOIN products p ON p.id=b.product_id JOIN warehouses w ON w.id=b.warehouse_id ORDER BY p.id", "ssqqmm"},
    {"warehouses",
     "SELECT code,name,CASE WHEN sellable THEN 'قابل فروش' ELSE 'غیرقابل فروش' END,"
     "COALESCE((SELECT SUM(qty_milli)/1000 FROM stock_balances WHERE warehouse_id=warehouses.id),0),"
     "CASE WHEN active THEN 'فعال' ELSE 'غیرفعال' END FROM warehouses ORDER BY id", "sssqs"},
    {"stock-ledger",
     "SELECT m.date,COALESCE(d.number,m.kind),CASE WHEN m.qty_delta_milli>0 THEN m.qty_delta_milli ELSE 0 END,"
     "CASE WHEN m.qty_delta_milli<0 THEN -m.qty_delta_milli ELSE 0 END,"
     "SUM(m.qty_delta_milli) OVER (ORDER BY m.id),"
     "CASE WHEN m.qty_delta_milli<>0 THEN ABS(m.value_delta)*1000/ABS(m.qty_delta_milli) ELSE 0 END "
     "FROM stock_movements m LEFT JOIN documents d ON d.id=m.document_id ORDER BY m.id", "jsqqqm"},
    {"payments",
     "SELECT d.number,p.date,COALESCE(c.name,'—'),CASE WHEN p.is_receipt THEN 'دریافت' ELSE 'پرداخت' END,p.amount,COALESCE(ca.name,'—') "
     "FROM payments p JOIN documents d ON d.id=p.document_id LEFT JOIN contacts c ON c.id=p.contact_id "
     "LEFT JOIN cash_accounts ca ON ca.id=p.cash_account_id ORDER BY p.id DESC", "sjssms"},
    {"cash",
     "SELECT name,CASE kind WHEN 'bank' THEN 'بانک' ELSE 'نقد' END,"
     "COALESCE((SELECT SUM(debit-credit) FROM journal_lines WHERE cash_account_id=cash_accounts.id),0),"
     "CASE WHEN active THEN 'فعال' ELSE 'غیرفعال' END FROM cash_accounts ORDER BY id", "ssms"},
    {"expenses",
     "SELECT d.date,d.note,CASE WHEN EXISTS(SELECT 1 FROM journal_lines l JOIN journal_entries j ON j.id=l.journal_id JOIN accounts a ON a.id=l.account_id WHERE j.document_id=d.id AND a.code='4200') THEN 'درآمد' ELSE 'هزینه' END,d.total,"
     "COALESCE((SELECT ca.name FROM journal_lines l JOIN journal_entries j ON j.id=l.journal_id JOIN cash_accounts ca ON ca.id=l.cash_account_id WHERE j.document_id=d.id LIMIT 1),'—') "
     "FROM documents d WHERE d.kind=7 ORDER BY d.id DESC", "jssms"},
    {"cheques",
     "SELECT number,COALESCE((SELECT name FROM contacts WHERE id=cheques.contact_id),'—'),"
     "CASE WHEN is_received THEN 'دریافتی' ELSE 'پرداختی' END,due_date,amount,"
     "CASE status WHEN 'open' THEN 'در جریان' WHEN 'settled' THEN 'وصول شده' ELSE status END FROM cheques ORDER BY due_date", "sssjms"},
    {"accounts", "SELECT code,name,grp,nature FROM accounts ORDER BY code", "ssss"},
    {"journal",
     "SELECT COALESCE(d.number,'J-'||j.id),j.date,j.note,"
     "(SELECT COALESCE(SUM(debit),0) FROM journal_lines WHERE journal_id=j.id),"
     "(SELECT COALESCE(SUM(credit),0) FROM journal_lines WHERE journal_id=j.id),'قطعی' "
     "FROM journal_entries j LEFT JOIN documents d ON d.id=j.document_id ORDER BY j.id DESC", "sjsmms"},
    {"report-contacts",
     "SELECT c.name,MAX(bal,0),MAX(-bal,0),COALESCE((SELECT MIN(due_date) FROM documents WHERE contact_id=c.id AND status='posted' AND due_date IS NOT NULL),'—') FROM "
     "(SELECT contacts.*,COALESCE((SELECT SUM(debit-credit) FROM journal_lines WHERE contact_id=contacts.id),0) AS bal FROM contacts) c WHERE bal<>0", "smmj"},
    {"report-sales",
     "SELECT 'دوره جاری',"
     "COALESCE((SELECT SUM(credit-debit) FROM journal_lines l JOIN accounts a ON a.id=l.account_id WHERE a.code IN ('4100','4110')),0),"
     "COALESCE((SELECT SUM(total) FROM documents WHERE kind=2 AND status='posted'),0),"
     "COALESCE((SELECT SUM(credit-debit) FROM journal_lines l JOIN accounts a ON a.id=l.account_id WHERE a.code IN ('4100','4110')),0)-"
     "COALESCE((SELECT SUM(debit-credit) FROM journal_lines l JOIN accounts a ON a.id=l.account_id WHERE a.code='5100'),0)", "smmm"},
    {"report-stock",
     "SELECT p.name,COALESCE(SUM(b.qty_milli),0),CASE WHEN COALESCE(SUM(b.qty_milli),0)>0 THEN SUM(b.value)*1000/SUM(b.qty_milli) ELSE 0 END,COALESCE(SUM(b.value),0) "
     "FROM products p LEFT JOIN stock_balances b ON b.product_id=p.id WHERE p.is_service=0 GROUP BY p.id", "sqmm"},
    {"report-profit",
     "SELECT 'فروش خالص',COALESCE((SELECT SUM(credit-debit) FROM journal_lines l JOIN accounts a ON a.id=l.account_id WHERE a.code IN ('4100','4110')),0) "
     "UNION ALL SELECT 'بهای تمام‌شده',COALESCE((SELECT SUM(debit-credit) FROM journal_lines l JOIN accounts a ON a.id=l.account_id WHERE a.code='5100'),0) "
     "UNION ALL SELECT 'هزینه عملیاتی',COALESCE((SELECT SUM(debit-credit) FROM journal_lines l JOIN accounts a ON a.id=l.account_id WHERE a.code='5200'),0)", "sm"},
    {"report-balance",
     "SELECT grp,ABS(COALESCE(SUM(l.debit-l.credit),0)) FROM accounts a LEFT JOIN journal_lines l ON l.account_id=a.id GROUP BY grp", "sm"},
    {"report-trial",
     "SELECT a.name,MAX(COALESCE(SUM(l.debit-l.credit),0),0),MAX(-COALESCE(SUM(l.debit-l.credit),0),0) "
     "FROM accounts a LEFT JOIN journal_lines l ON l.account_id=a.id GROUP BY a.id HAVING SUM(l.debit-l.credit)<>0", "smm"},
    {"report-ledger",
     "SELECT j.date,a.name,l.debit,l.credit FROM journal_lines l JOIN journal_entries j ON j.id=l.journal_id "
     "JOIN accounts a ON a.id=l.account_id ORDER BY j.id DESC,l.id LIMIT 200", "jsmm"},
    {"report-cash",
     "SELECT CASE WHEN is_receipt THEN 'دریافت مشتری' ELSE 'پرداخت تأمین‌کننده' END,"
     "CASE WHEN is_receipt THEN SUM(amount) ELSE 0 END,CASE WHEN is_receipt THEN 0 ELSE SUM(amount) END "
     "FROM payments GROUP BY is_receipt", "smm"},
    {"report-returns",
     "SELECT p.name,l.qty_milli,COALESCE(d.note,'—'),l.line_total FROM document_lines l "
     "JOIN documents d ON d.id=l.document_id JOIN products p ON p.id=l.product_id "
     "WHERE d.kind IN (3,4) AND d.status='posted'", "sqsm"},
    {"backup",
     "SELECT (SELECT value FROM settings WHERE key='last_backup_path'),"
     "(SELECT value FROM settings WHERE key='last_backup_date'),'','سالم' "
     "WHERE EXISTS(SELECT 1 FROM settings WHERE key='last_backup_path')",
     "sjss"},
    {"audit", "SELECT at,actor,COALESCE((SELECT number FROM documents WHERE id=audit_logs.document_id),'—'),action,detail FROM audit_logs ORDER BY id DESC LIMIT 200", "sssss"},
    {"users", "SELECT username,role,CASE WHEN active THEN 'فعال' ELSE 'غیرفعال' END FROM users", "sss"},
    {"invoice-view",
     "SELECT p.name,l.qty_milli,l.unit_price,l.line_total FROM document_lines l JOIN products p ON p.id=l.product_id "
     "WHERE l.document_id=(SELECT id FROM documents WHERE kind=1 ORDER BY id DESC LIMIT 1)", "sqmm"},
};

static char *xstrdup(const char *s) {
    size_t n = strlen(s) + 1;
    char *p = malloc(n);
    if (p) memcpy(p, s, n);
    return p;
}
int hl_route_table(hl_db *db, const char *route_id, hl_table *out) {
    memset(out, 0, sizeof *out);
    const RouteQuery *q = NULL;
    for (size_t i = 0; i < sizeof QUERIES / sizeof QUERIES[0]; i++)
        if (strcmp(QUERIES[i].route, route_id) == 0) q = &QUERIES[i];
    if (!q) return hl_fail(db, HL_ERR_NOT_FOUND, "no table for route");
    char sqlbuf[1024];
    const char *sql = q->sql;
    if (!sql) {
        const char *where = strcmp(route_id, "sales") == 0 ? "WHERE d.kind IN (1,5) " :
                            strcmp(route_id, "purchases") == 0 ? "WHERE d.kind=2 " :
                            "WHERE d.kind IN (3,4) ";
        snprintf(sqlbuf, sizeof sqlbuf, "%s%sORDER BY d.id DESC", DOC_COLS, where);
        sql = sqlbuf;
    }
    sqlite3_stmt *st = hl_prep(db, sql);
    if (!st) return HL_ERR;
    int cols = sqlite3_column_count(st);
    int cap = 16, rows = 0;
    char **cells = malloc(sizeof(char *) * (size_t)cap * (size_t)cols);
    while (sqlite3_step(st) == SQLITE_ROW) {
        if (rows == cap) {
            cap *= 2;
            cells = realloc(cells, sizeof(char *) * (size_t)cap * (size_t)cols);
        }
        for (int c = 0; c < cols; c++) {
            char buf[256];
            char f = q->fmt && c < (int)strlen(q->fmt) ? q->fmt[c] : 's';
            if (sqlite3_column_type(st, c) == SQLITE_NULL) snprintf(buf, sizeof buf, "—");
            else if (f == 'm') hl_format_money(buf, sizeof buf, sqlite3_column_int64(st, c));
            else if (f == 'q') hl_format_qty(buf, sizeof buf, sqlite3_column_int64(st, c));
            else if (f == 'j') hl_fmt_date_fa(buf, sizeof buf, (const char *)sqlite3_column_text(st, c));
            else snprintf(buf, sizeof buf, "%s", (const char *)sqlite3_column_text(st, c));
            cells[rows * cols + c] = xstrdup(buf);
        }
        rows++;
    }
    sqlite3_finalize(st);
    out->cols = cols; out->rows = rows; out->cells = cells;
    return HL_OK;
}
void hl_table_free(hl_table *t) {
    if (!t || !t->cells) return;
    for (int i = 0; i < t->rows * t->cols; i++) free(t->cells[i]);
    free(t->cells);
    memset(t, 0, sizeof *t);
}
int hl_export_route_csv(hl_db *db, const char *route_id, const char *path) {
    hl_table t;
    int rc = hl_route_table(db, route_id, &t);
    if (rc) return rc;
    FILE *f = fopen(path, "wb");
    if (!f) { hl_table_free(&t); return hl_fail(db, HL_ERR, "cannot open export file"); }
    fputs("\xEF\xBB\xBF", f); /* UTF-8 BOM for spreadsheet apps */
    for (int r = 0; r < t.rows; r++) {
        for (int c = 0; c < t.cols; c++) {
            if (c) fputc(',', f);
            fprintf(f, "\"%s\"", t.cells[r * t.cols + c]);
        }
        fputc('\n', f);
    }
    fclose(f);
    hl_table_free(&t);
    return HL_OK;
}

int hl_chart_data(hl_db *db, hl_chart *out) {
    memset(out, 0, sizeof *out);
    static const char *JM[] = {"فروردین","اردیبهشت","خرداد","تیر","مرداد","شهریور",
                               "مهر","آبان","آذر","دی","بهمن","اسفند"};
    /* End month: current month, or latest document month if later. */
    char end_ym[16] = "";
    sqlite3_stmt *st = hl_prep(db,
        "SELECT MAX(x) FROM (SELECT strftime('%Y-%m','now') AS x "
        "UNION ALL SELECT substr(MAX(date),1,7) FROM documents WHERE status='posted')");
    if (!st) return HL_ERR;
    if (sqlite3_step(st) == SQLITE_ROW && sqlite3_column_text(st, 0))
        snprintf(end_ym, sizeof end_ym, "%s", (const char *)sqlite3_column_text(st, 0));
    sqlite3_finalize(st);
    int ey = 2026, em = 1;
    sscanf(end_ym, "%d-%d", &ey, &em);
    for (int i = 0; i < 6; i++) {
        int m = em - (5 - i), y = ey;
        while (m <= 0) { m += 12; y--; }
        char ym[16];
        snprintf(ym, sizeof ym, "%04d-%02d", y, m);
        int jy, jm, jd;
        greg_to_jalali(y, m, 15, &jy, &jm, &jd);
        (void)jy; (void)jd;
        snprintf(out->labels[i], sizeof out->labels[i], "%s", JM[(jm - 1 + 12) % 12]);
        /* net sales = sales - sale returns; net purchases likewise */
        const char *sql =
            "SELECT COALESCE(SUM(CASE WHEN kind=1 THEN total WHEN kind=3 THEN -total ELSE 0 END),0),"
            "COALESCE(SUM(CASE WHEN kind=2 THEN total WHEN kind=4 THEN -total ELSE 0 END),0) "
            "FROM documents WHERE status='posted' AND substr(date,1,7)=?1";
        st = hl_prep(db, sql);
        if (!st) return HL_ERR;
        sqlite3_bind_text(st, 1, ym, -1, SQLITE_TRANSIENT);
        if (sqlite3_step(st) == SQLITE_ROW) {
            out->sales[i] = sqlite3_column_int64(st, 0);
            out->purchases[i] = sqlite3_column_int64(st, 1);
        }
        sqlite3_finalize(st);
    }
    return HL_OK;
}
