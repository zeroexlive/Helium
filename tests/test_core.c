#include "helium.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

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
    CHECK(hl_create_contact(db, "1001", "علی رضایی", "customer", "0912", 0, &contact) == HL_OK);
    CHECK(hl_create_product(db, "SKU-01", "کالا", "عدد", 0, 60000, 100000, 0, &product) == HL_OK);
    CHECK(hl_create_warehouse(db, "W01", "انبار اصلی", &wh) == HL_OK);
    CHECK(hl_create_cash_account(db, "بانک ملت", "bank", &cash) == HL_OK);
    /* Opening 100 @ 60,000 */
    CHECK(hl_opening_stock(db, product, wh, 100000, 60000, "2026-01-01", &doc) == HL_OK);
    /* Sale 5 @ 100,000 */
    hl_line ln = {product, 5000, 100000};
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
    hl_line rl = {product, 2000, 100000};
    hl_invoice ret = {.kind = HL_DOC_RETURN_SALE, .contact_id = contact, .warehouse_id = wh,
        .date = "2026-01-04", .original_document_id = sale_id,
        .idempotency_key = "ret-1", .lines = &rl, .line_count = 1};
    CHECK(hl_post_invoice(db, &ret, &doc) == HL_OK);
    /* Over-return rejected (only 3 remain eligible) */
    hl_line rl2 = {product, 4000, 100000};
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
    hl_line lines[2] = {{p1, 5000, 200}, {p2, 5000, 200}};
    hl_invoice sale = {.kind = HL_DOC_SALE, .contact_id = contact, .warehouse_id = wh,
        .date = "2026-01-02", .lines = lines, .line_count = 2};
    CHECK(hl_post_invoice(db, &sale, &doc) == HL_ERR_NEGATIVE_STOCK);
    hl_qty q; hl_money v, bal;
    CHECK(hl_stock(db, p1, wh, &q, &v) == HL_OK && q == 10000 && v == 1000);
    CHECK(hl_contact_balance(db, contact, &bal) == HL_OK && bal == 0);
    int balanced; CHECK(hl_journals_balanced(db, &balanced) == HL_OK && balanced);
    /* Draft has no effects. */
    hl_line one = {p1, 5000, 200};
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
    hl_line ln = {product, 10000, 500};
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
    CHECK(hl_create_cheque(db, 0, supplier, "123", "ملت", 2000, "2026-02-01", &cheque) == HL_OK);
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
static int setup_and_sample_sql(void) {
    hl_db *db = fresh();
    /* Fresh database: no business, no sample data, not configured. */
    CHECK(hl_is_configured(db) == 0);
    int64_t id;
    CHECK(hl_first_id(db, "contacts", &id) == HL_ERR_NOT_FOUND);
    CHECK(hl_first_id(db, "businesses", &id) == HL_ERR_NOT_FOUND);
    hl_dashboard d0;
    CHECK(hl_dashboard_data(db, &d0) == HL_OK && d0.net_sales == 0 &&
          d0.inventory_value == 0);
    /* Setup validation + creation. */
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
    char name[128] = "";
    CHECK(hl_get_setting(db, "business_name", name, sizeof name) == HL_OK);
    CHECK(strcmp(name, "فروشگاه تست") == 0);
    hl_close(db);

    /* Sample data comes from data/sample.sql only, on explicit request. */
    db = fresh();
    CHECK(hl_is_configured(db) == 0);
    CHECK(hl_seed_sample(db) == HL_OK);
    CHECK(hl_seed_sample(db) == HL_OK); /* idempotent */
    CHECK(hl_is_configured(db) == 1);
    hl_dashboard d;
    CHECK(hl_dashboard_data(db, &d) == HL_OK);
    CHECK(d.net_sales == 2000000);
    CHECK(d.inventory_value == 17820000);
    CHECK(d.receivable == 500000);
    CHECK(d.payable == 1700000);
    int balanced; CHECK(hl_journals_balanced(db, &balanced) == HL_OK && balanced);
    hl_chart ch;
    CHECK(hl_chart_data(db, &ch) == HL_OK);
    hl_money chart_sales = 0;
    for (int i = 0; i < 6; i++) chart_sales += ch.sales[i];
    CHECK(chart_sales == d.net_sales);
    hl_close(db);
    printf("setup/sample-sql/chart ok\n");
    return 0;
}
static int backup_restore_and_format(void) {
    char err[256] = "";
    remove("helium-test.db"); remove("helium-test-backup.db");
    hl_db *db = hl_open("helium-test.db", err, sizeof err);
    CHECK(db != NULL);
    CHECK(hl_seed_sample(db) == HL_OK);
    CHECK(hl_seed_sample(db) == HL_OK); /* idempotent */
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
    CHECK(hl_seed_sample(db) == HL_OK);
    char idbuf[32] = "";
    CHECK(hl_get_setting(db, "latest_sale_id", idbuf, sizeof idbuf) == HL_OK);
    int64_t sale_id = atoll(idbuf);
    CHECK(sale_id > 0);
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
        free(data);
        remove(paths[i]);
    }
    CHECK(hl_export_invoice_pdf(db, 999999, "x.pdf", HL_PAGE_A4)
          == HL_ERR_NOT_FOUND);
    hl_close(db);
    printf("pdf export ok\n");
    return 0;
}
int main(void) {
    if (acceptance()) return 1;
    if (negative_and_rollback()) return 1;
    if (purchase_transfer_expense_cheque()) return 1;
    if (setup_and_sample_sql()) return 1;
    if (backup_restore_and_format()) return 1;
    if (pdf_export()) return 1;
    printf("all core tests passed\n");
    return 0;
}
