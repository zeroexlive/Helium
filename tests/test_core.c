#include "helium.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#include <sqlite3.h>
int hl_license_activate_for_test(hl_db *db, int64_t seconds);

static hl_db *fresh(void) {
    char err[256] = "";
    hl_db *db = hl_open(":memory:", err, sizeof err);
    if (!db) { fprintf(stderr, "open: %s\n", err); exit(1); }
    return db;
}
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL %s:%d %s (%s)\n", __FILE__, __LINE__, #x, hl_last_error(db)); return 1; } } while (0)

static int acceptance(void) {
    hl_db *db = fresh();
    int64_t contact, product, wh, cash, doc;
    CHECK(hl_create_contact(db, "1001", "مشتری تست", "customer", "000", 0, &contact) == HL_OK);
    CHECK(hl_create_product(db, "SKU-01", "کالا", "عدد", 0, 60000, 100000, 0, &product) == HL_OK);
    CHECK(hl_create_warehouse(db, "W01", "انبار اصلی", &wh) == HL_OK);
    CHECK(hl_create_cash_account(db, "بانک تست", "bank", &cash) == HL_OK);
    /* Opening 100 @ 60,000 */
    CHECK(hl_opening_stock(db, product, wh, 100000, 60000, "2026-01-01", &doc) == HL_OK);
    /* Sale 5 @ 100,000 */
    hl_line ln = {product, 5000, 100000, 0};
    hl_invoice sale = {.kind = HL_DOC_SALE, .contact_id = contact, .warehouse_id = wh,
        .date = "2026-01-02", .idempotency_key = "sale-1", .lines = &ln, .line_count = 1};
    int64_t sale_id;
    CHECK(hl_post_invoice(db, &sale, &sale_id) == HL_OK);
    /* Duplicate posting: same idempotency key, no double effect. */
    int64_t dup_id;
    CHECK(hl_post_invoice(db, &sale, &dup_id) == HL_OK_DUPLICATE && dup_id == sale_id);
    /* Receipt 100,000 */
    CHECK(hl_post_payment(db, 1, contact, cash, 100000, "2026-01-03", sale_id, "pay-1", &doc) == HL_OK);
    /* Over-allocation rejected */
    CHECK(hl_post_payment(db, 1, contact, cash, 999999, "2026-01-03", sale_id, "pay-2", &doc) == HL_ERR_OVER_ALLOCATION);
    /* Return 2 at original price/cost */
    hl_line rl = {product, 2000, 100000, 0};
    hl_invoice ret = {.kind = HL_DOC_RETURN_SALE, .contact_id = contact, .warehouse_id = wh,
        .date = "2026-01-04", .original_document_id = sale_id,
        .idempotency_key = "ret-1", .lines = &rl, .line_count = 1};
    CHECK(hl_post_invoice(db, &ret, &doc) == HL_OK);
    /* Over-return rejected (only 3 remain eligible) */
    hl_line rl2 = {product, 4000, 100000, 0};
    hl_invoice ret2 = ret; ret2.lines = &rl2; ret2.idempotency_key = "ret-2";
    CHECK(hl_post_invoice(db, &ret2, &doc) == HL_ERR_OVER_RETURN);

    hl_qty qty; hl_money value, bal, net, cogs; int balanced;
    CHECK(hl_stock(db, product, wh, &qty, &value) == HL_OK);
    CHECK(qty == 97000);                 /* inventory 97 */
    CHECK(value == 5820000);             /* stock value */
    CHECK(hl_contact_balance(db, contact, &bal) == HL_OK && bal == 200000);
    CHECK(hl_net_sales(db, &net) == HL_OK && net == 300000);
    CHECK(hl_cogs(db, &cogs) == HL_OK && cogs == 180000);
    CHECK(net - cogs == 120000);         /* gross profit */
    CHECK(hl_journals_balanced(db, &balanced) == HL_OK && balanced);
    hl_close(db);
    printf("acceptance ok\n");
    return 0;
}
static int negative_and_rollback(void) {
    hl_db *db = fresh();
    int64_t contact, p1, p2, wh, doc;
    CHECK(hl_create_contact(db, "1", "مشتری", "customer", "", 0, &contact) == HL_OK);
    CHECK(hl_create_product(db, "A", "الف", "عدد", 0, 100, 200, 0, &p1) == HL_OK);
    CHECK(hl_create_product(db, "B", "ب", "عدد", 0, 100, 200, 0, &p2) == HL_OK);
    CHECK(hl_create_warehouse(db, "W", "اصلی", &wh) == HL_OK);
    CHECK(hl_opening_stock(db, p1, wh, 10000, 100, "2026-01-01", &doc) == HL_OK);
    CHECK(hl_opening_stock(db, p2, wh, 1000, 100, "2026-01-01", &doc) == HL_OK);
    /* Second line exceeds stock: whole invoice must roll back. */
    hl_line lines[2] = {{p1, 5000, 200, 0}, {p2, 5000, 200, 0}};
    hl_invoice sale = {.kind = HL_DOC_SALE, .contact_id = contact, .warehouse_id = wh,
        .date = "2026-01-02", .lines = lines, .line_count = 2};
    CHECK(hl_post_invoice(db, &sale, &doc) == HL_ERR_NEGATIVE_STOCK);
    hl_qty q; hl_money v, bal;
    CHECK(hl_stock(db, p1, wh, &q, &v) == HL_OK && q == 10000 && v == 1000);
    CHECK(hl_contact_balance(db, contact, &bal) == HL_OK && bal == 0);
    int balanced; CHECK(hl_journals_balanced(db, &balanced) == HL_OK && balanced);
    /* Draft has no effects. */
    hl_line one = {p1, 5000, 200, 0};
    hl_invoice draft = {.kind = HL_DOC_SALE, .contact_id = contact, .warehouse_id = wh,
        .date = "2026-01-02", .lines = &one, .line_count = 1};
    CHECK(hl_create_draft(db, &draft, &doc) == HL_OK);
    CHECK(hl_stock(db, p1, wh, &q, &v) == HL_OK && q == 10000);
    CHECK(hl_contact_balance(db, contact, &bal) == HL_OK && bal == 0);
    /* Void by reversal restores stock and balance. */
    int64_t sale_id;
    CHECK(hl_post_invoice(db, &draft, &sale_id) == HL_OK);
    CHECK(hl_stock(db, p1, wh, &q, &v) == HL_OK && q == 5000);
    CHECK(hl_void_document(db, sale_id, "اشتباه") == HL_OK);
    CHECK(hl_stock(db, p1, wh, &q, &v) == HL_OK && q == 10000 && v == 1000);
    CHECK(hl_contact_balance(db, contact, &bal) == HL_OK && bal == 0);
    CHECK(hl_journals_balanced(db, &balanced) == HL_OK && balanced);
    hl_close(db);
    printf("negative/rollback/draft/void ok\n");
    return 0;
}
static int purchase_transfer_expense_cheque(void) {
    hl_db *db = fresh();
    int64_t supplier, product, wh1, wh2, cash, bank, doc;
    CHECK(hl_create_contact(db, "2", "تأمین‌کننده", "supplier", "", 0, &supplier) == HL_OK);
    CHECK(hl_create_product(db, "A", "کالا", "عدد", 0, 500, 900, 0, &product) == HL_OK);
    CHECK(hl_create_warehouse(db, "W1", "اصلی", &wh1) == HL_OK);
    CHECK(hl_create_warehouse(db, "W2", "دوم", &wh2) == HL_OK);
    CHECK(hl_create_cash_account(db, "صندوق", "cash", &cash) == HL_OK);
    CHECK(hl_create_cash_account(db, "بانک", "bank", &bank) == HL_OK);
    hl_line ln = {product, 10000, 500, 0};
    hl_invoice pur = {.kind = HL_DOC_PURCHASE, .contact_id = supplier, .warehouse_id = wh1,
        .date = "2026-01-02", .tax_bps = 1000, .lines = &ln, .line_count = 1};
    int64_t pur_id;
    CHECK(hl_post_invoice(db, &pur, &pur_id) == HL_OK);
    hl_qty q; hl_money v, bal;
    CHECK(hl_stock(db, product, wh1, &q, &v) == HL_OK && q == 10000 && v == 5000);
    CHECK(hl_contact_balance(db, supplier, &bal) == HL_OK && bal == -5500); /* incl. 10% tax */
    CHECK(hl_stock_transfer(db, product, wh1, wh2, 4000, "2026-01-03", &doc) == HL_OK);
    CHECK(hl_stock(db, product, wh2, &q, &v) == HL_OK && q == 4000 && v == 2000);
    CHECK(hl_post_expense(db, 0, "اجاره", bank, 1000, "2026-01-04", 0, &doc) == HL_OK);
    CHECK(hl_cash_transfer(db, bank, cash, 500, "2026-01-04", &doc) == HL_OK);
    int64_t cheque;
    CHECK(hl_create_cheque(db, 0, supplier, "123", "بانک تست", 2000, "2026-02-01", &cheque) == HL_OK);
    CHECK(hl_settle_cheque(db, cheque, bank, "2026-02-01") == HL_OK);
    CHECK(hl_settle_cheque(db, cheque, bank, "2026-02-01") == HL_ERR_VALIDATION);
    /* Closed fiscal period rejects posting. */
    CHECK(hl_close_fiscal_period(db, "2025", "2025-01-01", "2025-12-31") == HL_OK);
    CHECK(hl_post_expense(db, 0, "قدیمی", bank, 10, "2025-06-01", 0, &doc) == HL_ERR_CLOSED_PERIOD);
    int balanced; CHECK(hl_journals_balanced(db, &balanced) == HL_OK && balanced);
    hl_close(db);
    printf("purchase/transfer/expense/cheque/fiscal ok\n");
    return 0;
}
static int setup_empty(void) {
    hl_db *db = fresh();
    /* Fresh database: no business, no predefined data, not configured. */
    CHECK(hl_is_configured(db) == 0);
    int64_t id;
    CHECK(hl_first_id(db, "contacts", &id) == HL_ERR_NOT_FOUND);
    CHECK(hl_first_id(db, "products", &id) == HL_ERR_NOT_FOUND);
    CHECK(hl_first_id(db, "documents", &id) == HL_ERR_NOT_FOUND);
    CHECK(hl_first_id(db, "businesses", &id) == HL_ERR_NOT_FOUND);
    hl_dashboard d0;
    CHECK(hl_dashboard_data(db, &d0) == HL_OK && d0.net_sales == 0 &&
          d0.inventory_value == 0 && d0.receivable == 0 && d0.payable == 0);
    /* Setup validation + creation with only user-entered values. */
    hl_setup bad = {.business_name = ""};
    CHECK(hl_setup_business(db, &bad) == HL_ERR_VALIDATION);
    CHECK(hl_is_configured(db) == 0);
    hl_setup st = {.business_name = "فروشگاه تست", .currency = "تومان",
        .fiscal_name = "۱۴۰۵", .fiscal_start = "2026-03-21",
        .fiscal_end = "2027-03-20", .warehouse_name = "انبار تست",
        .cash_account_name = "صندوق تست", .bank_account_name = "بانک تست",
        .owner_username = "مدیر تست"};
    CHECK(hl_setup_business(db, &st) == HL_OK);
    CHECK(hl_is_configured(db) == 1);
    CHECK(hl_first_id(db, "warehouses", &id) == HL_OK);
    CHECK(hl_first_id(db, "cash_accounts", &id) == HL_OK);
    /* Still zero business data after setup: no contacts/products/docs. */
    CHECK(hl_first_id(db, "contacts", &id) == HL_ERR_NOT_FOUND);
    CHECK(hl_first_id(db, "products", &id) == HL_ERR_NOT_FOUND);
    CHECK(hl_first_id(db, "documents", &id) == HL_ERR_NOT_FOUND);
    hl_dashboard d;
    CHECK(hl_dashboard_data(db, &d) == HL_OK && d.net_sales == 0 &&
          d.inventory_value == 0 && d.receivable == 0 && d.payable == 0);
    hl_chart ch;
    CHECK(hl_chart_data(db, &ch) == HL_OK);
    hl_money chart_sales = 0;
    for (int i = 0; i < 6; i++) chart_sales += ch.sales[i];
    CHECK(chart_sales == 0);
    char name[128] = "";
    CHECK(hl_get_setting(db, "business_name", name, sizeof name) == HL_OK);
    CHECK(strcmp(name, "فروشگاه تست") == 0);
    int balanced; CHECK(hl_journals_balanced(db, &balanced) == HL_OK && balanced);
    hl_close(db);
    printf("setup/empty/chart ok\n");
    return 0;
}
static int backup_restore_and_format(void) {
    char err[256] = "";
    remove("helium-test.db"); remove("helium-test.db.license");
    remove("helium-test.db.license.key");
    remove("helium-test-backup.db"); remove("helium-test-backup.db.license");
    remove("helium-test-backup.db.license.key");
    remove("helium-test-marker.dat");
#if defined(_WIN32)
    _putenv("HELIUM_LICENSE_MARKER=helium-test-marker.dat");
#else
    setenv("HELIUM_LICENSE_MARKER", "helium-test-marker.dat", 1);
#endif
    hl_db *db = hl_open("helium-test.db", err, sizeof err);
    CHECK(db != NULL);
    /* Offline provisional trial so the file workspace can write. */
    CHECK(hl_license_activate(db, "Helium", "http://127.0.0.1:9", 0) == HL_OK);
    /* Test-only fixture created in this temp DB; nothing shipped. */
    int64_t contact, product, wh, doc;
    CHECK(hl_create_contact(db, "T1", "مشتری تست", "customer", "", 0, &contact) == HL_OK);
    CHECK(hl_create_product(db, "T-1", "کالای تست", "عدد", 0, 1000, 2000, 0, &product) == HL_OK);
    CHECK(hl_create_warehouse(db, "TW", "انبار تست", &wh) == HL_OK);
    CHECK(hl_opening_stock(db, product, wh, 10000, 1000, "2026-01-01", &doc) == HL_OK);
    hl_line bl = {product, 1000, 2000, 0};
    hl_invoice bsale = {.kind = HL_DOC_SALE, .contact_id = contact,
        .warehouse_id = wh, .date = "2026-01-02", .lines = &bl, .line_count = 1};
    CHECK(hl_post_invoice(db, &bsale, &doc) == HL_OK);
    hl_dashboard d;
    CHECK(hl_dashboard_data(db, &d) == HL_OK);
    CHECK(d.inventory_value > 0 && d.net_sales > 0);
    CHECK(hl_backup(db, "helium-test-backup.db") == HL_OK);
    hl_close(db);
    db = hl_open("helium-test-backup.db", err, sizeof err);
    CHECK(db != NULL);
    hl_dashboard d2;
    CHECK(hl_dashboard_data(db, &d2) == HL_OK);
    CHECK(d2.inventory_value == d.inventory_value && d2.net_sales == d.net_sales);
    int balanced; CHECK(hl_journals_balanced(db, &balanced) == HL_OK && balanced);
    /* Restore into a fresh db via backup API. */
    hl_db *db3 = fresh();
    CHECK(hl_restore(db3, "helium-test-backup.db") == HL_OK);
    hl_dashboard d3;
    CHECK(hl_dashboard_data(db3, &d3) == HL_OK && d3.net_sales == d.net_sales);
    hl_close(db3);
    hl_close(db);
    remove("helium-test.db"); remove("helium-test-backup.db");
    remove("helium-test.db-wal"); remove("helium-test.db-shm");
    /* Money format/parse round-trip with Persian digits. */
    char buf[128]; hl_money parsed;
    hl_format_money(buf, sizeof buf, 5820000);
    CHECK(hl_parse_money(buf, &parsed) == HL_OK && parsed == 5820000);
    CHECK(hl_parse_money("۱٬۵۰۰٬۰۰۰", &parsed) == HL_OK && parsed == 1500000);
    CHECK(hl_parse_money("250000", &parsed) == HL_OK && parsed == 250000);
    hl_money out;
    CHECK(hl_mul_qty_price(INT64_MAX, INT64_MAX, &out) == HL_ERR_OVERFLOW);
    printf("backup/restore/format ok\n");
    return 0;
}
static int pdf_export(void) {
    hl_db *db = fresh();
    CHECK(hl_set_setting(db, "business_name", "کسب‌وکار تست") == HL_OK);
    int64_t contact, product, wh;
    CHECK(hl_create_contact(db, "T2", "مشتری تست", "customer", "", 0, &contact) == HL_OK);
    CHECK(hl_create_product(db, "T-2", "کالای تست", "عدد", 0, 1000, 2000, 0, &product) == HL_OK);
    CHECK(hl_create_warehouse(db, "TW2", "انبار تست", &wh) == HL_OK);
    int64_t odoc;
    CHECK(hl_opening_stock(db, product, wh, 10000, 1000, "2026-01-01", &odoc) == HL_OK);
    hl_line pl2 = {product, 1000, 2000, 0};
    hl_invoice psale = {.kind = HL_DOC_SALE, .contact_id = contact,
        .warehouse_id = wh, .date = "2026-01-02", .lines = &pl2, .line_count = 1};
    int64_t sale_id;
    CHECK(hl_post_invoice(db, &psale, &sale_id) == HL_OK && sale_id > 0);
    int64_t latest = 0;
    CHECK(hl_latest_invoice_id(db, &latest) == HL_OK && latest > 0);
    const char *paths[3] = {"helium-test-invoice-a4.pdf",
                            "helium-test-invoice-a5.pdf",
                            "helium-test-invoice-thermal.pdf"};
    for (int i = 0; i < 3; i++) {
        int rc = hl_export_invoice_pdf(db, sale_id, paths[i], i);
        if (rc != HL_OK && strstr(hl_last_error(db), "not built")) {
            printf("pdf export skipped (deps not built)\n");
            hl_close(db);
            return 0;
        }
        CHECK(rc == HL_OK);
        FILE *f = fopen(paths[i], "rb");
        CHECK(f != NULL);
        fseek(f, 0, SEEK_END);
        long size = ftell(f);
        CHECK(size > 5000);
        fseek(f, 0, SEEK_SET);
        char *data = malloc((size_t)size + 1);
        CHECK(data != NULL);
        CHECK(fread(data, 1, (size_t)size, f) == (size_t)size);
        data[size] = 0;
        fclose(f);
        CHECK(memcmp(data, "%PDF", 4) == 0);
        /* Embedded (subset) Vazirmatn font name appears in the PDF
         * (binary-safe search; streams contain NUL bytes). */
        int font_found = 0;
        for (long i = 0; i + 9 <= size; i++)
            if (memcmp(data + i, "Vazirmatn", 9) == 0) font_found = 1;
        CHECK(font_found);
        /* Provided Helium logo embedded as an image XObject. */
        int image_found = 0;
        for (long i = 0; i + 6 <= size; i++)
            if (memcmp(data + i, "/Image", 6) == 0) image_found = 1;
        CHECK(image_found);
        free(data);
        remove(paths[i]);
    }
    CHECK(hl_export_invoice_pdf(db, 999999, "x.pdf", HL_PAGE_A4)
          == HL_ERR_NOT_FOUND);
    hl_close(db);
    printf("pdf export ok\n");
    return 0;
}

