#include "internal.h"

/* Sample data mirroring the design screenshots. Clearly marked sample=1;
 * created through the same posting services as real data. Idempotent. */
int hl_seed_sample(hl_db *db) {
    if (hl_scalar_i64(db, "SELECT COUNT(*) FROM contacts WHERE sample=1", 0, NULL) > 0)
        return HL_OK;
    int64_t ali, arya, sara, hdmi, mouse, kbd, adapter, wh, wh_bad, bank, cash, doc;
    hl_create_contact(db, "1001", "علی رضایی", "customer", "09121234567", 10000000, &ali);
    hl_create_contact(db, "1002", "شرکت آریا", "supplier", "02144223311", 0, &arya);
    hl_create_contact(db, "1003", "سارا احمدی", "both", "09351234567", 0, &sara);
    hl_exec(db, "UPDATE contacts SET sample=1");
    hl_create_product(db, "SKU-01", "کابل HDMI", "عدد", 0, 150000, 250000, 10000, &hdmi);
    hl_create_product(db, "SKU-02", "ماوس بی‌سیم", "عدد", 0, 300000, 450000, 5000, &mouse);
    hl_create_product(db, "SKU-03", "کیبورد USB", "عدد", 0, 480000, 680000, 5000, &kbd);
    hl_create_product(db, "SKU-04", "آداپتور", "عدد", 0, 200000, 320000, 5000, &adapter);
    hl_exec(db, "UPDATE products SET sample=1");
    hl_create_warehouse(db, "W01", "انبار اصلی", &wh);
    hl_create_warehouse(db, "W02", "انبار معیوب", &wh_bad);
    hl_exec(db, "UPDATE warehouses SET sellable=0 WHERE code='W02'");
    hl_create_cash_account(db, "صندوق اصلی", "cash", &cash);
    hl_create_cash_account(db, "بانک ملت", "bank", &bank);
    hl_set_setting(db, "business_name", "فروشگاه آریا");
    hl_set_setting(db, "fiscal_year", "۱۴۰۵");
    hl_set_setting(db, "currency", "تومان");
    hl_set_setting(db, "sample_data", "1");
    hl_exec(db, "INSERT OR IGNORE INTO fiscal_periods(name,start_date,end_date,closed) VALUES('۱۴۰۵','2026-03-21','2027-03-20',0)");
    hl_exec(db, "INSERT OR IGNORE INTO users(username,role) VALUES('فروشنده','فروش')");

    hl_opening_balance(db, ali, 5000000, "2026-11-22", &doc);
    hl_opening_balance(db, arya, -8000000, "2026-11-22", &doc);
    /* Opening stock so post-sale quantities match the screenshots (48/12/3). */
    hl_opening_stock(db, hdmi, wh, 62000, 150000, "2026-11-22", &doc);
    hl_opening_stock(db, mouse, wh, 16000, 300000, "2026-11-22", &doc);
    hl_opening_stock(db, kbd, wh, 5000, 480000, "2026-11-22", &doc);
    (void)adapter; (void)wh_bad;

    /* Sale F-101 to Sara (draft in screenshot is F-101; here posted history),
     * sale to Ali, receipt, return: contact ledger mirrors contact.png. */
    hl_line l1[] = {{hdmi, 4000, 250000}, {mouse, 2000, 450000}, {kbd, 1000, 680000}};
    hl_invoice sale = { .kind = HL_DOC_SALE, .contact_id = ali, .warehouse_id = wh,
        .date = "2026-12-01", .due_date = "2026-12-22", .discount = 80000,
        .paid_amount = 1000000, .cash_account_id = bank,
        .idempotency_key = "sample-sale-1", .note = "فروش کالا",
        .lines = l1, .line_count = 3 };
    int64_t sale_id = 0;
    hl_post_invoice(db, &sale, &sale_id);
    { char buf[32]; snprintf(buf, sizeof buf, "%lld", (long long)sale_id);
      hl_set_setting(db, "latest_sale_id", buf); }
    hl_post_payment(db, 1, ali, bank, 500000, "2026-12-02", sale_id, "sample-pay-1", &doc);
    hl_line rl[] = {{hdmi, 2000, 250000}};
    hl_invoice ret = { .kind = HL_DOC_RETURN_SALE, .contact_id = ali, .warehouse_id = wh,
        .date = "2026-12-03", .original_document_id = sale_id,
        .idempotency_key = "sample-return-1", .note = "عدم نیاز",
        .lines = rl, .line_count = 1 };
    hl_post_invoice(db, &ret, &doc);
    /* Purchase from Arya + partial payment. */
    hl_line pl[] = {{hdmi, 10000, 150000}, {mouse, 4000, 300000}};
    hl_invoice pur = { .kind = HL_DOC_PURCHASE, .contact_id = arya, .warehouse_id = wh,
        .date = "2026-11-30", .due_date = "2027-01-05",
        .idempotency_key = "sample-purchase-1", .note = "خرید کالا",
        .lines = pl, .line_count = 2 };
    int64_t pur_id = 0;
    hl_post_invoice(db, &pur, &pur_id);
    hl_post_payment(db, 0, arya, cash, 1000000, "2026-12-02", pur_id, "sample-pay-2", &doc);
    /* Quotation (no financial effect) + expense/income + cheques. */
    hl_line ql[] = {{hdmi, 2000, 250000}};
    hl_invoice quote = { .kind = HL_DOC_QUOTATION, .contact_id = sara, .warehouse_id = wh,
        .date = "2026-12-04", .idempotency_key = "sample-quote-1",
        .note = "پیش‌فاکتور", .lines = ql, .line_count = 1 };
    hl_post_invoice(db, &quote, &doc);
    hl_post_expense(db, 0, "اجاره فروشگاه", bank, 6000000, "2026-11-22", 0, &doc);
    hl_post_expense(db, 1, "درآمد خدمات جانبی", cash, 500000, "2026-11-26", 0, &doc);
    int64_t cheque;
    hl_create_cheque(db, 1, ali, "8214", "ملت", 5000000, "2026-12-22", &cheque);
    hl_create_cheque(db, 0, arya, "9211", "ملت", 8000000, "2027-01-05", &cheque);
    hl_exec(db, "UPDATE documents SET sample=1");
    return HL_OK;
}
