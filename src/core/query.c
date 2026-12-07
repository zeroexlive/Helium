#include "internal.h"
#include "platform.h"
#include <time.h>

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
        "SELECT p.id,p.name,p.sale_price,p.purchase_price,COALESCE(SUM(b.qty_milli),0),p.sku,p.barcode "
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
        snprintf(out[n].sku, sizeof out[n].sku, "%s",
                 (const char *)sqlite3_column_text(st, 5));
        snprintf(out[n].barcode, sizeof out[n].barcode, "%s",
                 (const char *)sqlite3_column_text(st, 6));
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


/* Jalali -> Gregorian ISO. Inverse of greg_to_jalali above using the
 * same arithmetic calendar (jal_cal gives Farvardin 1 = March `march`
 * of gy and leap==0 for leap years). */
static void d2g(long jdn, int *gy, int *gm, int *gd) {
    long j = 4 * jdn + 139361631L;
    j = j + (4 * jdn + 183187720L) / 146097 * 3 / 4 * 4 - 3908;
    long i = (j % 1461) / 4 * 5 + 308;
    *gd = (int)((i % 153) / 5) + 1;
    *gm = (int)((i / 153) % 12) + 1;
    *gy = (int)(j / 1461) - 100100 + jdiv(8 - *gm, 6);
}
int hl_jalali_to_iso(const char *jalali, char *out, size_t cap) {
    if (!jalali || !out || cap < 11) return HL_ERR_VALIDATION;
    /* Normalize Persian/Arabic digits to Latin, keep separators. */
    char norm[64]; size_t o = 0;
    for (const unsigned char *p = (const unsigned char *)jalali; *p;) {
        unsigned cp; int len;
        if (*p < 0x80) { cp = *p; len = 1; }
        else if ((*p & 0xE0) == 0xC0) { cp = *p & 0x1F; len = 2; }
        else if ((*p & 0xF0) == 0xE0) { cp = *p & 0x0F; len = 3; }
        else { cp = *p & 0x07; len = 4; }
        for (int i = 1; i < len && p[i]; i++) cp = (cp << 6) | (p[i] & 0x3F);
        p += len;
        char c;
        if (cp >= '0' && cp <= '9') c = (char)cp;
        else if (cp >= 0x06F0 && cp <= 0x06F9) c = (char)('0' + cp - 0x06F0);
        else if (cp >= 0x0660 && cp <= 0x0669) c = (char)('0' + cp - 0x0660);
        else if (cp == '/' || cp == '-' || cp == '.') c = '/';
        else if (cp == ' ' || cp == 0x00A0) continue;
        else return HL_ERR_VALIDATION;
        if (o + 1 >= sizeof norm) return HL_ERR_VALIDATION;
        norm[o++] = c;
    }
    norm[o] = 0;
    int jy, jm, jd; char tail;
    if (sscanf(norm, "%d/%d/%d%c", &jy, &jm, &jd, &tail) != 3)
        return HL_ERR_VALIDATION;
    if (jy < 1000 || jy > 2000 || jm < 1 || jm > 12 || jd < 1)
        return HL_ERR_VALIDATION;
    int leap, gy, march;
    jal_cal(jy, &leap, &gy, &march);
    int month_days = jm <= 6 ? 31 : jm <= 11 ? 30 : (leap == 0 ? 30 : 29);
    if (jd > month_days) return HL_ERR_VALIDATION;
    long jdn = g2d(gy, 3, march) + (long)(jm - 1) * 31 -
               (jm / 7) * (jm - 7) + jd - 1;
    int y, m, d;
    d2g(jdn, &y, &m, &d);
    snprintf(out, cap, "%04d-%02d-%02d", y, m, d);
    return HL_OK;
}


/* --- Jalali timestamps -------------------------------------------------
 * Every document/payment/audit event stores BOTH the canonical UTC
 * timestamp (ordering) and the Jalali timestamp text
 * "YYYY/MM/DD HH:MM:SS" (zero-padded, Latin digits) converted in the
 * host/local timezone at creation (or migration backfill). Display
 * converts the stored digits to Persian digits. */