/* Spec §6.2: purchase 100 @60,000 on credit, sell 5 @100,000 on credit,
 * receive 100,000, return 2 healthy units. */
static int spec_acceptance_62(void) {
    hl_db *db = fresh();
    int64_t supplier, customer, product, wh, cash, doc;
    CHECK(hl_create_contact(db, "2001", "تأمین‌کننده", "supplier", "000", 0, &supplier) == HL_OK);
    CHECK(hl_create_contact(db, "2002", "مشتری تست", "customer", "000", 0, &customer) == HL_OK);
    CHECK(hl_create_product(db, "SKU-62", "کالای تست", "عدد", 0, 60000, 100000, 0, &product) == HL_OK);
    CHECK(hl_create_warehouse(db, "W01", "انبار اصلی", &wh) == HL_OK);
    CHECK(hl_create_cash_account(db, "صندوق", "cash", &cash) == HL_OK);
    hl_line pl = {product, 100000, 60000, 0};
    hl_invoice purchase = {.kind = HL_DOC_PURCHASE, .contact_id = supplier,
        .warehouse_id = wh, .date = "2026-02-01", .idempotency_key = "p62",
        .lines = &pl, .line_count = 1};
    CHECK(hl_post_invoice(db, &purchase, &doc) == HL_OK);
    /* Double-post with same key is idempotent. */
    int64_t dup;
    CHECK(hl_post_invoice(db, &purchase, &dup) == HL_OK_DUPLICATE && dup == doc);
    hl_line sl = {product, 5000, 100000, 0};
    hl_invoice sale = {.kind = HL_DOC_SALE, .contact_id = customer,
        .warehouse_id = wh, .date = "2026-02-02", .idempotency_key = "s62",
        .lines = &sl, .line_count = 1};
    int64_t sale_id;
    CHECK(hl_post_invoice(db, &sale, &sale_id) == HL_OK);
    CHECK(hl_post_payment(db, 1, customer, cash, 100000, "2026-02-03",
                          sale_id, "pay62", &doc) == HL_OK);
    hl_line rl = {product, 2000, 100000, 0};
    hl_invoice ret = {.kind = HL_DOC_RETURN_SALE, .contact_id = customer,
        .warehouse_id = wh, .date = "2026-02-04", .original_document_id = sale_id,
        .idempotency_key = "r62", .lines = &rl, .line_count = 1};
    CHECK(hl_post_invoice(db, &ret, &doc) == HL_OK);
    /* Over-return (4 > 3 remaining) and void-with-dependents rejected. */
    hl_line rl2 = {product, 4000, 100000, 0};
    hl_invoice ret2 = ret; ret2.lines = &rl2; ret2.idempotency_key = "r62b";
    CHECK(hl_post_invoice(db, &ret2, &doc) == HL_ERR_OVER_RETURN);
    CHECK(hl_void_document(db, sale_id, "test") == HL_ERR_VALIDATION);
    hl_qty qty; hl_money value, bal, net, cogs; int balanced;
    CHECK(hl_stock(db, product, wh, &qty, &value) == HL_OK);
    CHECK(qty == 97000);
    CHECK(hl_contact_balance(db, customer, &bal) == HL_OK && bal == 200000);
    CHECK(hl_net_sales(db, &net) == HL_OK && net == 300000);
    CHECK(hl_cogs(db, &cogs) == HL_OK && cogs == 180000);
    CHECK(net - cogs == 120000);
    CHECK(hl_journals_balanced(db, &balanced) == HL_OK && balanced);
    hl_close(db);
    printf("spec 6.2 acceptance ok\n");
    return 0;
}

/* Persisted session: first use = initial setup, then the saved session
 * decides every later launch (dashboard / locked login / logged-out
 * login), across close+reopen (restart). */
static void remove_db_files(const char *path) {
    char buf[256];
    remove(path);
    snprintf(buf, sizeof buf, "%s-wal", path); remove(buf);
    snprintf(buf, sizeof buf, "%s-shm", path); remove(buf);
}
static int session_persistence(void) {
    char err[256] = "";
    hl_session s;
    remove_db_files("helium-session-test.db");
    hl_db *db = hl_open("helium-session-test.db", err, sizeof err);
    CHECK(db != NULL);
    /* First use: unconfigured, no session -> initial setup only. */
    CHECK(hl_is_configured(db) == 0);
    CHECK(hl_session_get(db, &s) == HL_OK && s.state == HL_SESSION_NONE);
    CHECK(hl_session_lock(db) == HL_ERR_VALIDATION);
    CHECK(hl_session_logout(db) == HL_ERR_VALIDATION);
    /* Completing setup saves config AND the owner's logged-in session. */
    hl_setup st = {.business_name = "کسب‌وکار نشست", .currency = "تومان",
        .fiscal_name = "۱۴۰۵", .fiscal_start = "2026-03-21",
        .fiscal_end = "2027-03-20", .warehouse_name = "انبار",
        .cash_account_name = "صندوق", .bank_account_name = "",
        .owner_username = "مالک"};
    CHECK(hl_setup_business(db, &st) == HL_OK);
    CHECK(hl_session_get(db, &s) == HL_OK && s.state == HL_SESSION_ACTIVE);
    CHECK(strcmp(s.username, "مالک") == 0 && s.user_id > 0);
    CHECK(strcmp(s.business_name, "کسب‌وکار نشست") == 0);
    CHECK(s.login_at[0] && s.updated_at[0]);
    /* Restart with saved session: straight to dashboard state. */
    hl_close(db);
    db = hl_open("helium-session-test.db", err, sizeof err);
    CHECK(db != NULL && hl_is_configured(db) == 1);
    CHECK(hl_session_get(db, &s) == HL_OK && s.state == HL_SESSION_ACTIVE);
    CHECK(strcmp(s.username, "مالک") == 0);
    /* Explicit lock persists across restart (no bypass). */
    CHECK(hl_session_lock(db) == HL_OK);
    CHECK(hl_session_get(db, &s) == HL_OK && s.state == HL_SESSION_LOCKED);
    hl_close(db);
    db = hl_open("helium-session-test.db", err, sizeof err);
    CHECK(db != NULL);
    CHECK(hl_session_get(db, &s) == HL_OK && s.state == HL_SESSION_LOCKED);
    CHECK(strcmp(s.username, "مالک") == 0); /* remembered for prefill */
    /* Unknown user cannot unlock and does not disturb the lock. */
    CHECK(hl_session_start(db, "ناشناس") == HL_ERR_NOT_FOUND);
    CHECK(hl_session_get(db, &s) == HL_OK && s.state == HL_SESSION_LOCKED);
    /* Login restores and re-saves the active session. */
    CHECK(hl_session_start(db, "مالک") == HL_OK);
    hl_close(db);
    db = hl_open("helium-session-test.db", err, sizeof err);
    CHECK(db != NULL);
    CHECK(hl_session_get(db, &s) == HL_OK && s.state == HL_SESSION_ACTIVE);
    /* Logout clears the session; config remains, next launch = login. */
    CHECK(hl_session_logout(db) == HL_OK);
    hl_close(db);
    db = hl_open("helium-session-test.db", err, sizeof err);
    CHECK(db != NULL && hl_is_configured(db) == 1);
    CHECK(hl_session_get(db, &s) == HL_OK &&
          s.state == HL_SESSION_LOGGED_OUT && s.user_id == 0);
    CHECK(strcmp(s.username, "مالک") == 0);
    CHECK(strcmp(s.business_name, "کسب‌وکار نشست") == 0);
    CHECK(hl_session_lock(db) == HL_ERR_VALIDATION);
    CHECK(hl_session_start(db, "مالک") == HL_OK);
    hl_close(db);
    remove_db_files("helium-session-test.db");

    /* Legacy configured DB without a session record: migrated to an
     * active owner session, persisted. Simulated by clearing the
     * session.state setting after setup. */
    remove_db_files("helium-session-legacy.db");
    db = hl_open("helium-session-legacy.db", err, sizeof err);
    CHECK(db != NULL);
    hl_setup lst = {.business_name = "کسب‌وکار قدیمی", .currency = "تومان",
        .fiscal_name = "۱۴۰۵", .fiscal_start = "2026-03-21",
        .fiscal_end = "2027-03-20", .warehouse_name = "انبار",
        .cash_account_name = "صندوق", .bank_account_name = "",
        .owner_username = "مالک قدیمی"};
    CHECK(hl_setup_business(db, &lst) == HL_OK);
    CHECK(hl_is_configured(db) == 1);
    CHECK(hl_set_setting(db, "session.state", "") == HL_OK);
    char v[64] = "";
    CHECK(hl_session_get(db, &s) == HL_OK && s.state == HL_SESSION_ACTIVE);
    CHECK(s.username[0] && s.user_id > 0);
    CHECK(hl_get_setting(db, "session.state", v, sizeof v) == HL_OK &&
          strcmp(v, "active") == 0);
    hl_close(db);
    db = hl_open("helium-session-legacy.db", err, sizeof err);
    CHECK(db != NULL);
    CHECK(hl_session_get(db, &s) == HL_OK && s.state == HL_SESSION_ACTIVE);
    hl_close(db);
    remove_db_files("helium-session-legacy.db");
    printf("session persistence ok\n");
    return 0;
}

