/* UI Action Contract v2: dispatch registry + two-record oracles.
 * Row actions must affect exactly the payload record; siblings must
 * not fire. Uses a disposable in-memory/temp database. */
#include "helium.h"
#include "../src/ui/action_dispatch.h"
#include <stdio.h>
#include <string.h>
#include <assert.h>

static int failures;
#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); failures++; } } while (0)

int main(void) {
    int h = 0;
    /* Registry: known ids resolve, unknown ids are blockers. */
    CHECK(hl_action_resolve("cash.new", &h) && h == HL_ACT_PRIMARY);
    CHECK(hl_action_resolve("cash.transfer", &h) && h == HL_ACT_PRIMARY);
    CHECK(strcmp("cash.new", "cash.transfer") != 0);
    CHECK(hl_action_resolve("shell.nav-sales", &h) && h == HL_ACT_NAV);
    CHECK(hl_action_resolve("sales.detail", &h) && h == HL_ACT_ROW_DETAIL);
    CHECK(hl_action_resolve("journal.detail", &h) && h == HL_ACT_ROW_DETAIL);
    CHECK(hl_action_resolve("products.kardex", &h) && h == HL_ACT_ROW_KARDEX);
    CHECK(hl_action_resolve("contact.payments-tab", &h) && h == HL_ACT_CONTACT);
    CHECK(!hl_action_resolve("sales.bogus-action", &h));
    CHECK(!hl_action_resolve("", &h));
    CHECK(!hl_action_resolve(NULL, &h));
    /* No duplicate registry ids. */
    for (size_t i = 0; i < sizeof HL_ACTIONS / sizeof HL_ACTIONS[0]; i++)
        for (size_t j = i + 1; j < sizeof HL_ACTIONS / sizeof HL_ACTIONS[0]; j++)
            CHECK(strcmp(HL_ACTIONS[i].id, HL_ACTIONS[j].id) != 0);
    /* Correction dispatch by actual kind, never hardwired sale-edit. */
    CHECK(!strcmp(hl_editor_route_for_doc_kind(HL_DOC_SALE), "sale-edit"));
    CHECK(!strcmp(hl_editor_route_for_doc_kind(HL_DOC_PURCHASE), "purchase-edit"));
    CHECK(!strcmp(hl_editor_route_for_doc_kind(HL_DOC_RETURN_SALE), "return-edit"));
    CHECK(!strcmp(hl_editor_route_for_doc_kind(HL_DOC_QUOTATION), "quotation"));
    CHECK(hl_editor_route_for_doc_kind(HL_DOC_PAYMENT) == NULL);
    CHECK(hl_editor_route_for_doc_kind(HL_DOC_MANUAL) == NULL);
    CHECK(!strcmp(hl_detail_route_for_doc_kind(HL_DOC_MANUAL), "journal-detail"));

    char err[256] = "";
    hl_db *db = hl_open(":memory:", err, sizeof err);
    CHECK(db != NULL);
    if (!db) return 1;
    hl_setup st = {.business_name = "Test", .currency = "تومان",
        .fiscal_name = "1405", .fiscal_start = "2026-03-21",
        .fiscal_end = "2027-03-20", .warehouse_name = "Main",
        .cash_account_name = "Cash", .bank_account_name = "Bank",
        .owner_username = "owner"};
    CHECK(hl_setup_business(db, &st) == HL_OK);
    int64_t wh = 0, cash = 0;
    CHECK(hl_first_id(db, "warehouses", &wh) == HL_OK);
    CHECK(hl_first_id(db, "cash_accounts", &cash) == HL_OK);
    /* Two distinct contacts/products/invoices. */
    int64_t ca = 0, cb = 0, pa = 0, pb = 0;
    CHECK(hl_create_contact(db, "A1", "Contact A", "customer", "0911", 0, &ca) == HL_OK);
    CHECK(hl_create_contact(db, "B1", "Contact B", "customer", "0922", 0, &cb) == HL_OK);
    CHECK(hl_create_product(db, "PA", "Product A", "عدد", 0, 60000, 100000, 0, &pa) == HL_OK);
    CHECK(hl_create_product(db, "PB", "Product B", "عدد", 0, 1000, 2000, 0, &pb) == HL_OK);
    int64_t doc = 0;
    CHECK(hl_opening_stock(db, pa, wh, 100000, 60000, "2026-04-01", &doc) == HL_OK);
    hl_line line = {.product_id = pa, .qty_milli = 5000, .unit_price = 100000};
    hl_invoice inv = {.kind = HL_DOC_SALE, .contact_id = ca, .warehouse_id = wh,
        .date = "2026-04-02", .lines = &line, .line_count = 1};
    int64_t sale_a = 0, sale_b = 0;
    CHECK(hl_post_invoice(db, &inv, &sale_a) == HL_OK);
    inv.contact_id = cb;
    CHECK(hl_post_invoice(db, &inv, &sale_b) == HL_OK);
    CHECK(sale_a != sale_b);
    /* Archive A only; B untouched (sibling oracle). */
    CHECK(hl_set_contact_archived(db, ca, 1) == HL_OK);
    hl_named cs[8]; int nc = 0;
    CHECK(hl_list_contacts(db, cs, 8, &nc) == HL_OK);
    for (int i = 0; i < nc; i++) {
        if (cs[i].id == ca) CHECK(cs[i].archived == 1);
        if (cs[i].id == cb) CHECK(cs[i].archived == 0);
    }
    /* Contact tabs scoped: A invoices contain sale_a, not sale_b. */
    hl_table t;
    CHECK(hl_contact_documents_table(db, ca, 1, &t) == HL_OK);
    hl_document_info ia, ib;
    CHECK(hl_document_info_get(db, sale_a, &ia) == HL_OK);
    CHECK(hl_document_info_get(db, sale_b, &ib) == HL_OK);
    int seen_a = 0, seen_b = 0;
    for (int r = 0; r < t.rows; r++) {
        if (!strcmp(t.cells[r * t.cols], ia.number)) seen_a = 1;
        if (!strcmp(t.cells[r * t.cols], ib.number)) seen_b = 1;
    }
    CHECK(seen_a && !seen_b);
    hl_table_free(&t);
    /* Kardex scoped to product A only has movements; B none. */
    CHECK(hl_stock_ledger_table(db, pa, &t) == HL_OK && t.rows > 0);
    hl_table_free(&t);
    CHECK(hl_stock_ledger_table(db, pb, &t) == HL_OK && t.rows == 0);
    hl_table_free(&t);
    /* Duplicate sale_b only: new draft for B, A unchanged count. */
    int64_t draft = 0;
    CHECK(hl_duplicate_document(db, sale_b, &draft) == HL_OK);
    hl_document_info idr;
    CHECK(hl_document_info_get(db, draft, &idr) == HL_OK);
    CHECK(idr.contact_id == cb && !strcmp(idr.status, "draft"));
    /* Void sale_a blocked? No deps: void A, B remains posted. */
    CHECK(hl_void_document(db, sale_a, "test") == HL_OK);
    CHECK(hl_document_info_get(db, sale_a, &ia) == HL_OK && strcmp(ia.status, "posted") != 0);
    CHECK(hl_document_info_get(db, sale_b, &ib) == HL_OK && !strcmp(ib.status, "posted"));
    /* Journal detail read-only lines exist for a journal entry. */
    int64_t jid = 0;
    CHECK(hl_find_journal_by_number(db, ib.number, &jid) == HL_OK && jid > 0);
    CHECK(hl_journal_lines_table(db, jid, &t) == HL_OK && t.rows >= 2);
    hl_table_free(&t);
    /* Cash new vs transfer: creating account does not move money. */
    int64_t cash2 = 0;
    CHECK(hl_create_cash_account(db, "Petty", "cash", &cash2) == HL_OK);
    hl_named accts[8]; int na = 0;
    CHECK(hl_list_cash_accounts(db, accts, 8, &na) == HL_OK);
    for (int i = 0; i < na; i++)
        if (accts[i].id == cash2) CHECK(accts[i].balance == 0);
    /* Cheque lifecycle: register open, settle transitions status. */
    int64_t chq = 0;
    CHECK(hl_create_cheque(db, 1, cb, "CH-1", "Bank", 50000, "2026-05-01", &chq) == HL_OK);
    int64_t found = 0;
    CHECK(hl_find_cheque_by_number(db, "CH-1", &found) == HL_OK && found == chq);
    CHECK(hl_settle_cheque(db, chq, cash, "2026-05-01") == HL_OK);
    CHECK(hl_route_table(db, "cheques", &t) == HL_OK);
    int settled = 0;
    for (int r = 0; r < t.rows; r++)
        if (!strcmp(t.cells[r * t.cols], "CH-1"))
            settled = strstr(t.cells[r * t.cols + 5], "وصول") != NULL;
    CHECK(settled);
    hl_table_free(&t);
    /* Quotation has no financial effect. */
    hl_money before = 0, after = 0;
    hl_net_sales(db, &before);
    inv.kind = HL_DOC_QUOTATION; inv.contact_id = cb; inv.paid_amount = 99999;
    int64_t quote = 0;
    CHECK(hl_post_invoice(db, &inv, &quote) == HL_OK);
    hl_net_sales(db, &after);
    CHECK(before == after);
    hl_close(db);
    printf(failures ? "actions: %d failures\n" : "actions: all passed\n", failures);
    return failures ? 1 : 0;
}