static int64_t days_from_civil(int y, int m, int d) {
    y -= m <= 2;
    int era = (y >= 0 ? y : y - 399) / 400;
    unsigned yoe = (unsigned)(y - era * 400);
    unsigned doy = (153u * (unsigned)(m + (m > 2 ? -3 : 9)) + 2u) / 5u +
                   (unsigned)d - 1u;
    unsigned doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;
    return (int64_t)era * 146097 + (int64_t)doe - 719468;
}
int hl_utc_to_jalali_timestamp(const char *utc, char *out, size_t cap) {
    if (!utc || !out || cap < 20) return HL_ERR_VALIDATION;
    int gy, gm, gd, hh, mm, ss;
    char tail;
    if (sscanf(utc, "%4d-%2d-%2d %2d:%2d:%2d%c",
               &gy, &gm, &gd, &hh, &mm, &ss, &tail) != 6 ||
        gy < 1900 || gy > 2200 || gm < 1 || gm > 12 || gd < 1 || gd > 31 ||
        hh < 0 || hh > 23 || mm < 0 || mm > 59 || ss < 0 || ss > 60)
        return HL_ERR_VALIDATION;
    int64_t epoch = days_from_civil(gy, gm, gd) * 86400 +
                    hh * 3600 + mm * 60 + ss;
    time_t t = (time_t)epoch;
    struct tm lt;
    hl_plat_localtime(&t, &lt);
    int jy, jm, jd;
    greg_to_jalali(lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday,
                   &jy, &jm, &jd);
    snprintf(out, cap, "%04d/%02d/%02d %02d:%02d:%02d",
             jy, jm, jd, lt.tm_hour, lt.tm_min, lt.tm_sec);
    return HL_OK;
}
void hl_fmt_jalali_timestamp_fa(char *buf, size_t cap, const char *jalali) {
    if (!cap) return;
    if (!jalali || !*jalali) { snprintf(buf, cap, "—"); return; }
    static const char *FA[] = {"۰","۱","۲","۳","۴","۵","۶","۷","۸","۹"};
    /* LRI..PDI isolate keeps date before time inside RTL text. */
    size_t o = 0;
    if (cap > 7) { memcpy(buf, "\xe2\x81\xa6", 3); o = 3; }
    for (const char *p = jalali; *p && o + 6 < cap; p++) {
        if (*p >= '0' && *p <= '9') { memcpy(buf + o, FA[*p - '0'], 2); o += 2; }
        else buf[o++] = *p;
    }
    if (o >= 3 && o + 3 < cap) { memcpy(buf + o, "\xe2\x81\xa9", 3); o += 3; }
    buf[o] = 0;
}
void hl_now_timestamps(char *utc, size_t ucap, char *jalali, size_t jcap) {
    time_t t = time(NULL);
    struct tm gt;
    hl_plat_gmtime(&t, &gt);
    snprintf(utc, ucap, "%04d-%02d-%02d %02d:%02d:%02d",
             gt.tm_year + 1900, gt.tm_mon + 1, gt.tm_mday,
             gt.tm_hour, gt.tm_min, gt.tm_sec);
    if (hl_utc_to_jalali_timestamp(utc, jalali, jcap) != HL_OK && jcap)
        jalali[0] = 0;
}