/* Spec services: search normalization, pickers, archive, duplicate/delete
 * draft, notifications, theme JSON, password auth. */
static int spec_services(void) {
    hl_db *db = fresh();
    int64_t contact, product, wh, cash, doc;
    CHECK(hl_create_contact(db, "3001", "كريم يوسفي", "customer", "000111222", 0, &contact) == HL_OK);
    CHECK(hl_create_product(db, "SKU-9", "کالای تست", "عدد", 0, 1000, 2000, 5000, &product) == HL_OK);
    CHECK(hl_create_warehouse(db, "W01", "انبار", &wh) == HL_OK);
    CHECK(hl_create_cash_account(db, "صندوق", "cash", &cash) == HL_OK);
    CHECK(hl_opening_stock(db, product, wh, 3000, 1000, "2026-01-01", &doc) == HL_OK);
    /* Search: Persian ی/ک query matches Arabic ي/ك name; Persian digits
     * match Latin phone digits. */
    hl_search_result res[16]; int n = 0;
    CHECK(hl_search_global(db, "کریم", res, 16, &n) == HL_OK && n >= 1);
    CHECK(res[0].kind == HL_SEARCH_CONTACT && res[0].id == contact);
    CHECK(hl_search_global(db, "۰۰۰", res, 16, &n) == HL_OK && n >= 1);
    CHECK(hl_search_global(db, "sku-9", res, 16, &n) == HL_OK && n >= 1);
    CHECK(res[0].kind == HL_SEARCH_PRODUCT);
    /* Picker lists carry IDs. */
    hl_named named[8]; int cnt = 0;
    CHECK(hl_list_contacts(db, named, 8, &cnt) == HL_OK && cnt == 1 && named[0].id == contact);
    CHECK(hl_list_warehouses(db, named, 8, &cnt) == HL_OK && cnt == 1 && named[0].id == wh);
    CHECK(hl_list_cash_accounts(db, named, 8, &cnt) == HL_OK && cnt == 1 && named[0].id == cash);
    /* Archive/reactivate + edit. */
    CHECK(hl_set_contact_archived(db, contact, 1) == HL_OK);
    CHECK(hl_list_contacts(db, named, 8, &cnt) == HL_OK && named[0].archived == 1);
    CHECK(hl_set_contact_archived(db, contact, 0) == HL_OK);
    CHECK(hl_update_contact(db, contact, "کریم یوسفی", "both", "000", 5000) == HL_OK);
    CHECK(hl_set_product_active(db, product, 0) == HL_OK);
    CHECK(hl_set_product_active(db, product, 1) == HL_OK);
    /* Sale -> duplicate to draft (no links) -> delete draft; posted delete
     * rejected; document info/lines scoped to correct ID. */
    hl_line ln = {product, 1000, 2000, 0};
    hl_invoice sale = {.kind = HL_DOC_SALE, .contact_id = contact, .warehouse_id = wh,
        .date = "2026-01-02", .idempotency_key = "svc-sale", .lines = &ln, .line_count = 1};
    int64_t sale_id, draft_id;
    CHECK(hl_post_invoice(db, &sale, &sale_id) == HL_OK);
    CHECK(hl_duplicate_document(db, sale_id, &draft_id) == HL_OK && draft_id != sale_id);
    hl_document_info info;
    CHECK(hl_document_info_get(db, draft_id, &info) == HL_OK);
    CHECK(strcmp(info.status, "draft") == 0 && info.paid == 0 &&
          info.original_document_id == 0 && info.total == 2000);
    CHECK(hl_delete_draft(db, sale_id) == HL_ERR_VALIDATION);
    CHECK(hl_delete_draft(db, draft_id) == HL_OK);
    CHECK(hl_document_info_get(db, sale_id, &info) == HL_OK && info.id == sale_id);
    hl_table t;
    CHECK(hl_document_lines_table(db, sale_id, &t) == HL_OK && t.rows == 1);
    hl_table_free(&t);
    CHECK(hl_contact_ledger_table(db, contact, &t) == HL_OK && t.rows >= 1);
    hl_table_free(&t);
    /* Notifications: stock 2 <= low-stock 5. */
    hl_notification notes[8]; int nn = 0;
    CHECK(hl_notifications(db, notes, 8, &nn) == HL_OK && nn >= 1);
    /* Theme JSON round-trip + invalid rejection. */
    CHECK(hl_set_setting(db, "ui.theme_mode", "1") == HL_OK);
    CHECK(hl_set_setting(db, "ui.accent_hex", "#087f70") == HL_OK);
    CHECK(hl_theme_export(db, "helium-theme-test.json") == HL_OK);
    CHECK(hl_set_setting(db, "ui.theme_mode", "0") == HL_OK);
    CHECK(hl_theme_import(db, "helium-theme-test.json") == HL_OK);
    char v[64] = "";
    CHECK(hl_get_setting(db, "ui.theme_mode", v, sizeof v) == HL_OK && strcmp(v, "1") == 0);
    FILE *f = fopen("helium-theme-bad.json", "wb");
    CHECK(f != NULL);
    fputs("{\"helium_theme\":1,\"preferences\":{\"ui.font_size\":\"999\"}}", f);
    fclose(f);
    CHECK(hl_theme_import(db, "helium-theme-bad.json") == HL_ERR_VALIDATION);
    remove("helium-theme-test.json"); remove("helium-theme-bad.json");
    /* Password auth (PBKDF2 when OpenSSL built). */
    int rc = hl_set_user_password(db, "owner", "s3cret-pass");
    if (rc == HL_OK) {
        CHECK(hl_user_has_password(db, "owner") == 1);
        CHECK(hl_verify_user_password(db, "owner", "s3cret-pass") == HL_OK);
        CHECK(hl_verify_user_password(db, "owner", "wrong") == HL_ERR_VALIDATION);
        char role[32] = "";
        CHECK(hl_user_role(db, "owner", role, sizeof role) == HL_OK && role[0]);
    } else {
        printf("password hashing not built; skipped\n");
    }
    hl_close(db);
    printf("spec services ok\n");
    return 0;
}

/* Discount percent (not amount) + reporting range/PDF. */
static hl_money cell_money(hl_table *t, int r, int c) {
    hl_money v = -1;
    hl_parse_money(t->cells[r * t->cols + c], &v);
    return v;
}
static int discount_percent_and_reports(void) {
    hl_db *db = fresh();
    int bps; hl_money amt; char buf[128], iso[16];
    CHECK(hl_parse_percent_bps("10", &bps) == HL_OK && bps == 1000);
    CHECK(hl_parse_percent_bps("۱۲٫۵", &bps) == HL_OK && bps == 1250);
    CHECK(hl_parse_percent_bps("12,5", &bps) == HL_OK && bps == 1250);
    CHECK(hl_parse_percent_bps("١٢.٥٪", &bps) == HL_OK && bps == 1250);
    CHECK(hl_parse_percent_bps("100", &bps) == HL_OK && bps == 10000);
    CHECK(hl_parse_percent_bps("100.1", &bps) == HL_ERR_VALIDATION);
    CHECK(hl_parse_percent_bps("101", &bps) == HL_ERR_VALIDATION);
    CHECK(hl_parse_percent_bps("-5", &bps) == HL_ERR_VALIDATION);
    CHECK(hl_parse_percent_bps("abc", &bps) == HL_ERR_VALIDATION);
    CHECK(hl_parse_percent_bps("", &bps) == HL_ERR_VALIDATION);
    CHECK(hl_parse_percent_bps("12.5.5", &bps) == HL_ERR_VALIDATION);
    hl_format_percent_bps(buf, sizeof buf, 1000);
    CHECK(strcmp(buf, "۱۰٪") == 0);
    hl_format_percent_bps(buf, sizeof buf, 1250);
    CHECK(strcmp(buf, "۱۲٫۵٪") == 0);
    CHECK(hl_discount_amount(600000, 1000, &amt) == HL_OK && amt == 60000);
    CHECK(hl_discount_amount(999, 1250, &amt) == HL_OK && amt == 125);
    CHECK(hl_discount_amount(155, 1000, &amt) == HL_OK && amt == 16);
    CHECK(hl_discount_amount(12345, 10000, &amt) == HL_OK && amt == 12345);
    CHECK(hl_discount_amount(100, 10001, &amt) == HL_ERR_VALIDATION);
    /* Jalali -> Gregorian conversion + validation. */
    CHECK(hl_jalali_to_iso("1404/01/01", iso, sizeof iso) == HL_OK &&
          strcmp(iso, "2025-03-21") == 0);
    CHECK(hl_jalali_to_iso("۱۴۰۳/۱۲/۳۰", iso, sizeof iso) == HL_OK &&
          strcmp(iso, "2025-03-20") == 0);
    CHECK(hl_jalali_to_iso("1404/12/30", iso, sizeof iso) == HL_ERR_VALIDATION);
    CHECK(hl_jalali_to_iso("1404/13/01", iso, sizeof iso) == HL_ERR_VALIDATION);
    CHECK(hl_jalali_to_iso("1404/02/31", iso, sizeof iso) == HL_OK);
    hl_fmt_date_fa(buf, sizeof buf, "2025-03-21");
    CHECK(strcmp(buf, "۱۴۰۴/۰۱/۰۱") == 0);

    int64_t contact, supplier, product, wh, cash, doc;
    CHECK(hl_create_contact(db, "4001", "مشتری گزارش", "customer", "", 0, &contact) == HL_OK);
    CHECK(hl_create_contact(db, "4002", "تأمین‌کننده گزارش", "supplier", "", 0, &supplier) == HL_OK);
    CHECK(hl_create_product(db, "R-1", "کالای گزارش", "عدد", 0, 60000, 100000, 0, &product) == HL_OK);
    CHECK(hl_create_warehouse(db, "RW", "انبار گزارش", &wh) == HL_OK);
    CHECK(hl_create_cash_account(db, "بانک گزارش", "bank", &cash) == HL_OK);
    CHECK(hl_set_setting(db, "business_name", "کسب‌وکار گزارش") == HL_OK);
    CHECK(hl_opening_stock(db, product, wh, 100000, 60000, "2025-01-01", &doc) == HL_OK);
    /* Feb sale: subtotal 500,000, 10% discount -> 450,000. */
    hl_line sl = {product, 5000, 100000, 0};
    hl_invoice sale = {.kind = HL_DOC_SALE, .contact_id = contact,
        .warehouse_id = wh, .date = "2025-02-01", .discount_bps = 1000,
        .lines = &sl, .line_count = 1};
    int64_t sale_id;
    CHECK(hl_post_invoice(db, &sale, &sale_id) == HL_OK);
    hl_document_info info;
    CHECK(hl_document_info_get(db, sale_id, &info) == HL_OK);
    CHECK(info.discount_bps == 1000 && info.discount == 50000 &&
          info.total == 450000);
    /* Duplicate preserves percent. */
    int64_t draft_id;
    CHECK(hl_duplicate_document(db, sale_id, &draft_id) == HL_OK);
    CHECK(hl_document_info_get(db, draft_id, &info) == HL_OK);
    CHECK(info.discount_bps == 1000 && info.discount == 50000 &&
          info.total == 450000);
    CHECK(hl_delete_draft(db, draft_id) == HL_OK);
    /* >100% rejected; 100% sale totals zero (draft to avoid stock). */
    hl_invoice bad = sale; bad.discount_bps = 10001; bad.date = "2025-02-02";
    CHECK(hl_post_invoice(db, &bad, &doc) == HL_ERR_VALIDATION);
    hl_invoice full = sale; full.discount_bps = 10000;
    CHECK(hl_create_draft(db, &full, &draft_id) == HL_OK);
    CHECK(hl_document_info_get(db, draft_id, &info) == HL_OK &&
          info.discount == 500000 && info.total == 0);
    CHECK(hl_delete_draft(db, draft_id) == HL_OK);
    /* Feb purchase: 600,000 at 12.5% -> discount 75,000, net 525,000. */
    hl_line pl = {product, 10000, 60000, 0};
    hl_invoice pur = {.kind = HL_DOC_PURCHASE, .contact_id = supplier,
        .warehouse_id = wh, .date = "2025-02-10", .discount_bps = 1250,
        .lines = &pl, .line_count = 1};
    CHECK(hl_post_invoice(db, &pur, &doc) == HL_OK);
    CHECK(hl_document_info_get(db, doc, &info) == HL_OK &&
          info.discount_bps == 1250 && info.discount == 75000 &&
          info.total == 525000);
    /* Payments before/inside/after February. */
    CHECK(hl_post_payment(db, 1, contact, cash, 7000, "2025-01-15", 0, NULL, &doc) == HL_OK);
    CHECK(hl_post_payment(db, 1, contact, cash, 100000, "2025-02-15", sale_id, NULL, &doc) == HL_OK);
    CHECK(hl_post_payment(db, 1, contact, cash, 9000, "2025-03-05", 0, NULL, &doc) == HL_OK);
    /* Feb return of 1 at 10% discount. */
    hl_line rl = {product, 1000, 100000, 0};
    hl_invoice ret = {.kind = HL_DOC_RETURN_SALE, .contact_id = contact,
        .warehouse_id = wh, .date = "2025-02-20", .discount_bps = 1000,
        .original_document_id = sale_id, .lines = &rl, .line_count = 1};
    CHECK(hl_post_invoice(db, &ret, &doc) == HL_OK);
    /* March sale (after range). */
    hl_line sl2 = {product, 1000, 100000, 0};
    hl_invoice sale2 = {.kind = HL_DOC_SALE, .contact_id = contact,
        .warehouse_id = wh, .date = "2025-03-01", .lines = &sl2,
        .line_count = 1};
    CHECK(hl_post_invoice(db, &sale2, &doc) == HL_OK);
    int balanced;
    CHECK(hl_journals_balanced(db, &balanced) == HL_OK && balanced);

    hl_table t;
    /* Period report: February only, boundaries inclusive. */
    CHECK(hl_report_table(db, "report-sales", "2025-02-01", "2025-02-28", &t) == HL_OK);
    CHECK(t.rows == 1 && cell_money(&t, 0, 1) == 360000 &&
          cell_money(&t, 0, 2) == 525000 && cell_money(&t, 0, 3) == 120000);
    hl_table_free(&t);
    CHECK(hl_report_table(db, "report-sales", "2025-02-01", "2025-02-01", &t) == HL_OK);
    CHECK(cell_money(&t, 0, 1) == 450000);
    hl_table_free(&t);
    CHECK(hl_report_table(db, "report-profit", "2025-02-01", "2025-02-28", &t) == HL_OK);
    CHECK(t.rows == 3 && cell_money(&t, 0, 1) == 360000 &&
          cell_money(&t, 1, 1) == 240000 && cell_money(&t, 2, 1) == 0);
    hl_table_free(&t);
    CHECK(hl_report_table(db, "report-cash", "2025-02-01", "2025-02-28", &t) == HL_OK);
    CHECK(t.rows == 1 && cell_money(&t, 0, 1) == 100000 &&
          cell_money(&t, 0, 2) == 0);
    hl_table_free(&t);
    CHECK(hl_report_table(db, "report-returns", "2025-02-01", "2025-02-28", &t) == HL_OK);
    CHECK(t.rows == 1 && cell_money(&t, 0, 3) == 100000);
    hl_table_free(&t);
    CHECK(hl_report_table(db, "report-returns", "2025-03-01", "2025-03-31", &t) == HL_OK);
    CHECK(t.rows == 0);
    hl_table_free(&t);
    int feb_ledger, all_ledger;
    CHECK(hl_report_table(db, "report-ledger", "2025-02-01", "2025-02-28", &t) == HL_OK);
    feb_ledger = t.rows; hl_table_free(&t);
    CHECK(hl_route_table(db, "report-ledger", &t) == HL_OK);
    all_ledger = t.rows; hl_table_free(&t);
    CHECK(feb_ledger > 0 && all_ledger > feb_ledger);
    /* Snapshot reports as-of end date (from ignored). */
    CHECK(hl_report_is_snapshot("report-stock") == 1);
    CHECK(hl_report_is_snapshot("report-sales") == 0);
    CHECK(hl_report_table(db, "report-stock", "2025-02-01", "2025-01-31", &t) == HL_ERR_VALIDATION);
    CHECK(hl_report_table(db, "report-stock", "", "2025-01-31", &t) == HL_OK);
    CHECK(t.rows == 1 && cell_money(&t, 0, 3) == 6000000);
    hl_table_free(&t);
    CHECK(hl_report_table(db, "report-stock", "2025-01-01", "2025-02-28", &t) == HL_OK);
    CHECK(cell_money(&t, 0, 3) == 6285000);
    hl_table_free(&t);
    CHECK(hl_report_table(db, "report-contacts", "", "2025-01-31", &t) == HL_OK);
    CHECK(t.rows == 1); /* only the January receipt balance */
    hl_table_free(&t);
    CHECK(hl_report_table(db, "report-contacts", "", "2025-02-28", &t) == HL_OK);
    CHECK(t.rows == 2);
    hl_table_free(&t);
    CHECK(hl_report_table(db, "report-trial", "", "2025-02-28", &t) == HL_OK);
    CHECK(t.rows > 0);
    hl_table_free(&t);
    CHECK(hl_report_table(db, "report-balance", "", "2025-02-28", &t) == HL_OK);
    CHECK(t.rows > 0);
    hl_table_free(&t);
    /* Validation. */
    CHECK(hl_report_table(db, "report-sales", "2025-02-30", "", &t) == HL_ERR_VALIDATION);
    CHECK(hl_report_table(db, "report-sales", "2025-03-01", "2025-02-01", &t) == HL_ERR_VALIDATION);
    CHECK(hl_report_table(db, "sales", "", "", &t) == HL_ERR_NOT_FOUND);
    /* Report PDF: branded, filtered range; empty range also renders. */
    {
        const char *heads[4] = {"دوره", "فروش خالص", "خرید خالص", "سود ناخالص"};
        int rc = hl_export_report_pdf(db, "report-sales", "گزارش خرید و فروش",
                                      heads, 4, "2025-02-01", "2025-02-28",
                                      "helium-test-report.pdf");
        if (rc != HL_OK && strstr(hl_last_error(db), "not built")) {
            printf("report pdf skipped (deps not built)\n");
        } else {
            CHECK(rc == HL_OK);
            FILE *f = fopen("helium-test-report.pdf", "rb");
            CHECK(f != NULL);
            fseek(f, 0, SEEK_END); long size = ftell(f); fclose(f);
            CHECK(size > 5000);
            remove("helium-test-report.pdf");
            CHECK(hl_export_report_pdf(db, "report-returns", "گزارش مرجوعی",
                                       heads, 4, "2024-01-01", "2024-01-31",
                                       "helium-test-report.pdf") == HL_OK);
            remove("helium-test-report.pdf");
            CHECK(hl_export_report_pdf(db, "report-sales", "x", heads, 4,
                                       "2025-03-01", "2025-02-01",
                                       "helium-test-report.pdf")
                  == HL_ERR_VALIDATION);
        }
    }
    hl_close(db);

    /* Purchase discount allocation sums exactly (odd line amounts). */
    db = fresh();
    int64_t sup2, pa, pb, wh2;
    CHECK(hl_create_contact(db, "4003", "تأمین‌کننده تخصیص", "supplier", "", 0, &sup2) == HL_OK);
    CHECK(hl_create_product(db, "A-1", "الف", "عدد", 0, 333, 500, 0, &pa) == HL_OK);
    CHECK(hl_create_product(db, "A-2", "ب", "عدد", 0, 333, 500, 0, &pb) == HL_OK);
    CHECK(hl_create_warehouse(db, "AW", "انبار تخصیص", &wh2) == HL_OK);
    hl_line two[2] = {{pa, 1000, 333, 0}, {pb, 1000, 333, 0}};
    hl_invoice pur2 = {.kind = HL_DOC_PURCHASE, .contact_id = sup2,
        .warehouse_id = wh2, .date = "2025-02-01", .discount_bps = 1000,
        .lines = two, .line_count = 2};
    CHECK(hl_post_invoice(db, &pur2, &doc) == HL_OK);
    CHECK(hl_document_info_get(db, doc, &info) == HL_OK &&
          info.discount == 67 && info.total == 599);
    hl_qty q; hl_money v, bal;
    CHECK(hl_stock(db, pa, wh2, &q, &v) == HL_OK && v == 300);
    CHECK(hl_stock(db, pb, wh2, &q, &v) == HL_OK && v == 299);
    CHECK(hl_contact_balance(db, sup2, &bal) == HL_OK && bal == -599);
    CHECK(hl_journals_balanced(db, &balanced) == HL_OK && balanced);
    hl_close(db);

    /* Migration: amount-only DB gets discount_bps backfilled. */
    remove_db_files("helium-discount-mig.db");
    char err[256] = "";
    db = hl_open("helium-discount-mig.db", err, sizeof err);
    CHECK(db != NULL);
    CHECK(hl_license_activate(db, "Helium", "http://127.0.0.1:9", 0) == HL_OK);
    int64_t mc, mp, mwh;
    CHECK(hl_create_contact(db, "4004", "مشتری مهاجرت", "customer", "", 0, &mc) == HL_OK);
    CHECK(hl_create_product(db, "M-1", "کالای مهاجرت", "عدد", 0, 1000, 2000, 0, &mp) == HL_OK);
    CHECK(hl_create_warehouse(db, "MW", "انبار مهاجرت", &mwh) == HL_OK);
    CHECK(hl_opening_stock(db, mp, mwh, 10000, 1000, "2025-01-01", &doc) == HL_OK);
    hl_line ml = {mp, 1000, 2000, 0};
    hl_invoice msale = {.kind = HL_DOC_SALE, .contact_id = mc,
        .warehouse_id = mwh, .date = "2025-01-02", .discount_bps = 1250,
        .lines = &ml, .line_count = 1};
    int64_t msale_id;
    CHECK(hl_post_invoice(db, &msale, &msale_id) == HL_OK);
    hl_close(db);
    sqlite3 *raw = NULL;
    CHECK(sqlite3_open("helium-discount-mig.db", &raw) == SQLITE_OK);
    char *sqlerr = NULL;
    CHECK(sqlite3_exec(raw,
        "ALTER TABLE documents DROP COLUMN discount_bps;"
        "DELETE FROM schema_migrations WHERE version=4;"
        "INSERT INTO documents(kind,number,status,date,total,discount) "
        "VALUES(1,'OLD-1','posted','2025-01-03',2,1);"
        "INSERT INTO document_lines(document_id,product_id,qty_milli,"
        "unit_price,line_total) VALUES(last_insert_rowid(),1,1000,3,3);"
        "INSERT INTO documents(kind,number,status,date,total,discount) "
        "VALUES(1,'OLD-2','posted','2025-01-03',0,500);",
        NULL, NULL, &sqlerr) == SQLITE_OK);
    sqlite3_close(raw);
    db = hl_open("helium-discount-mig.db", err, sizeof err);
    CHECK(db != NULL);
    CHECK(hl_document_info_get(db, msale_id, &info) == HL_OK);
    CHECK(info.discount_bps == 1250 && info.discount == 250);
    int64_t old_id;
    CHECK(hl_find_document_by_number(db, "OLD-1", &old_id, NULL) == HL_OK);
    CHECK(hl_document_info_get(db, old_id, &info) == HL_OK &&
          info.discount_bps == 3333);
    CHECK(hl_find_document_by_number(db, "OLD-2", &old_id, NULL) == HL_OK);
    CHECK(hl_document_info_get(db, old_id, &info) == HL_OK &&
          info.discount_bps == 0);
    hl_close(db);
    remove_db_files("helium-discount-mig.db");
    printf("discount percent + reports ok\n");
    return 0;
}