typedef struct { const char *route; const char *sql; const char *fmt; } RouteQuery;
static const char *DOC_COLS =
    "SELECT d.number,d.date,COALESCE(c.name,'—'),d.total,"
    "d.total-d.immediate_paid_amount-COALESCE((SELECT SUM(amount) FROM payment_allocations WHERE document_id=d.id),0),"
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
     "SELECT sku,barcode,name,unit,COALESCE((SELECT SUM(qty_milli) FROM stock_balances WHERE product_id=products.id),0),sale_price,"
     "CASE WHEN is_service THEN 'خدمت' WHEN COALESCE((SELECT SUM(qty_milli) FROM stock_balances WHERE product_id=products.id),0)<=0 THEN 'ناموجود' "
     "WHEN COALESCE((SELECT SUM(qty_milli) FROM stock_balances WHERE product_id=products.id),0)<=low_stock_milli THEN 'کمبود' ELSE 'موجود' END "
     "FROM products ORDER BY id", "ssssqms"},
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
    /* Report queries bind ?1=from_iso ?2=to_iso ('' = open bound).
     * Period reports filter in [from,to]; snapshot reports are
     * as-of to_iso. See hl_report_table. */
    {"report-contacts",
     "SELECT c.name,MAX(bal,0),MAX(-bal,0),COALESCE((SELECT MIN(due_date) FROM documents WHERE contact_id=c.id AND status='posted' AND due_date IS NOT NULL AND (?2='' OR date<=?2)),'—') FROM "
     "(SELECT contacts.*,COALESCE((SELECT SUM(l.debit-l.credit) FROM journal_lines l JOIN journal_entries j ON j.id=l.journal_id WHERE l.contact_id=contacts.id AND (?2='' OR j.date<=?2)),0) AS bal FROM contacts) c WHERE bal<>0", "smmj"},
    {"report-sales",
     "SELECT 'دوره انتخاب‌شده',"
     "COALESCE((SELECT SUM(l.credit-l.debit) FROM journal_lines l JOIN journal_entries j ON j.id=l.journal_id JOIN accounts a ON a.id=l.account_id WHERE a.code IN ('4100','4110') AND (?1='' OR j.date>=?1) AND (?2='' OR j.date<=?2)),0),"
     "COALESCE((SELECT SUM(total) FROM documents WHERE kind=2 AND status='posted' AND (?1='' OR date>=?1) AND (?2='' OR date<=?2)),0),"
     "COALESCE((SELECT SUM(l.credit-l.debit) FROM journal_lines l JOIN journal_entries j ON j.id=l.journal_id JOIN accounts a ON a.id=l.account_id WHERE a.code IN ('4100','4110') AND (?1='' OR j.date>=?1) AND (?2='' OR j.date<=?2)),0)-"
     "COALESCE((SELECT SUM(l.debit-l.credit) FROM journal_lines l JOIN journal_entries j ON j.id=l.journal_id JOIN accounts a ON a.id=l.account_id WHERE a.code='5100' AND (?1='' OR j.date>=?1) AND (?2='' OR j.date<=?2)),0)", "smmm"},
    {"report-stock",
     "SELECT p.name,COALESCE(SUM(m.qty_delta_milli),0),CASE WHEN COALESCE(SUM(m.qty_delta_milli),0)>0 THEN SUM(m.value_delta)*1000/SUM(m.qty_delta_milli) ELSE 0 END,COALESCE(SUM(m.value_delta),0) "
     "FROM products p LEFT JOIN stock_movements m ON m.product_id=p.id AND (?2='' OR m.date<=?2) WHERE p.is_service=0 GROUP BY p.id", "sqmm"},
    {"report-profit",
     "SELECT 'فروش خالص',COALESCE((SELECT SUM(l.credit-l.debit) FROM journal_lines l JOIN journal_entries j ON j.id=l.journal_id JOIN accounts a ON a.id=l.account_id WHERE a.code IN ('4100','4110') AND (?1='' OR j.date>=?1) AND (?2='' OR j.date<=?2)),0) "
     "UNION ALL SELECT 'بهای تمام‌شده',COALESCE((SELECT SUM(l.debit-l.credit) FROM journal_lines l JOIN journal_entries j ON j.id=l.journal_id JOIN accounts a ON a.id=l.account_id WHERE a.code='5100' AND (?1='' OR j.date>=?1) AND (?2='' OR j.date<=?2)),0) "
     "UNION ALL SELECT 'هزینه عملیاتی',COALESCE((SELECT SUM(l.debit-l.credit) FROM journal_lines l JOIN journal_entries j ON j.id=l.journal_id JOIN accounts a ON a.id=l.account_id WHERE a.code='5200' AND (?1='' OR j.date>=?1) AND (?2='' OR j.date<=?2)),0)", "sm"},
    {"report-balance",
     "SELECT grp,ABS(COALESCE(SUM(l.debit-l.credit),0)) FROM accounts a LEFT JOIN "
     "(SELECT l.account_id,l.debit,l.credit FROM journal_lines l JOIN journal_entries j ON j.id=l.journal_id WHERE (?2='' OR j.date<=?2)) l "
     "ON l.account_id=a.id GROUP BY grp", "sm"},
    {"report-trial",
     "SELECT a.name,MAX(COALESCE(SUM(l.debit-l.credit),0),0),MAX(-COALESCE(SUM(l.debit-l.credit),0),0) "
     "FROM accounts a LEFT JOIN "
     "(SELECT l.account_id,l.debit,l.credit FROM journal_lines l JOIN journal_entries j ON j.id=l.journal_id WHERE (?2='' OR j.date<=?2)) l "
     "ON l.account_id=a.id GROUP BY a.id HAVING SUM(l.debit-l.credit)<>0", "smm"},
    {"report-ledger",
     "SELECT j.date,a.name,l.debit,l.credit FROM journal_lines l JOIN journal_entries j ON j.id=l.journal_id "
     "JOIN accounts a ON a.id=l.account_id WHERE (?1='' OR j.date>=?1) AND (?2='' OR j.date<=?2) ORDER BY j.id DESC,l.id", "jsmm"},
    {"report-cash",
     "SELECT CASE WHEN is_receipt THEN 'دریافت مشتری' ELSE 'پرداخت تأمین‌کننده' END,"
     "CASE WHEN is_receipt THEN SUM(amount) ELSE 0 END,CASE WHEN is_receipt THEN 0 ELSE SUM(amount) END "
     "FROM payments WHERE (?1='' OR date>=?1) AND (?2='' OR date<=?2) GROUP BY is_receipt", "smm"},
    {"report-returns",
     "SELECT p.name,l.qty_milli,COALESCE(d.note,'—'),l.line_total FROM document_lines l "
     "JOIN documents d ON d.id=l.document_id JOIN products p ON p.id=l.product_id "
     "WHERE d.kind IN (3,4) AND d.status='posted' AND (?1='' OR d.date>=?1) AND (?2='' OR d.date<=?2)", "sqsm"},
    {"backup",
     "SELECT (SELECT value FROM settings WHERE key='last_backup_path'),"
     "(SELECT value FROM settings WHERE key='last_backup_date'),'','سالم' "
     "WHERE EXISTS(SELECT 1 FROM settings WHERE key='last_backup_path')",
     "sjss"},
    {"audit", "SELECT at_jalali,actor,COALESCE((SELECT number FROM documents WHERE id=audit_logs.document_id),'—'),action,detail FROM audit_logs ORDER BY id DESC LIMIT 200", "tssss"},
    {"users", "SELECT COALESCE(NULLIF(display_name,''),username),username,CASE role WHEN 'owner' THEN 'مالک' WHEN 'accountant' THEN 'حسابدار' WHEN 'viewer' THEN 'مشاهده‌گر' ELSE role END,CASE WHEN active THEN 'فعال' ELSE 'غیرفعال' END,CASE WHEN LENGTH(password_hash)>0 THEN 'محافظت‌شده' ELSE 'بدون رمز' END FROM users ORDER BY id", "sssss"},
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
static const RouteQuery *find_query(const char *route_id) {
    for (size_t i = 0; i < sizeof QUERIES / sizeof QUERIES[0]; i++)
        if (strcmp(QUERIES[i].route, route_id) == 0) return &QUERIES[i];
    return NULL;
}
static int is_report_route(const char *route_id) {
    return route_id && strncmp(route_id, "report-", 7) == 0 &&
           find_query(route_id) != NULL;
}
int hl_report_is_snapshot(const char *route_id) {
    if (!route_id) return 0;
    return !strcmp(route_id, "report-contacts") ||
           !strcmp(route_id, "report-stock") ||
           !strcmp(route_id, "report-balance") ||
           !strcmp(route_id, "report-trial");
}
static int valid_iso_date(const char *s) {
    if (!s || strlen(s) != 10 || s[4] != '-' || s[7] != '-') return 0;
    for (int i = 0; i < 10; i++)
        if (i != 4 && i != 7 && (s[i] < '0' || s[i] > '9')) return 0;
    int y = atoi(s), m = atoi(s + 5), d = atoi(s + 8);
    if (y < 1900 || y > 2200 || m < 1 || m > 12 || d < 1) return 0;
    static const int mdays[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    int maxd = mdays[m - 1] +
        (m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0) ? 1 : 0);
    return d <= maxd;
}
static int run_query_table(hl_db *db, const RouteQuery *q, const char *sql,
                           const char *from_iso, const char *to_iso,
                           hl_table *out) {
    memset(out, 0, sizeof *out);
    sqlite3_stmt *st = hl_prep(db, sql);
    if (!st) return HL_ERR;
    if (from_iso) sqlite3_bind_text(st, 1, from_iso, -1, SQLITE_TRANSIENT);
    if (to_iso) sqlite3_bind_text(st, 2, to_iso, -1, SQLITE_TRANSIENT);
    int cols = sqlite3_column_count(st);
    int cap = 16, rows = 0;
    char **cells = malloc(sizeof(char *) * (size_t)cap * (size_t)cols);
    if (!cells) { sqlite3_finalize(st); return HL_ERR; }
    while (sqlite3_step(st) == SQLITE_ROW) {
        if (rows == cap) {
            cap *= 2;
            char **grown = realloc(cells, sizeof(char *) * (size_t)cap * (size_t)cols);
            if (!grown) { sqlite3_finalize(st); return HL_ERR; }
            cells = grown;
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
int hl_report_table(hl_db *db, const char *route_id, const char *from_iso,
                    const char *to_iso, hl_table *out) {
    memset(out, 0, sizeof *out);
    if (!is_report_route(route_id))
        return hl_fail(db, HL_ERR_NOT_FOUND, "not a report route");
    const char *from = from_iso ? from_iso : "";
    const char *to = to_iso ? to_iso : "";
    if ((from[0] && !valid_iso_date(from)) || (to[0] && !valid_iso_date(to)))
        return hl_fail(db, HL_ERR_VALIDATION, "invalid report date");
    if (from[0] && to[0] && strcmp(from, to) > 0)
        return hl_fail(db, HL_ERR_VALIDATION,
                       "report range start is after end");
    const RouteQuery *q = find_query(route_id);
    return run_query_table(db, q, q->sql, from, to, out);
}
int hl_route_table(hl_db *db, const char *route_id, hl_table *out) {
    memset(out, 0, sizeof *out);
    if (is_report_route(route_id))
        return hl_report_table(db, route_id, "", "", out);
    const RouteQuery *q = find_query(route_id);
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
    return run_query_table(db, q, sql, NULL, NULL, out);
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

/* --- Approved dashboard home aggregates (New Layouts v2) --- */
static void iso_add_days(const char *iso, int days, char *out, size_t cap) {
    int y = 2026, m = 1, d = 1;
    sscanf(iso, "%d-%d-%d", &y, &m, &d);
    struct tm tmv;
    memset(&tmv, 0, sizeof tmv);
    tmv.tm_year = y - 1900; tmv.tm_mon = m - 1; tmv.tm_mday = d + days;
    tmv.tm_hour = 12;
    mktime(&tmv);
    char tmp[32];
    snprintf(tmp, sizeof tmp, "%04d-%02d-%02d", tmv.tm_year + 1900,
             tmv.tm_mon + 1, tmv.tm_mday);
    size_t n = strlen(tmp);
    if (n >= cap) n = cap - 1;
    memcpy(out, tmp, n);
    out[n] = 0;
}
static hl_money dash_scalar(hl_db *db, const char *sql, const char *a,
                            const char *b) {
    sqlite3_stmt *st = hl_prep(db, sql);
    hl_money v = 0;
    if (!st) return 0;
    if (a) sqlite3_bind_text(st, 1, a, -1, SQLITE_TRANSIENT);
    if (b) sqlite3_bind_text(st, 2, b, -1, SQLITE_TRANSIENT);
    if (sqlite3_step(st) == SQLITE_ROW) v = sqlite3_column_int64(st, 0);
    sqlite3_finalize(st);
    return v;
}
static const char *dash_kind_fa(int kind) {
    switch (kind) {
    case HL_DOC_SALE: return "فاکتور فروش";
    case HL_DOC_PURCHASE: return "فاکتور خرید";
    case HL_DOC_RETURN_SALE: return "مرجوعی فروش";
    case HL_DOC_RETURN_PURCHASE: return "مرجوعی خرید";
    case HL_DOC_QUOTATION: return "پیش‌فاکتور";
    case HL_DOC_PAYMENT: return "دریافت/پرداخت";
    case HL_DOC_EXPENSE: return "هزینه/درآمد";
    case HL_DOC_TRANSFER_CASH: return "انتقال وجه";
    case HL_DOC_CHEQUE: return "چک";
    default: return "سند";
    }
}
int hl_dashboard_home_data(hl_db *db, int range_mode, hl_dashboard_home *out) {
    if (!out) return HL_ERR_VALIDATION;
    memset(out, 0, sizeof *out);
    time_t now = time(NULL);
    struct tm lt;
    hl_plat_localtime(&now, &lt);
    char today[16], yesterday[16], today_tmp[32];
    snprintf(today_tmp, sizeof today_tmp, "%04d-%02d-%02d",
             lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday);
    memcpy(today, today_tmp, 11);
    today[11] = 0;
    iso_add_days(today, -1, yesterday, sizeof yesterday);
    int jy, jm, jd;
    greg_to_jalali(lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday, &jy, &jm, &jd);
    char jbuf[32];
    switch (range_mode) {
    case HL_DASH_RANGE_30D:
        iso_add_days(today, -29, out->range_from, sizeof out->range_from);
        snprintf(out->range_to, sizeof out->range_to, "%s", today);
        break;
    case HL_DASH_RANGE_TODAY:
        snprintf(out->range_from, sizeof out->range_from, "%s", today);
        snprintf(out->range_to, sizeof out->range_to, "%s", today);
        break;
    case HL_DASH_RANGE_YEAR:
        snprintf(jbuf, sizeof jbuf, "%04d/01/01", jy);
        hl_jalali_to_iso(jbuf, out->range_from, sizeof out->range_from);
        snprintf(jbuf, sizeof jbuf, "%04d/12/%d", jy,
                 29); /* Esfand 29 always exists */
        hl_jalali_to_iso(jbuf, out->range_to, sizeof out->range_to);
        /* extend to Esfand 30 in leap years when valid */
        snprintf(jbuf, sizeof jbuf, "%04d/12/30", jy);
        hl_jalali_to_iso(jbuf, out->range_to, sizeof out->range_to);
        break;
    default: /* current Jalali month */
        snprintf(jbuf, sizeof jbuf, "%04d/%02d/01", jy, jm);
        hl_jalali_to_iso(jbuf, out->range_from, sizeof out->range_from);
        int mdays = jm <= 6 ? 31 : jm <= 11 ? 30 : 29;
        snprintf(jbuf, sizeof jbuf, "%04d/%02d/%02d", jy, jm, mdays);
        hl_jalali_to_iso(jbuf, out->range_to, sizeof out->range_to);
        if (jm == 12) {
            snprintf(jbuf, sizeof jbuf, "%04d/12/30", jy);
            hl_jalali_to_iso(jbuf, out->range_to, sizeof out->range_to);
        }
        break;
    }
    /* Sales (posted sales minus sale returns) per day. */
    const char *sales_sql =
        "SELECT COALESCE(SUM(CASE WHEN kind=1 THEN total "
        "WHEN kind=3 THEN -total ELSE 0 END),0) FROM documents "
        "WHERE status='posted' AND date=?1";
    /* Cash in/out from cash-account journal lines, excluding internal
     * transfers and opening balances. */
    const char *in_sql =
        "SELECT COALESCE(SUM(l.debit),0) FROM journal_lines l "
        "JOIN journal_entries j ON j.id=l.journal_id "
        "LEFT JOIN documents d ON d.id=j.document_id "
        "WHERE l.cash_account_id IS NOT NULL AND j.date=?1 "
        "AND COALESCE(d.kind,0) NOT IN (8,12)";
    const char *out_sql =
        "SELECT COALESCE(SUM(l.credit),0) FROM journal_lines l "
        "JOIN journal_entries j ON j.id=l.journal_id "
        "LEFT JOIN documents d ON d.id=j.document_id "
        "WHERE l.cash_account_id IS NOT NULL AND j.date=?1 "
        "AND COALESCE(d.kind,0) NOT IN (8,12)";
    out->sales_today = dash_scalar(db, sales_sql, today, NULL);
    out->sales_yesterday = dash_scalar(db, sales_sql, yesterday, NULL);
    out->cash_in_today = dash_scalar(db, in_sql, today, NULL);
    out->cash_in_yesterday = dash_scalar(db, in_sql, yesterday, NULL);
    out->cash_out_today = dash_scalar(db, out_sql, today, NULL);
    out->cash_out_yesterday = dash_scalar(db, out_sql, yesterday, NULL);
    for (int i = 0; i < 14; i++) {
        char day[16];
        iso_add_days(today, i - 13, day, sizeof day);
        out->spark_sales[i] = dash_scalar(db, sales_sql, day, NULL);
        out->spark_in[i] = dash_scalar(db, in_sql, day, NULL);
        out->spark_out[i] = dash_scalar(db, out_sql, day, NULL);
    }
    /* Last seven months: sales bars + net-profit line. */
    static const char *JM[] = {"فروردین","اردیبهشت","خرداد","تیر","مرداد","شهریور",
                               "مهر","آبان","آذر","دی","بهمن","اسفند"};
    int ey = lt.tm_year + 1900, em = lt.tm_mon + 1;
    for (int i = 0; i < 7; i++) {
        int m = em - (6 - i), y = ey;
        while (m <= 0) { m += 12; y--; }
        char ym[16];
        snprintf(ym, sizeof ym, "%04d-%02d", y, m);
        int jy2, jm2, jd2;
        greg_to_jalali(y, m, 15, &jy2, &jm2, &jd2);
        (void)jy2; (void)jd2;
        snprintf(out->month_labels[i], sizeof out->month_labels[i], "%s",
                 JM[(jm2 - 1 + 12) % 12]);
        out->month_sales[i] = dash_scalar(db,
            "SELECT COALESCE(SUM(CASE WHEN kind=1 THEN total "
            "WHEN kind=3 THEN -total ELSE 0 END),0) FROM documents "
            "WHERE status='posted' AND substr(date,1,7)=?1", ym, NULL);
        hl_money revenue = dash_scalar(db,
            "SELECT COALESCE(SUM(CASE WHEN kind=1 THEN total-tax "
            "WHEN kind=3 THEN -(total-tax) ELSE 0 END),0) FROM documents "
            "WHERE status='posted' AND substr(date,1,7)=?1", ym, NULL);
        hl_money cogs = dash_scalar(db,
            "SELECT COALESCE(SUM(CASE WHEN d.kind=1 THEN l.cost_total "
            "WHEN d.kind=3 THEN -l.cost_total ELSE 0 END),0) "
            "FROM document_lines l JOIN documents d ON d.id=l.document_id "
            "WHERE d.status='posted' AND substr(d.date,1,7)=?1", ym, NULL);
        hl_money opex = dash_scalar(db,
            "SELECT COALESCE(SUM(l.debit-l.credit),0) FROM journal_lines l "
            "JOIN journal_entries j ON j.id=l.journal_id "
            "JOIN accounts a ON a.id=l.account_id "
            "WHERE a.code='5200' AND substr(j.date,1,7)=?1", ym, NULL);
        hl_money other = dash_scalar(db,
            "SELECT COALESCE(SUM(l.credit-l.debit),0) FROM journal_lines l "
            "JOIN journal_entries j ON j.id=l.journal_id "
            "JOIN accounts a ON a.id=l.account_id "
            "WHERE a.code='4200' AND substr(j.date,1,7)=?1", ym, NULL);
        out->month_profit[i] = revenue - cogs - opex + other;
    }
    /* Expense categories in range (expense docs only, via 5200 debit). */
    out->expense_total = dash_scalar(db,
        "SELECT COALESCE(SUM(d.total),0) FROM documents d "
        "WHERE d.kind=7 AND d.status='posted' AND d.date BETWEEN ?1 AND ?2 "
        "AND EXISTS (SELECT 1 FROM journal_entries j "
        "JOIN journal_lines l ON l.journal_id=j.id "
        "JOIN accounts a ON a.id=l.account_id "
        "WHERE j.document_id=d.id AND a.code='5200' AND l.debit>0)",
        out->range_from, out->range_to);
    {
        sqlite3_stmt *st = hl_prep(db,
            "SELECT CASE WHEN TRIM(d.note)='' THEN 'بدون دسته‌بندی' "
            "ELSE d.note END, SUM(d.total) FROM documents d "
            "WHERE d.kind=7 AND d.status='posted' "
            "AND d.date BETWEEN ?1 AND ?2 "
            "AND EXISTS (SELECT 1 FROM journal_entries j "
            "JOIN journal_lines l ON l.journal_id=j.id "
            "JOIN accounts a ON a.id=l.account_id "
            "WHERE j.document_id=d.id AND a.code='5200' AND l.debit>0) "
            "GROUP BY 1 ORDER BY 2 DESC LIMIT 8");
        if (st) {
            sqlite3_bind_text(st, 1, out->range_from, -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(st, 2, out->range_to, -1, SQLITE_TRANSIENT);
            while (sqlite3_step(st) == SQLITE_ROW && out->expense_count < 8) {
                int i = out->expense_count++;
                snprintf(out->expense_labels[i],
                         sizeof out->expense_labels[i], "%s",
                         (const char *)sqlite3_column_text(st, 0));
                out->expense_amounts[i] = sqlite3_column_int64(st, 1);
            }
            sqlite3_finalize(st);
        }
    }
    /* Cash/bank accounts with real balances. */
    {
        sqlite3_stmt *st = hl_prep(db,
            "SELECT c.name, c.kind, COALESCE(SUM(l.debit-l.credit),0) "
            "FROM cash_accounts c LEFT JOIN journal_lines l "
            "ON l.cash_account_id=c.id WHERE c.active=1 "
            "GROUP BY c.id ORDER BY c.id LIMIT 6");
        if (st) {
            while (sqlite3_step(st) == SQLITE_ROW && out->account_count < 6) {
                int i = out->account_count++;
                snprintf(out->account_names[i],
                         sizeof out->account_names[i], "%s",
                         (const char *)sqlite3_column_text(st, 0));
                snprintf(out->account_kinds[i],
                         sizeof out->account_kinds[i], "%s",
                         (const char *)sqlite3_column_text(st, 1));
                out->account_balances[i] = sqlite3_column_int64(st, 2);
            }
            sqlite3_finalize(st);
        }
    }
    /* Latest transactions in range. */
    {
        sqlite3_stmt *st = hl_prep(db,
            "SELECT d.id, d.kind, d.number, d.date, d.total, d.note, "
            "COALESCE(c.name,''), "
            "COALESCE((SELECT p.is_receipt FROM payments p "
            "WHERE p.document_id=d.id LIMIT 1),-1), "
            "COALESCE((SELECT SUM(l.debit) FROM journal_entries j "
            "JOIN journal_lines l ON l.journal_id=j.id "
            "WHERE j.document_id=d.id AND l.cash_account_id IS NOT NULL),0) "
            "FROM documents d LEFT JOIN contacts c ON c.id=d.contact_id "
            "WHERE d.status='posted' AND d.kind IN (1,2,3,4,6,7) "
            "AND d.date BETWEEN ?1 AND ?2 "
            "ORDER BY d.date DESC, d.id DESC LIMIT 8");
        if (st) {
            sqlite3_bind_text(st, 1, out->range_from, -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(st, 2, out->range_to, -1, SQLITE_TRANSIENT);
            while (sqlite3_step(st) == SQLITE_ROW && out->txn_count < 8) {
                int i = out->txn_count++;
                int kind = sqlite3_column_int(st, 1);
                const char *number = (const char *)sqlite3_column_text(st, 2);
                const char *note = (const char *)sqlite3_column_text(st, 5);
                const char *contact = (const char *)sqlite3_column_text(st, 6);
                int is_receipt = sqlite3_column_int(st, 7);
                hl_money cash_debit = sqlite3_column_int64(st, 8);
                out->txn_doc_ids[i] = sqlite3_column_int64(st, 0);
                snprintf(out->txn_dates[i], sizeof out->txn_dates[i], "%s",
                         (const char *)sqlite3_column_text(st, 3));
                out->txn_amounts[i] = sqlite3_column_int64(st, 4);
                out->txn_dirs[i] =
                    kind == HL_DOC_SALE || kind == HL_DOC_RETURN_PURCHASE ? 1 :
                    kind == HL_DOC_PURCHASE || kind == HL_DOC_RETURN_SALE ? -1 :
                    kind == HL_DOC_PAYMENT ? (is_receipt == 1 ? 1 : -1) :
                    cash_debit > 0 ? 1 : -1;
                if (kind == HL_DOC_EXPENSE && note && note[0])
                    snprintf(out->txn_descs[i], sizeof out->txn_descs[i],
                             "%s · %s", cash_debit > 0 ? "درآمد" : "هزینه",
                             note);
                else if (contact && contact[0])
                    snprintf(out->txn_descs[i], sizeof out->txn_descs[i],
                             "%s %s · %s", dash_kind_fa(kind),
                             number ? number : "", contact);
                else
                    snprintf(out->txn_descs[i], sizeof out->txn_descs[i],
                             "%s %s", dash_kind_fa(kind),
                             number ? number : "");
            }
            sqlite3_finalize(st);
        }
    }
    /* Recent financial activity (latest documents, Jalali time). */
    {
        sqlite3_stmt *st = hl_prep(db,
            "SELECT d.id, d.kind, d.number, d.status, "
            "COALESCE(c.name,''), d.created_at_jalali "
            "FROM documents d LEFT JOIN contacts c ON c.id=d.contact_id "
            "ORDER BY d.id DESC LIMIT 6");
        if (st) {
            while (sqlite3_step(st) == SQLITE_ROW && out->activity_count < 6) {
                int i = out->activity_count++;
                int kind = sqlite3_column_int(st, 1);
                const char *number = (const char *)sqlite3_column_text(st, 2);
                const char *status = (const char *)sqlite3_column_text(st, 3);
                const char *contact = (const char *)sqlite3_column_text(st, 4);
                out->activity_doc_ids[i] = sqlite3_column_int64(st, 0);
                snprintf(out->activity_times[i],
                         sizeof out->activity_times[i], "%s",
                         (const char *)sqlite3_column_text(st, 5));
                snprintf(out->activity_descs[i],
                         sizeof out->activity_descs[i], "%s %s%s%s%s",
                         dash_kind_fa(kind), number ? number : "",
                         contact && contact[0] ? " · " : "",
                         contact ? contact : "",
                         status && !strcmp(status, "draft") ? " (پیش‌نویس)" :
                         status && !strcmp(status, "voided") ? " (ابطال‌شده)" : "");
            }
            sqlite3_finalize(st);
        }
    }
    return HL_OK;
}