static int item_discount_percent(void) {
    hl_db *db = fresh();
    int64_t contact, pa, pb, pc, wh, doc;
    CHECK(hl_create_contact(db, "1", "مشتری", "customer", "", 0, &contact) == HL_OK);
    CHECK(hl_create_product(db, "A", "الف", "عدد", 0, 100, 1000, 0, &pa) == HL_OK);
    CHECK(hl_create_product(db, "B", "ب", "عدد", 0, 100, 500, 0, &pb) == HL_OK);
    CHECK(hl_create_product(db, "C", "ج", "عدد", 0, 100, 333, 0, &pc) == HL_OK);
    CHECK(hl_create_warehouse(db, "W", "اصلی", &wh) == HL_OK);
    CHECK(hl_opening_stock(db, pa, wh, 100000, 100, "2026-01-01", &doc) == HL_OK);
    CHECK(hl_opening_stock(db, pb, wh, 100000, 100, "2026-01-01", &doc) == HL_OK);
    CHECK(hl_opening_stock(db, pc, wh, 100000, 100, "2026-01-01", &doc) == HL_OK);

    /* Mixed lines, no whole-invoice discount, tax after item discounts:
     * A 2x1000 @10% = 1800, B 1x500 @0% = 500,
     * C 3x333=999 @12.5% -> discount 125, net 874.
     * Subtotal 3174, item discounts 325, tax 10% = 317, total 3491. */
    hl_line mixed[3] = {{pa, 2000, 1000, 1000},
                        {pb, 1000, 500, 0},
                        {pc, 3000, 333, 1250}};
    hl_invoice sale = {.kind = HL_DOC_SALE, .contact_id = contact,
        .warehouse_id = wh, .date = "2026-01-02", .tax_bps = 1000,
        .idempotency_key = "item-disc-1", .lines = mixed, .line_count = 3};
    int64_t sale_id;
    CHECK(hl_post_invoice(db, &sale, &sale_id) == HL_OK);
    hl_document_info info;
    CHECK(hl_document_info_get(db, sale_id, &info) == HL_OK);
    CHECK(info.item_discount == 325 && info.discount == 0);
    CHECK(info.tax == 317 && info.total == 3491);
    hl_table t;
    CHECK(hl_document_lines_table(db, sale_id, &t) == HL_OK);
    CHECK(t.rows == 3 && t.cols == 6);
    CHECK(!strcmp(t.cells[0 * 6 + 3], "۱۰٪"));
    CHECK(cell_money(&t, 0, 4) == 200 && cell_money(&t, 0, 5) == 1800);
    CHECK(cell_money(&t, 1, 4) == 0 && cell_money(&t, 1, 5) == 500);
    CHECK(!strcmp(t.cells[2 * 6 + 3], "۱۲٫۵٪"));
    CHECK(cell_money(&t, 2, 4) == 125 && cell_money(&t, 2, 5) == 874);
    hl_table_free(&t);
    int bps = -1;
    CHECK(hl_document_line_discount_bps(db, sale_id, pc, &bps) == HL_OK &&
          bps == 1250);
    CHECK(hl_document_line_discount_bps(db, sale_id, 999999, &bps) ==
          HL_ERR_NOT_FOUND);

    /* Combined: item discount first, whole-invoice discount on the
     * net subtotal, tax last. A 1x1000 @10% = 900; whole 10% = 90;
     * tax 10% of 810 = 81; total 891. documents.discount stays the
     * whole-invoice amount only (90, not 190). */
    hl_line one = {pa, 1000, 1000, 1000};
    hl_invoice combined = {.kind = HL_DOC_SALE, .contact_id = contact,
        .warehouse_id = wh, .date = "2026-01-03", .discount_bps = 1000,
        .tax_bps = 1000, .idempotency_key = "item-disc-2",
        .lines = &one, .line_count = 1};
    int64_t combined_id;
    CHECK(hl_post_invoice(db, &combined, &combined_id) == HL_OK);
    CHECK(hl_document_info_get(db, combined_id, &info) == HL_OK);
    CHECK(info.item_discount == 100 && info.discount == 90);
    CHECK(info.tax == 81 && info.total == 891);

    /* Invalid per-item percent rejected (posted and draft). */
    hl_line bad = {pa, 1000, 1000, 10001};
    hl_invoice badinv = combined;
    badinv.lines = &bad; badinv.discount_bps = 0; badinv.tax_bps = 0;
    badinv.idempotency_key = "item-disc-bad";
    CHECK(hl_post_invoice(db, &badinv, &doc) == HL_ERR_VALIDATION);
    bad.discount_bps = -1;
    CHECK(hl_create_draft(db, &badinv, &doc) == HL_ERR_VALIDATION);

    /* Quotation/draft keep net lines without stock/journal effect. */
    hl_qty qty_before; hl_money value_before;
    CHECK(hl_stock(db, pa, wh, &qty_before, &value_before) == HL_OK);
    hl_line ql = {pa, 1000, 1000, 2500};
    hl_invoice quote = {.kind = HL_DOC_QUOTATION, .contact_id = contact,
        .warehouse_id = wh, .date = "2026-01-04",
        .idempotency_key = "item-disc-quote", .lines = &ql, .line_count = 1};
    int64_t quote_id;
    CHECK(hl_create_draft(db, &quote, &quote_id) == HL_OK);
    CHECK(hl_document_info_get(db, quote_id, &info) == HL_OK);
    CHECK(info.item_discount == 250 && info.total == 750);
    hl_qty qty_after; hl_money value_after;
    CHECK(hl_stock(db, pa, wh, &qty_after, &value_after) == HL_OK);
    CHECK(qty_after == qty_before && value_after == value_before);

    /* Duplicate preserves per-line percent (tax percent is not
     * stored on documents, so the draft total is the net subtotal). */
    int64_t dup_id;
    CHECK(hl_duplicate_document(db, sale_id, &dup_id) == HL_OK);
    CHECK(hl_document_info_get(db, dup_id, &info) == HL_OK);
    CHECK(info.item_discount == 325 && info.total == 3174);
    CHECK(hl_document_line_discount_bps(db, dup_id, pa, &bps) == HL_OK &&
          bps == 1000);

    /* Return must match the original line discount. */
    hl_line wrong = {pa, 1000, 1000, 0};
    hl_invoice ret = {.kind = HL_DOC_RETURN_SALE, .contact_id = contact,
        .warehouse_id = wh, .date = "2026-01-05",
        .original_document_id = sale_id,
        .idempotency_key = "item-disc-ret-bad", .lines = &wrong,
        .line_count = 1};
    CHECK(hl_post_invoice(db, &ret, &doc) == HL_ERR_VALIDATION);
    hl_line right = {pa, 1000, 1000, 1000};
    ret.lines = &right; ret.idempotency_key = "item-disc-ret";
    int64_t ret_id;
    CHECK(hl_post_invoice(db, &ret, &ret_id) == HL_OK);
    CHECK(hl_document_info_get(db, ret_id, &info) == HL_OK);
    CHECK(info.item_discount == 100 && info.total == 900);

    /* Purchase: inventory cost is net of item discount and of the
     * allocated whole-invoice discount, exactly.
     * A 10x1000 @10% = 9000, B 10x500 @0% = 5000, subtotal 14000,
     * whole 10% = 1400, allocated 900/500, cost 8100+4500 = 12600. */
    hl_db *db2 = fresh();
    int64_t sup2, p2a, p2b, wh2;
    CHECK(hl_create_contact(db2, "2", "تأمین‌کننده", "supplier", "", 0, &sup2) == HL_OK);
    CHECK(hl_create_product(db2, "A", "الف", "عدد", 0, 0, 1000, 0, &p2a) == HL_OK);
    CHECK(hl_create_product(db2, "B", "ب", "عدد", 0, 0, 500, 0, &p2b) == HL_OK);
    CHECK(hl_create_warehouse(db2, "W", "اصلی", &wh2) == HL_OK);
    hl_line buy[2] = {{p2a, 10000, 1000, 1000}, {p2b, 10000, 500, 0}};
    hl_invoice purchase = {.kind = HL_DOC_PURCHASE, .contact_id = sup2,
        .warehouse_id = wh2, .date = "2026-01-02", .discount_bps = 1000,
        .idempotency_key = "item-disc-buy", .lines = buy, .line_count = 2};
    int64_t purchase_id;
    CHECK(hl_post_invoice(db2, &purchase, &purchase_id) == HL_OK);
    CHECK(hl_document_info_get(db2, purchase_id, &info) == HL_OK);
    CHECK(info.item_discount == 1000 && info.discount == 1400 &&
          info.total == 12600);
    hl_money va, vb;
    CHECK(hl_stock(db2, p2a, wh2, &qty_after, &va) == HL_OK && va == 8100);
    CHECK(hl_stock(db2, p2b, wh2, &qty_after, &vb) == HL_OK && vb == 4500);
    hl_money bal;
    CHECK(hl_contact_balance(db2, sup2, &bal) == HL_OK && bal == -12600);
    int balanced;
    CHECK(hl_journals_balanced(db2, &balanced) == HL_OK && balanced);
    /* Purchase return with matching discount reverses at net value. */
    hl_line buy_ret = {p2a, 10000, 1000, 1000};
    hl_invoice pret = {.kind = HL_DOC_RETURN_PURCHASE, .contact_id = sup2,
        .warehouse_id = wh2, .date = "2026-01-03",
        .original_document_id = purchase_id,
        .idempotency_key = "item-disc-buy-ret", .lines = &buy_ret,
        .line_count = 1};
    CHECK(hl_post_invoice(db2, &pret, &doc) == HL_OK);
    CHECK(hl_document_info_get(db2, doc, &info) == HL_OK);
    CHECK(info.item_discount == 1000 && info.total == 9000);
    CHECK(hl_journals_balanced(db2, &balanced) == HL_OK && balanced);
    hl_close(db2);

    /* Migration: an old DB without the columns reopens with default 0
     * and existing documents unchanged. */
    const char *path = "helium-item-discount-migration.db";
    remove(path); remove("helium-item-discount-migration.db-wal");
    remove("helium-item-discount-migration.db-shm");
    remove("helium-item-discount-migration.db.license");
    remove("helium-item-discount-migration.db.license.key");
    char err[256] = "";
    hl_db *mdb = hl_open(path, err, sizeof err);
    CHECK(mdb != NULL);
    if (hl_license_available())
        CHECK(hl_license_activate_for_test(mdb, 86400) == HL_OK);
    int64_t mc, mp, mwh;
    CHECK(hl_create_contact(mdb, "1", "مشتری", "customer", "", 0, &mc) == HL_OK);
    CHECK(hl_create_product(mdb, "A", "الف", "عدد", 0, 100, 200, 0, &mp) == HL_OK);
    CHECK(hl_create_warehouse(mdb, "W", "اصلی", &mwh) == HL_OK);
    CHECK(hl_opening_stock(mdb, mp, mwh, 10000, 100, "2026-01-01", &doc) == HL_OK);
    hl_line ml = {mp, 1000, 200, 0};
    hl_invoice msale = {.kind = HL_DOC_SALE, .contact_id = mc,
        .warehouse_id = mwh, .date = "2026-01-02",
        .idempotency_key = "mig-1", .lines = &ml, .line_count = 1};
    int64_t msale_id;
    CHECK(hl_post_invoice(mdb, &msale, &msale_id) == HL_OK);
    hl_close(mdb);
    sqlite3 *raw = NULL;
    CHECK(sqlite3_open(path, &raw) == SQLITE_OK);
    char *sqlerr = NULL;
    CHECK(sqlite3_exec(raw,
        "ALTER TABLE document_lines DROP COLUMN discount_bps;"
        "ALTER TABLE document_lines DROP COLUMN discount_amount;"
        "DELETE FROM schema_migrations WHERE version=5;",
        NULL, NULL, &sqlerr) == SQLITE_OK);
    sqlite3_close(raw);
    mdb = hl_open(path, err, sizeof err);
    CHECK(mdb != NULL);
    CHECK(hl_document_info_get(mdb, msale_id, &info) == HL_OK);
    CHECK(info.total == 200 && info.item_discount == 0);
    CHECK(hl_document_line_discount_bps(mdb, msale_id, mp, &bps) == HL_OK &&
          bps == 0);
    hl_close(mdb);
    remove(path); remove("helium-item-discount-migration.db-wal");
    remove("helium-item-discount-migration.db-shm");
    remove("helium-item-discount-migration.db.license");
    remove("helium-item-discount-migration.db.license.key");

    hl_close(db);
    printf("item discount percent ok\n");
    return 0;
}

/* User profiles: creator stamped from session, assignee chosen,
 * invoice-grouped chronological timeline, Jalali timestamps. */
static int user_profiles(void) {
    hl_db *db = NULL;
    /* Known Jalali timestamp conversion incl. timezone boundary. */
    char ts[32];
#ifndef _WIN32
    setenv("TZ", "Asia/Tehran", 1);
    tzset();
    CHECK(hl_utc_to_jalali_timestamp("2024-03-19 20:29:59", ts,
                                     sizeof ts) == HL_OK);
    CHECK(strcmp(ts, "1402/12/29 23:59:59") == 0);
    CHECK(hl_utc_to_jalali_timestamp("2024-03-19 20:30:00", ts,
                                     sizeof ts) == HL_OK);
    CHECK(strcmp(ts, "1403/01/01 00:00:00") == 0);
    char ts_fa[64];
    hl_fmt_jalali_timestamp_fa(ts_fa, sizeof ts_fa, ts);
    CHECK(strstr(ts_fa, "۱۴۰۳/۰۱/۰۱") != NULL);
#endif
    const char *path = "helium-profiles-test.db";
    remove_db_files(path);
    remove("helium-profiles-test.db.license");
    remove("helium-profiles-test.db.license.key");
    char err[256] = "";
    db = hl_open(path, err, sizeof err);
    CHECK(db != NULL);
    hl_setup st = {.business_name = "کسب‌وکار پروفایل", .currency = "تومان",
        .fiscal_name = "۱۴۰۵", .fiscal_start = "2026-03-21",
        .fiscal_end = "2027-03-20", .warehouse_name = "انبار",
        .cash_account_name = "صندوق", .bank_account_name = "",
        .owner_username = "مالک"};
    CHECK(hl_setup_business(db, &st) == HL_OK);
    if (hl_license_available())
        CHECK(hl_license_activate_for_test(db, 86400) == HL_OK);
    int64_t owner_id = 0, acc_id, viewer_id;
    CHECK(hl_current_user_id(db, &owner_id) == HL_OK && owner_id > 0);
    CHECK(hl_create_user(db, "acc", "accountant", &acc_id) == HL_OK);
    CHECK(hl_create_user(db, "view", "viewer", &viewer_id) == HL_OK);
    int64_t contact, product, doc;
    CHECK(hl_create_contact(db, "1", "مشتری", "customer", "", 0,
                            &contact) == HL_OK);
    CHECK(hl_create_product(db, "P", "کالا", "عدد", 0, 100, 100000, 0,
                            &product) == HL_OK);
    hl_named whs[4], cashes[4]; int nw = 0, nc = 0;
    CHECK(hl_list_warehouses(db, whs, 4, &nw) == HL_OK && nw == 1);
    CHECK(hl_list_cash_accounts(db, cashes, 4, &nc) == HL_OK && nc == 1);
    int64_t wh = whs[0].id, cash = cashes[0].id;
    CHECK(hl_opening_stock(db, product, wh, 100000, 100, "2026-01-01",
                           &doc) == HL_OK);
    /* 1. Owner creates sale A assigned to accountant, immediate 200k. */
    hl_line l5 = {product, 5000, 100000, 0};
    hl_invoice sale_a = {.kind = HL_DOC_SALE, .contact_id = contact,
        .warehouse_id = wh, .date = "2026-01-02", .paid_amount = 200000,
        .cash_account_id = cash, .assigned_user_id = acc_id,
        .idempotency_key = "prof-a", .lines = &l5, .line_count = 1};
    int64_t a_id;
    CHECK(hl_post_invoice(db, &sale_a, &a_id) == HL_OK);
    hl_document_info info;
    CHECK(hl_document_info_get(db, a_id, &info) == HL_OK);
    CHECK(info.created_by_user_id == owner_id &&
          info.assigned_user_id == acc_id);
    CHECK(info.immediate_paid == 200000 && info.paid == 200000 &&
          info.remaining == 300000);
    /* Stored Jalali timestamp shape YYYY/MM/DD HH:MM:SS. */
    CHECK(strlen(info.created_at_jalali) == 19 &&
          info.created_at_jalali[4] == '/' &&
          info.created_at_jalali[7] == '/' &&
          info.created_at_jalali[10] == ' ' &&
          info.created_at_jalali[13] == ':' &&
          info.created_at_jalali[16] == ':');
    /* Unknown assignee rejected. */
    hl_invoice bad = sale_a;
    bad.assigned_user_id = 99999; bad.idempotency_key = "prof-bad";
    CHECK(hl_post_invoice(db, &bad, &doc) == HL_ERR_VALIDATION);
    /* 2. Accountant receipts 100k allocated to A, assigned to owner. */
    CHECK(hl_session_start(db, "acc") == HL_OK);
    int64_t pay1;
    CHECK(hl_post_payment_assigned(db, 1, contact, cash, 100000,
                                   "2026-01-03", a_id, owner_id,
                                   "prof-pay1", &pay1) == HL_OK);
    /* 3. Accountant creates sale B assigned to self. */
    hl_line l3 = {product, 3000, 100000, 0};
    hl_invoice sale_b = {.kind = HL_DOC_SALE, .contact_id = contact,
        .warehouse_id = wh, .date = "2026-01-04",
        .assigned_user_id = acc_id, .idempotency_key = "prof-b",
        .lines = &l3, .line_count = 1};
    int64_t b_id;
    CHECK(hl_post_invoice(db, &sale_b, &b_id) == HL_OK);
    /* 4. Owner receipts 50k allocated to B (assigned acc) and a
     * standalone 70k receipt assigned acc. */
    CHECK(hl_session_start(db, "مالک") == HL_OK);
    int64_t pay2, pay3;
    CHECK(hl_post_payment_assigned(db, 1, contact, cash, 50000,
                                   "2026-01-05", b_id, acc_id,
                                   "prof-pay2", &pay2) == HL_OK);
    CHECK(hl_post_payment_assigned(db, 1, contact, cash, 70000,
                                   "2026-01-06", 0, acc_id,
                                   "prof-pay3", &pay3) == HL_OK);
    /* 5. Accountant returns 1 from B, assigned to owner. */
    CHECK(hl_session_start(db, "acc") == HL_OK);
    hl_line l1 = {product, 1000, 100000, 0};
    hl_invoice ret = {.kind = HL_DOC_RETURN_SALE, .contact_id = contact,
        .warehouse_id = wh, .date = "2026-01-07",
        .original_document_id = b_id, .assigned_user_id = owner_id,
        .idempotency_key = "prof-ret", .lines = &l1, .line_count = 1};
    int64_t ret_id;
    CHECK(hl_post_invoice(db, &ret, &ret_id) == HL_OK);

    /* Accountant timeline: exact grouping/order. */
    hl_profile_event ev[16]; int n = 0;
    CHECK(hl_user_profile_timeline(db, acc_id, HL_PROFILE_ALL, 0, ev, 16,
                                   &n) == HL_OK);
    CHECK(n == 7);
    CHECK(ev[0].type == HL_PROFILE_EVENT_INVOICE &&
          ev[0].document_id == a_id && ev[0].remaining == 200000);
    CHECK(ev[1].type == HL_PROFILE_EVENT_IMMEDIATE &&
          ev[1].document_id == a_id && ev[1].amount == 200000);
    CHECK(ev[2].type == HL_PROFILE_EVENT_PAYMENT &&
          ev[2].document_id == pay1 && ev[2].amount == 100000 &&
          ev[2].related_document_id == a_id);
    CHECK(ev[3].type == HL_PROFILE_EVENT_INVOICE &&
          ev[3].document_id == b_id);
    CHECK(ev[4].type == HL_PROFILE_EVENT_PAYMENT &&
          ev[4].document_id == pay2 && ev[4].amount == 50000);
    CHECK(ev[5].type == HL_PROFILE_EVENT_RETURN &&
          ev[5].document_id == ret_id);
    CHECK(ev[6].type == HL_PROFILE_EVENT_PAYMENT &&
          ev[6].document_id == pay3 && ev[6].related_document_id == 0);
    for (int i = 0; i < n; i++)
        CHECK(strlen(ev[i].created_at_jalali) == 19);
    /* Filters. */
    CHECK(hl_user_profile_timeline(db, acc_id, HL_PROFILE_RECEIPTS, 0,
                                   ev, 16, &n) == HL_OK && n == 4);
    CHECK(hl_user_profile_timeline(db, acc_id, HL_PROFILE_INVOICES, 0,
                                   ev, 16, &n) == HL_OK && n == 3);
    /* Summary: no double-count of immediate settlement. */
    hl_user_profile prof;
    CHECK(hl_user_profile_get(db, acc_id, &prof) == HL_OK);
    CHECK(prof.invoice_count == 2 && prof.invoice_total == 800000);
    CHECK(prof.receipt_count == 3 && prof.receipt_total == 320000);
    CHECK(prof.open_amount == 450000 && prof.standalone_count == 1);
    /* Permissions: accountant own only. */
    CHECK(hl_user_profile_get(db, owner_id, &prof) == HL_ERR_PERMISSION);
    CHECK(hl_user_profile_get(db, 0, &prof) == HL_ERR_PERMISSION);
    CHECK(hl_user_profile_timeline(db, owner_id, HL_PROFILE_ALL, 0, ev,
                                   16, &n) == HL_ERR_PERMISSION);
    /* Viewer: own profile only, cannot create/assign. */
    CHECK(hl_session_start(db, "view") == HL_OK);
    CHECK(hl_user_profile_get(db, viewer_id, &prof) == HL_OK);
    CHECK(hl_user_profile_get(db, acc_id, &prof) == HL_ERR_PERMISSION);
    hl_invoice vsale = sale_b;
    vsale.idempotency_key = "prof-viewer";
    CHECK(hl_post_invoice(db, &vsale, &doc) == HL_ERR_PERMISSION);
    CHECK(hl_post_payment_assigned(db, 1, contact, cash, 1000,
                                   "2026-01-08", 0, viewer_id,
                                   "prof-vpay", &doc) == HL_ERR_PERMISSION);
    /* Owner sees everyone, incl. related-but-not-assigned events. */
    CHECK(hl_session_start(db, "مالک") == HL_OK);
    CHECK(hl_user_profile_timeline(db, owner_id, HL_PROFILE_ALL, 0, ev,
                                   16, &n) == HL_OK);
    int saw_pay1 = 0, saw_ret = 0, saw_immediate = 0;
    for (int i = 0; i < n; i++) {
        if (ev[i].document_id == pay1) saw_pay1 = 1;
        if (ev[i].document_id == ret_id) saw_ret = 1;
        if (ev[i].type == HL_PROFILE_EVENT_IMMEDIATE) saw_immediate = 1;
    }
    CHECK(saw_pay1 && saw_ret && !saw_immediate);
    hl_close(db);
    remove_db_files(path);
    remove("helium-profiles-test.db.license");
    remove("helium-profiles-test.db.license.key");

    /* Migration v6: legacy DB (v6 columns dropped) backfills from
     * audit actor only where it reliably maps to a user. */
    const char *mpath = "helium-profiles-mig.db";
    remove_db_files(mpath);
    remove("helium-profiles-mig.db.license");
    remove("helium-profiles-mig.db.license.key");
    db = hl_open(mpath, err, sizeof err);
    CHECK(db != NULL);
    CHECK(hl_setup_business(db, &st) == HL_OK);
    if (hl_license_available())
        CHECK(hl_license_activate_for_test(db, 86400) == HL_OK);
    int64_t macc;
    CHECK(hl_create_user(db, "acc", "accountant", &macc) == HL_OK);
    CHECK(hl_create_contact(db, "1", "مشتری", "customer", "", 0,
                            &contact) == HL_OK);
    CHECK(hl_create_product(db, "P", "کالا", "عدد", 0, 100, 100000, 0,
                            &product) == HL_OK);
    CHECK(hl_list_warehouses(db, whs, 4, &nw) == HL_OK && nw == 1);
    CHECK(hl_list_cash_accounts(db, cashes, 4, &nc) == HL_OK && nc == 1);
    wh = whs[0].id; cash = cashes[0].id;
    CHECK(hl_opening_stock(db, product, wh, 100000, 100, "2026-01-01",
                           &doc) == HL_OK);
    hl_invoice msale = {.kind = HL_DOC_SALE, .contact_id = contact,
        .warehouse_id = wh, .date = "2026-01-02", .paid_amount = 150000,
        .cash_account_id = cash, .idempotency_key = "mig-sale",
        .lines = &l5, .line_count = 1};
    int64_t msale_id, mpay_id;
    CHECK(hl_post_invoice(db, &msale, &msale_id) == HL_OK);
    CHECK(hl_post_payment(db, 1, contact, cash, 100000, "2026-01-03",
                          msale_id, "mig-pay", &mpay_id) == HL_OK);
    hl_close(db);
    sqlite3 *raw = NULL;
    CHECK(sqlite3_open(mpath, &raw) == SQLITE_OK);
    char sql[2048];
    snprintf(sql, sizeof sql,
        "DROP INDEX idx_docs_assigned; DROP INDEX idx_docs_creator;"
        "DROP INDEX idx_payments_assigned;"
        "ALTER TABLE documents DROP COLUMN created_at_jalali;"
        "ALTER TABLE documents DROP COLUMN created_by_user_id;"
        "ALTER TABLE documents DROP COLUMN assigned_user_id;"
        "ALTER TABLE documents DROP COLUMN immediate_paid_amount;"
        "ALTER TABLE documents DROP COLUMN immediate_cash_account_id;"
        "ALTER TABLE payments DROP COLUMN created_at;"
        "ALTER TABLE payments DROP COLUMN created_at_jalali;"
        "ALTER TABLE payments DROP COLUMN created_by_user_id;"
        "ALTER TABLE payments DROP COLUMN assigned_user_id;"
        "ALTER TABLE audit_logs DROP COLUMN at_jalali;"
        "ALTER TABLE journal_entries DROP COLUMN created_at_jalali;"
        "DELETE FROM schema_migrations WHERE version=6;"
        /* Sale was created over the network by acc; payment actor is
         * the legacy default that maps to nobody. */
        "UPDATE audit_logs SET actor='acc@laptop (127.0.0.1)'"
        " WHERE document_id=%lld;"
        "UPDATE audit_logs SET actor='مدیر' WHERE document_id=%lld;"
        "UPDATE documents SET created_at='2024-03-19 20:30:00'"
        " WHERE id=%lld;",
        (long long)msale_id, (long long)mpay_id, (long long)msale_id);
    char *sqlerr = NULL;
    CHECK(sqlite3_exec(raw, sql, NULL, NULL, &sqlerr) == SQLITE_OK);
    sqlite3_close(raw);
    db = hl_open(mpath, err, sizeof err);
    CHECK(db != NULL);
    CHECK(hl_document_info_get(db, msale_id, &info) == HL_OK);
    CHECK(info.created_by_user_id == macc &&
          info.assigned_user_id == macc);
    CHECK(info.immediate_paid == 150000 && info.paid == 250000 &&
          info.remaining == 250000);
#ifndef _WIN32
    CHECK(strcmp(info.created_at_jalali, "1403/01/01 00:00:00") == 0);
    unsetenv("TZ");
    tzset();
#endif
    CHECK(hl_document_info_get(db, mpay_id, &info) == HL_OK);
    CHECK(info.created_by_user_id == 0 && info.assigned_user_id == 0);
    /* Owner unassigned bucket holds the legacy payment. */
    CHECK(hl_user_profile_timeline(db, 0, HL_PROFILE_ALL, 0, ev, 16,
                                   &n) == HL_OK);
    int saw_mpay = 0;
    for (int i = 0; i < n; i++)
        if (ev[i].document_id == mpay_id) saw_mpay = 1;
    CHECK(saw_mpay);
    hl_close(db);
    remove_db_files(mpath);
    remove("helium-profiles-mig.db.license");
    remove("helium-profiles-mig.db.license.key");
    printf("user profiles ok\n");
    return 0;
}

/* Buyer profiles + payment screenshot attachments. */
static int buyer_profiles_and_attachments(void) {
    hl_db *db = NULL;
    const char *path = "helium-buyer-test.db";
    remove_db_files(path);
    remove("helium-buyer-test.db.license");
    remove("helium-buyer-test.db.license.key");
    remove("helium-buyer-backup.db");
    remove("helium-buyer-backup.db.license");
    remove("helium-buyer-backup.db.license.key");
    remove_db_files("helium-buyer-restore.db");
    remove("helium-buyer-restore.db.license");
    remove("helium-buyer-restore.db.license.key");
    char err[256] = "";
    db = hl_open(path, err, sizeof err);
    CHECK(db != NULL);
    hl_setup st = {.business_name = "کسب‌وکار خریدار", .currency = "تومان",
        .fiscal_name = "۱۴۰۵", .fiscal_start = "2026-03-21",
        .fiscal_end = "2027-03-20", .warehouse_name = "انبار",
        .cash_account_name = "صندوق", .bank_account_name = "",
        .owner_username = "مالک"};
    CHECK(hl_setup_business(db, &st) == HL_OK);
    if (hl_license_available())
        CHECK(hl_license_activate_for_test(db, 86400) == HL_OK);
    int64_t owner_id = 0, acc_id, viewer_id;
    CHECK(hl_current_user_id(db, &owner_id) == HL_OK && owner_id > 0);
    CHECK(hl_create_user(db, "acc", "accountant", &acc_id) == HL_OK);
    CHECK(hl_create_user(db, "view", "viewer", &viewer_id) == HL_OK);
    (void)viewer_id;
    int64_t buyer, supplier, product, doc;
    CHECK(hl_create_contact(db, "B1", "خریدار آزمون", "customer", "", 0,
                            &buyer) == HL_OK);
    CHECK(hl_create_contact(db, "S1", "تأمین‌کننده آزمون", "supplier", "",
                            0, &supplier) == HL_OK);
    hl_contact_details det;
    memset(&det, 0, sizeof det);
    snprintf(det.company, sizeof det.company, "شرکت آزمون");
    snprintf(det.phone, sizeof det.phone, "021000");
    snprintf(det.mobile, sizeof det.mobile, "0912000");
    snprintf(det.national_id, sizeof det.national_id, "001");
    snprintf(det.tax_id, sizeof det.tax_id, "TAX-1");
    snprintf(det.address, sizeof det.address, "تهران");
    CHECK(hl_contact_details_update(db, buyer, &det) == HL_OK);
    hl_contact_details det2;
    CHECK(hl_contact_details_get(db, buyer, &det2) == HL_OK);
    CHECK(!strcmp(det2.company, "شرکت آزمون") &&
          !strcmp(det2.tax_id, "TAX-1"));
    CHECK(hl_create_product(db, "P", "کالا", "عدد", 0, 40000, 100000, 0,
                            &product) == HL_OK);
    hl_named whs[4], cashes[4]; int nw = 0, nc = 0;
    CHECK(hl_list_warehouses(db, whs, 4, &nw) == HL_OK && nw == 1);
    CHECK(hl_list_cash_accounts(db, cashes, 4, &nc) == HL_OK && nc == 1);
    int64_t wh = whs[0].id, cash = cashes[0].id;
    CHECK(hl_opening_stock(db, product, wh, 100000, 40000, "2026-01-01",
                           &doc) == HL_OK);
    hl_line l5 = {product, 5000, 100000, 0};
    hl_invoice sale_a = {.kind = HL_DOC_SALE, .contact_id = buyer,
        .warehouse_id = wh, .date = "2026-01-02", .paid_amount = 200000,
        .cash_account_id = cash, .assigned_user_id = acc_id,
        .idempotency_key = "buyer-a", .lines = &l5, .line_count = 1};
    int64_t a_id, b_id, pay1, pay2, pay3, ret_id;
    CHECK(hl_post_invoice(db, &sale_a, &a_id) == HL_OK);
    CHECK(hl_post_payment_assigned(db, 1, buyer, cash, 100000,
                                   "2026-01-03", a_id, acc_id,
                                   "buyer-pay1", &pay1) == HL_OK);
    hl_line l3 = {product, 3000, 100000, 0};
    hl_invoice sale_b = {.kind = HL_DOC_SALE, .contact_id = buyer,
        .warehouse_id = wh, .date = "2026-01-04",
        .assigned_user_id = acc_id, .idempotency_key = "buyer-b",
        .lines = &l3, .line_count = 1};
    CHECK(hl_post_invoice(db, &sale_b, &b_id) == HL_OK);
    CHECK(hl_post_payment_assigned(db, 1, buyer, cash, 50000,
                                   "2026-01-05", b_id, acc_id,
                                   "buyer-pay2", &pay2) == HL_OK);
    CHECK(hl_post_payment_assigned(db, 1, buyer, cash, 70000,
                                   "2026-01-06", 0, acc_id,
                                   "buyer-pay3", &pay3) == HL_OK);
    hl_line l1 = {product, 1000, 100000, 0};
    hl_invoice ret = {.kind = HL_DOC_RETURN_SALE, .contact_id = buyer,
        .warehouse_id = wh, .date = "2026-01-07",
        .original_document_id = b_id, .assigned_user_id = acc_id,
        .idempotency_key = "buyer-ret", .lines = &l1, .line_count = 1};
    CHECK(hl_post_invoice(db, &ret, &ret_id) == HL_OK);

    hl_buyer_profile prof;
    CHECK(hl_buyer_profile_get(db, buyer, &prof) == HL_OK);
    CHECK(!strcmp(prof.company, "شرکت آزمون") &&
          !strcmp(prof.tax_id, "TAX-1") && !strcmp(prof.mobile, "0912000"));
    CHECK(prof.invoice_count == 2 && prof.invoiced_total == 800000);
    CHECK(prof.paid_total == 350000 && prof.standalone_total == 70000);
    CHECK(prof.returns_total == 100000 && prof.open_amount == 350000);
    CHECK(prof.balance == 280000 && prof.standalone_count == 1);
    hl_buyer_event ev[16]; int n = 0;
    CHECK(hl_buyer_profile_timeline(db, buyer, HL_PROFILE_ALL, 0, ev, 16,
                                    &n) == HL_OK);
    CHECK(n == 7);
    CHECK(ev[0].type == HL_PROFILE_EVENT_INVOICE &&
          ev[0].document_id == a_id && ev[0].paid == 300000 &&
          ev[0].remaining == 200000);
    CHECK(ev[1].type == HL_PROFILE_EVENT_IMMEDIATE &&
          ev[1].amount == 200000);
    CHECK(ev[2].type == HL_PROFILE_EVENT_PAYMENT &&
          ev[2].document_id == pay1 &&
          ev[2].related_document_id == a_id);
    CHECK(ev[3].document_id == b_id && ev[3].paid == 50000 &&
          ev[3].remaining == 150000);
    CHECK(ev[4].document_id == pay2);
    CHECK(ev[5].type == HL_PROFILE_EVENT_RETURN &&
          ev[5].document_id == ret_id);
    CHECK(ev[6].document_id == pay3 && ev[6].related_document_id == 0);
    for (int i = 0; i < n; i++)
        CHECK(strlen(ev[i].created_at_jalali) == 19);
    CHECK(hl_buyer_profile_timeline(db, buyer, HL_PROFILE_INVOICES, 0,
                                    ev, 16, &n) == HL_OK && n == 3);
    CHECK(hl_buyer_profile_timeline(db, buyer, HL_PROFILE_RECEIPTS, 0,
                                    ev, 16, &n) == HL_OK && n == 4);

    /* Supplier profile: purchase + payments + return purchase. */
    hl_line lp = {product, 2000, 40000, 0};
    hl_invoice purch = {.kind = HL_DOC_PURCHASE, .contact_id = supplier,
        .warehouse_id = wh, .date = "2026-01-08", .paid_amount = 30000,
        .cash_account_id = cash, .idempotency_key = "buyer-purch",
        .lines = &lp, .line_count = 1};
    int64_t purch_id, spay, spay2, sret_id;
    CHECK(hl_post_invoice(db, &purch, &purch_id) == HL_OK);
    CHECK(hl_post_payment(db, 0, supplier, cash, 20000, "2026-01-09",
                          purch_id, "buyer-spay", &spay) == HL_OK);
    CHECK(hl_post_payment(db, 0, supplier, cash, 5000, "2026-01-10",
                          0, "buyer-spay2", &spay2) == HL_OK);
    hl_line lr = {product, 1000, 40000, 0};
    hl_invoice sret = {.kind = HL_DOC_RETURN_PURCHASE,
        .contact_id = supplier, .warehouse_id = wh, .date = "2026-01-11",
        .original_document_id = purch_id,
        .idempotency_key = "buyer-sret", .lines = &lr, .line_count = 1};
    CHECK(hl_post_invoice(db, &sret, &sret_id) == HL_OK);
    CHECK(hl_buyer_profile_get(db, supplier, &prof) == HL_OK);
    CHECK(prof.invoiced_total == 80000 && prof.paid_total == 50000 &&
          prof.standalone_total == 5000 && prof.returns_total == 40000 &&
          prof.open_amount == 0);
    CHECK(hl_buyer_profile_timeline(db, supplier, HL_PROFILE_ALL, 0, ev,
                                    16, &n) == HL_OK && n == 5);
    CHECK(ev[0].document_id == purch_id && ev[0].kind == HL_DOC_PURCHASE);

    /* Attachments: PNG/JPEG/WebP by magic bytes, byte-exact + SHA. */
    static const unsigned char png[] = {
        137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,0,4,0,0,0,4,
        8,6,0,0,0,169,241,158,126,0,0,0,18,73,68,65,84,120,156,99,224,
        168,47,248,143,140,25,72,23,0,0,20,144,31,97,9,97,91,58,0,0,0,0,
        73,69,78,68,174,66,96,130};
    static const unsigned char jpg[] = {
        0xff,0xd8,0xff,0xe0,0,16,'J','F','I','F',0,1,1,0,0,1,0,1,0,0,
        0xff,0xd9};
    static const unsigned char webp[] = {
        'R','I','F','F',16,0,0,0,'W','E','B','P','V','P','8','L',
        5,0,0,0,0x2f,0,0,0};
    int64_t att1, att2, att3;
    CHECK(hl_attachment_add(db, a_id, pay1, "/tmp/receipt.png", png,
                            sizeof png, "رسید بانکی", acc_id,
                            &att1) == HL_OK);
    CHECK(hl_attachment_add(db, a_id, 0, "receipt.jpg", jpg, sizeof jpg,
                            "", 0, &att2) == HL_OK);
    CHECK(hl_attachment_add(db, a_id, 0, "receipt.webp", webp,
                            sizeof webp, "", 0, &att3) == HL_OK);
    hl_attachment_info items[8]; int na = 0;
    CHECK(hl_attachment_list(db, a_id, items, 8, &na) == HL_OK && na == 3);
    CHECK(!strcmp(items[0].filename, "receipt.png") &&
          !strcmp(items[0].mime, "image/png") &&
          items[0].contact_id == buyer &&
          items[0].payment_document_id == pay1 &&
          items[0].payment_id > 0 &&
          items[0].created_by_user_id == owner_id &&
          items[0].assigned_user_id == acc_id &&
          strlen(items[0].created_at_jalali) == 19 &&
          items[0].created_at_jalali[4] == '/');
    CHECK(!strcmp(items[0].sha256,
                  "8d542a39bf126bb7f6d81a3c9fe39b26721d8ee25a1ae0f1729102e0300aa150"));
    hl_attachment_info info;
    unsigned char *data = NULL; size_t size = 0;
    CHECK(hl_attachment_get(db, att1, &info, &data, &size) == HL_OK);
    CHECK(size == sizeof png && !memcmp(data, png, size));
    hl_attachment_free(data); data = NULL;
    CHECK(hl_buyer_profile_get(db, buyer, &prof) == HL_OK &&
          prof.attachment_count == 3);
    /* Invoice-block counts + cover, and document payments list. */
    CHECK(hl_buyer_profile_timeline(db, buyer, HL_PROFILE_INVOICES, 0,
                                    ev, 16, &n) == HL_OK && n == 3);
    CHECK(ev[0].document_id == a_id && ev[0].item_count == 1 &&
          ev[0].payment_count == 2 && ev[0].attachment_count == 3 &&
          ev[0].first_attachment_id == att1);
    CHECK(ev[1].document_id == b_id && ev[1].item_count == 1 &&
          ev[1].payment_count == 1 && ev[1].attachment_count == 0 &&
          ev[1].first_attachment_id == 0);
    hl_profile_event pays[8]; int np = 0;
    CHECK(hl_document_payments(db, a_id, pays, 8, &np) == HL_OK &&
          np == 2);
    CHECK(pays[0].type == HL_PROFILE_EVENT_IMMEDIATE &&
          pays[0].amount == 200000);
    CHECK(pays[1].type == HL_PROFILE_EVENT_PAYMENT &&
          pays[1].document_id == pay1 && pays[1].amount == 100000);
    CHECK(hl_document_payments(db, 999999, pays, 8, &np) ==
          HL_ERR_NOT_FOUND);
    /* Void invoice still appears as a labeled block. */
    hl_invoice sale_v = {.kind = HL_DOC_SALE, .contact_id = buyer,
        .warehouse_id = wh, .date = "2026-01-12",
        .idempotency_key = "buyer-void", .lines = &l1, .line_count = 1};
    int64_t v_id;
    CHECK(hl_post_invoice(db, &sale_v, &v_id) == HL_OK);
    CHECK(hl_void_document(db, v_id, "اشتباه") == HL_OK);
    CHECK(hl_buyer_profile_timeline(db, buyer, HL_PROFILE_INVOICES, 0,
                                    ev, 16, &n) == HL_OK && n == 4);
    CHECK(ev[3].document_id == v_id && !strcmp(ev[3].status, "voided"));
    /* Invalid magic (extension lies), oversize, wrong payment. */
    static const unsigned char not_image[] = "not an image at all......";
    int64_t dummy = 0;
    CHECK(hl_attachment_add(db, a_id, 0, "fake.png", not_image,
                            sizeof not_image - 1, "", 0, &dummy) ==
          HL_ERR_VALIDATION);
    CHECK(strstr(hl_last_error(db), "PNG") != NULL);
    unsigned char *big = malloc((size_t)HL_ATTACHMENT_MAX_BYTES + 1);
    CHECK(big != NULL);
    memcpy(big, png, sizeof png);
    memset(big + sizeof png, 0,
           (size_t)HL_ATTACHMENT_MAX_BYTES + 1 - sizeof png);
    CHECK(hl_attachment_add(db, a_id, 0, "big.png", big,
                            (size_t)HL_ATTACHMENT_MAX_BYTES + 1, "", 0,
                            &dummy) == HL_ERR_VALIDATION);
    CHECK(strstr(hl_last_error(db), "۱۰ مگابایت") != NULL);
    free(big);
    CHECK(hl_attachment_add(db, a_id, pay3, "x.png", png, sizeof png,
                            "", 0, &dummy) == HL_ERR_VALIDATION);
    /* Viewer: view only. Accountant: add/delete. */
    CHECK(hl_session_start(db, "view") == HL_OK);
    CHECK(hl_attachment_list(db, a_id, items, 8, &na) == HL_OK && na == 3);
    CHECK(hl_attachment_get(db, att1, &info, &data, &size) == HL_OK);
    hl_attachment_free(data); data = NULL;
    CHECK(hl_attachment_add(db, a_id, 0, "v.png", png, sizeof png, "",
                            0, &dummy) == HL_ERR_PERMISSION);
    CHECK(hl_attachment_delete(db, att3) == HL_ERR_PERMISSION);
    CHECK(hl_contact_details_update(db, buyer, &det) == HL_ERR_PERMISSION);
    CHECK(hl_session_start(db, "acc") == HL_OK);
    CHECK(hl_attachment_delete(db, att3) == HL_OK);
    CHECK(hl_attachment_list(db, a_id, items, 8, &na) == HL_OK && na == 2);
    CHECK(hl_session_start(db, "مالک") == HL_OK);

    /* Backup/restore retains attachment bytes. */
    CHECK(hl_backup(db, "helium-buyer-backup.db") == HL_OK);
    hl_db *db2 = hl_open("helium-buyer-restore.db", err, sizeof err);
    CHECK(db2 != NULL);
    if (hl_license_available())
        CHECK(hl_license_activate_for_test(db2, 86400) == HL_OK);
    CHECK(hl_restore(db2, "helium-buyer-backup.db") == HL_OK);
    CHECK(hl_attachment_list(db2, a_id, items, 8, &na) == HL_OK && na == 2);
    CHECK(hl_attachment_get(db2, att1, &info, &data, &size) == HL_OK);
    CHECK(size == sizeof png && !memcmp(data, png, size));
    hl_attachment_free(data); data = NULL;
    hl_close(db2);
    remove_db_files("helium-buyer-restore.db");
    remove("helium-buyer-restore.db.license");
    remove("helium-buyer-restore.db.license.key");
    hl_close(db);

    /* Migration v7: pre-v7 DB gains tax_id + attachments on open. */
    sqlite3 *raw = NULL;
    CHECK(sqlite3_open(path, &raw) == SQLITE_OK);
    char *sqlerr = NULL;
    CHECK(sqlite3_exec(raw,
        "DROP TABLE attachments;"
        "ALTER TABLE contacts DROP COLUMN tax_id;"
        "DELETE FROM schema_migrations WHERE version=7;",
        NULL, NULL, &sqlerr) == SQLITE_OK);
    sqlite3_close(raw);
    db = hl_open(path, err, sizeof err);
    CHECK(db != NULL);
    CHECK(hl_session_start(db, "مالک") == HL_OK);
    CHECK(hl_buyer_profile_get(db, buyer, &prof) == HL_OK);
    CHECK(prof.attachment_count == 0 && prof.tax_id[0] == 0);
    CHECK(hl_attachment_add(db, a_id, 0, "after-migration.png", png,
                            sizeof png, "", 0, &dummy) == HL_OK);
    CHECK(hl_attachment_list(db, a_id, items, 8, &na) == HL_OK && na == 1);
    hl_close(db);
    remove_db_files(path);
    remove("helium-buyer-test.db.license");
    remove("helium-buyer-test.db.license.key");
    remove("helium-buyer-backup.db");
    remove("helium-buyer-backup.db.license");
    remove("helium-buyer-backup.db.license.key");
    printf("buyer profiles + attachments ok\n");
    return 0;
}

static int dashboard_home(void) {
    hl_db *db = fresh();
    int64_t contact, product, wh, cash, doc;
    CHECK(hl_create_contact(db, "D1", "خریدار داشبورد", "customer", "", 0, &contact) == HL_OK);
    CHECK(hl_create_product(db, "D-1", "کالای داشبورد", "عدد", 0, 60000, 100000, 0, &product) == HL_OK);
    CHECK(hl_create_warehouse(db, "DW", "انبار داشبورد", &wh) == HL_OK);
    CHECK(hl_create_cash_account(db, "بانک داشبورد", "bank", &cash) == HL_OK);
    char today[16];
    time_t now = time(NULL);
    struct tm lt;
#if defined(_WIN32)
    localtime_s(&lt, &now);
#else
    localtime_r(&now, &lt);
#endif
    snprintf(today, sizeof today, "%04d-%02d-%02d", lt.tm_year + 1900,
             lt.tm_mon + 1, lt.tm_mday);
    CHECK(hl_opening_stock(db, product, wh, 100000, 60000, today, &doc) == HL_OK);
    hl_line ln = {product, 2000, 100000, 0};
    hl_invoice sale = {.kind = HL_DOC_SALE, .contact_id = contact,
        .warehouse_id = wh, .date = today, .paid_amount = 50000,
        .cash_account_id = cash, .lines = &ln, .line_count = 1};
    int64_t sale_id;
    CHECK(hl_post_invoice(db, &sale, &sale_id) == HL_OK);
    CHECK(hl_post_payment(db, 1, contact, cash, 30000, today, sale_id,
                          "dash-pay", &doc) == HL_OK);
    CHECK(hl_post_expense(db, 0, "اجاره", cash, 20000, today, 0, &doc) == HL_OK);
    hl_dashboard_home h;
    CHECK(hl_dashboard_home_data(db, HL_DASH_RANGE_MONTH, &h) == HL_OK);
    CHECK(h.sales_today == 200000 && h.sales_yesterday == 0);
    CHECK(h.cash_in_today == 80000);   /* immediate 50k + receipt 30k */
    CHECK(h.cash_out_today == 20000);
    CHECK(h.spark_sales[13] == 200000 && h.spark_in[13] == 80000);
    CHECK(h.month_sales[6] == 200000);
    /* profit = revenue 200k - COGS 120k - rent 20k */
    CHECK(h.month_profit[6] == 60000);
    CHECK(h.expense_total == 20000 && h.expense_count == 1);
    CHECK(!strcmp(h.expense_labels[0], "اجاره"));
    CHECK(h.account_count == 1 && h.account_balances[0] == 60000);
    CHECK(h.txn_count == 3);
    CHECK(h.txn_dirs[0] == -1); /* latest = expense out */
    CHECK(h.activity_count >= 3);
    CHECK(strlen(h.range_from) == 10 && strlen(h.range_to) == 10);
    hl_dashboard_home h2;
    CHECK(hl_dashboard_home_data(db, HL_DASH_RANGE_TODAY, &h2) == HL_OK);
    CHECK(!strcmp(h2.range_from, today) && h2.txn_count == 3);
    hl_close(db);
    printf("dashboard home ok\n");
    return 0;
}

int main(void) {
    if (acceptance()) return 1;
    if (negative_and_rollback()) return 1;
    if (purchase_transfer_expense_cheque()) return 1;
    if (setup_empty()) return 1;
    if (backup_restore_and_format()) return 1;
    if (pdf_export()) return 1;
    if (spec_acceptance_62()) return 1;
    if (session_persistence()) return 1;
    if (spec_services()) return 1;
    if (discount_percent_and_reports()) return 1;
    if (item_discount_percent()) return 1;
    if (user_profiles()) return 1;
    if (buyer_profiles_and_attachments()) return 1;
    if (dashboard_home()) return 1;
    printf("all core tests passed\n");
    return 0;
}
