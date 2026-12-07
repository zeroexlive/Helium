/* Helium core API. Money is signed int64 minor units (toman by
 * default); quantities are signed int64 milli-units (1000 = 1 unit).
 * No floating point is ever used for money or quantities. */
#ifndef HELIUM_H
#define HELIUM_H
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef struct hl_db hl_db;
typedef int64_t hl_money;
typedef int64_t hl_qty; /* milli-units */

enum {
    HL_OK = 0,
    HL_OK_DUPLICATE = 1, /* idempotency key already posted; existing id returned */
    HL_ERR = -1,
    HL_ERR_VALIDATION = -2,
    HL_ERR_NEGATIVE_STOCK = -3,
    HL_ERR_OVER_RETURN = -4,
    HL_ERR_OVERFLOW = -5,
    HL_ERR_NOT_FOUND = -6,
    HL_ERR_CLOSED_PERIOD = -7,
    HL_ERR_OVER_ALLOCATION = -8,
    HL_ERR_LICENSE = -9, /* no valid entitlement: read-only */
    HL_ERR_PERMISSION = -10 /* role may not view/perform this */
};

enum hl_doc_kind {
    HL_DOC_SALE = 1, HL_DOC_PURCHASE = 2, HL_DOC_RETURN_SALE = 3,
    HL_DOC_RETURN_PURCHASE = 4, HL_DOC_QUOTATION = 5, HL_DOC_PAYMENT = 6,
    HL_DOC_EXPENSE = 7, HL_DOC_TRANSFER_CASH = 8, HL_DOC_STOCK = 9,
    HL_DOC_CHEQUE = 10, HL_DOC_MANUAL = 11, HL_DOC_OPENING = 12
};

/* Checked arithmetic (return HL_ERR_OVERFLOW). */
int hl_add_money(hl_money a, hl_money b, hl_money *out);
int hl_mul_qty_price(hl_qty qty_milli, hl_money unit_price, hl_money *out);

hl_db *hl_open(const char *path, char *err, size_t err_cap);
void hl_close(hl_db *db);
const char *hl_last_error(hl_db *db);
int hl_backup(hl_db *db, const char *dest_path);
int hl_restore(hl_db *db, const char *src_path);
/* No sample or predefined business data exists in this application.
 * A fresh database is empty until the user completes setup. */

/* First-run setup: a fresh database has no business row and is not
 * configured; the UI must show setup instead of the main page. */
int hl_is_configured(hl_db *db);
typedef struct {
    const char *business_name;
    const char *currency;       /* display currency, e.g. تومان or ریال */
    const char *fiscal_name;
    const char *fiscal_start;   /* canonical Gregorian YYYY-MM-DD */
    const char *fiscal_end;     /* canonical Gregorian YYYY-MM-DD */
    const char *warehouse_name;
    const char *cash_account_name;
    const char *bank_account_name; /* may be NULL/empty */
    const char *owner_username;
} hl_setup;
int hl_setup_business(hl_db *db, const hl_setup *setup);

/* Persisted local session, stored in the settings table (session.*
 * keys: state, username, user_id, business_name, login_at, updated_at).
 * No password or token is ever stored. Lifecycle:
 *   unconfigured DB          -> HL_SESSION_NONE (UI shows initial setup)
 *   setup completed / login  -> HL_SESSION_ACTIVE (next launch: dashboard)
 *   explicit lock            -> HL_SESSION_LOCKED (survives restart;
 *                               unlock only via successful login)
 *   logout                   -> HL_SESSION_LOGGED_OUT (next launch: login,
 *                               config kept, username/business remembered
 *                               for prefill)
 * A configured database from before sessions existed (no session.state)
 * is migrated on first read to an ACTIVE session for the owner, so
 * existing users are not forced through setup or login. */
enum hl_session_state {
    HL_SESSION_NONE = 0, HL_SESSION_ACTIVE = 1,
    HL_SESSION_LOCKED = 2, HL_SESSION_LOGGED_OUT = 3
};
typedef struct {
    int state; /* enum hl_session_state */
    int64_t user_id; /* 0 when logged out / unknown */
    char username[128];      /* current or last user (login prefill) */
    char business_name[128]; /* remembered business (login prefill) */
    char login_at[32];       /* UTC YYYY-MM-DD HH:MM:SS, may be empty */
    char updated_at[32];
} hl_session;
int hl_session_get(hl_db *db, hl_session *out);
/* Start/save an active session for an existing active user (login and
 * setup completion). HL_ERR_NOT_FOUND if the user does not exist. */
int hl_session_start(hl_db *db, const char *username);
int hl_session_lock(hl_db *db);
int hl_session_logout(hl_db *db);

int hl_create_contact(hl_db *db, const char *code, const char *name,
                      const char *kind, const char *phone, hl_money credit_limit,
                      int64_t *out_id);
int hl_create_product(hl_db *db, const char *sku, const char *name,
                      const char *unit, int is_service, hl_money purchase_price,
                      hl_money sale_price, hl_qty low_stock_milli, int64_t *out_id);
int hl_create_warehouse(hl_db *db, const char *code, const char *name, int64_t *out_id);
int hl_create_cash_account(hl_db *db, const char *name, const char *kind, int64_t *out_id);
int hl_set_setting(hl_db *db, const char *key, const char *value);
int hl_get_setting(hl_db *db, const char *key, char *out, size_t cap);
int hl_first_id(hl_db *db, const char *table, int64_t *out_id);

typedef struct {
    int64_t product_id;
    hl_qty qty_milli;
    hl_money unit_price;
    int discount_bps; /* per-item discount percent, 1000 = 10% */
} hl_line;

typedef struct {
    int kind; /* HL_DOC_SALE/PURCHASE/RETURN_*/ 
    int64_t contact_id;
    int64_t warehouse_id;
    const char *date;      /* canonical Gregorian YYYY-MM-DD */
    const char *due_date;  /* may be NULL */
    int discount_bps;      /* document discount percent, 1000 = 10% */
    int tax_bps;           /* e.g. 1000 = 10% */
    hl_money paid_amount;  /* immediate cash settlement, may be 0 */
    int64_t cash_account_id;
    int64_t original_document_id; /* returns only */
    int64_t assigned_user_id;     /* 0 = current authenticated user */
    const char *idempotency_key;  /* may be NULL */
    const char *note;
    const hl_line *lines;
    int line_count;
} hl_invoice;

/* Post (or, for HL_DOC_QUOTATION / hl_create_draft, store with no effects). */
int hl_post_invoice(hl_db *db, const hl_invoice *inv, int64_t *out_doc_id);
int hl_create_draft(hl_db *db, const hl_invoice *inv, int64_t *out_doc_id);
/* Receipt (is_receipt=1: Dr cash Cr AR) or payment (Dr AP Cr cash).
 * alloc_document_id 0 = unapplied advance. */
int hl_post_payment(hl_db *db, int is_receipt, int64_t contact_id,
                    int64_t cash_account_id, hl_money amount, const char *date,
                    int64_t alloc_document_id, const char *idempotency_key,
                    int64_t *out_doc_id);
/* Same, with an explicit assignee (0 = current authenticated user).
 * The creator is always stamped by core/host from the authenticated
 * session/connection and is never accepted from the caller. */
int hl_post_payment_assigned(hl_db *db, int is_receipt, int64_t contact_id,
                             int64_t cash_account_id, hl_money amount,
                             const char *date, int64_t alloc_document_id,
                             int64_t assigned_user_id,
                             const char *idempotency_key,
                             int64_t *out_doc_id);
int hl_post_expense(hl_db *db, int is_income, const char *category,
                    int64_t cash_account_id, hl_money amount, const char *date,
                    int64_t contact_id, int64_t *out_doc_id);
int hl_cash_transfer(hl_db *db, int64_t from_cash, int64_t to_cash,
                     hl_money amount, const char *date, int64_t *out_doc_id);
/* Manual stock in/out. delta>0 receipt at unit_cost; delta<0 issue at avg. */
int hl_stock_adjust(hl_db *db, int64_t product_id, int64_t warehouse_id,
                    hl_qty delta_milli, hl_money unit_cost, const char *date,
                    const char *reason, int64_t *out_doc_id);
int hl_opening_stock(hl_db *db, int64_t product_id, int64_t warehouse_id,
                     hl_qty qty_milli, hl_money unit_cost, const char *date,
                     int64_t *out_doc_id);
int hl_stock_transfer(hl_db *db, int64_t product_id, int64_t from_wh,
                      int64_t to_wh, hl_qty qty_milli, const char *date,
                      int64_t *out_doc_id);
int hl_create_cheque(hl_db *db, int is_received, int64_t contact_id,
                     const char *number, const char *bank, hl_money amount,
                     const char *due_date, int64_t *out_cheque_id);
int hl_settle_cheque(hl_db *db, int64_t cheque_id, int64_t cash_account_id,
                     const char *date);
/* Balanced manual journal: two lines (debit account code, credit account code). */
int hl_manual_journal(hl_db *db, const char *debit_code, const char *credit_code,
                      hl_money amount, const char *date, const char *note,
                      int64_t *out_doc_id);
/* Void a posted document by reversal (journal + stock). Never deletes. */
int hl_void_document(hl_db *db, int64_t document_id, const char *reason);
int hl_opening_balance(hl_db *db, int64_t contact_id, hl_money debit_minus_credit,
                       const char *date, int64_t *out_doc_id);
int hl_close_fiscal_period(hl_db *db, const char *name, const char *start,
                           const char *end);

/* Queries (posted ledgers only). */
int hl_contact_balance(hl_db *db, int64_t contact_id, hl_money *debit_minus_credit);
int hl_stock(hl_db *db, int64_t product_id, int64_t warehouse_id,
             hl_qty *qty_milli, hl_money *value);
int hl_net_sales(hl_db *db, hl_money *out);
int hl_cogs(hl_db *db, hl_money *out);
int hl_journals_balanced(hl_db *db, int *balanced);
typedef struct {
    hl_money net_sales, receivable, payable, inventory_value;
    int low_stock_count, overdue_count;
} hl_dashboard;
int hl_dashboard_data(hl_db *db, hl_dashboard *out);
/* Last six months of posted sales/purchases (net of returns), oldest first,
 * computed from documents in the database. Labels are Jalali month names. */
typedef struct {
    hl_money sales[6], purchases[6];
    char labels[6][32];
} hl_chart;
int hl_chart_data(hl_db *db, hl_chart *out);
/* Approved dashboard (New Layouts v2): real aggregates only.
 * range_mode: 0 = current Jalali month, 1 = last 30 days,
 * 2 = today, 3 = current Jalali year. Range filters the expense
 * donut and latest transactions; metric cards are today vs
 * yesterday with 14-day sparklines; performance is the last seven
 * months (sales bars, net-profit line). Money is int64 minor units. */
#define HL_DASH_RANGE_MONTH 0
#define HL_DASH_RANGE_30D 1
#define HL_DASH_RANGE_TODAY 2
#define HL_DASH_RANGE_YEAR 3
typedef struct {
    char range_from[16], range_to[16]; /* Gregorian ISO bounds */
    hl_money sales_today, sales_yesterday;
    hl_money cash_in_today, cash_in_yesterday;
    hl_money cash_out_today, cash_out_yesterday;
    hl_money spark_sales[14], spark_in[14], spark_out[14];
    hl_money month_sales[7], month_profit[7];
    char month_labels[7][32];
    int expense_count;
    char expense_labels[8][96];
    hl_money expense_amounts[8];
    hl_money expense_total;
    int account_count;
    char account_names[6][128];
    char account_kinds[6][32];
    hl_money account_balances[6];
    int txn_count;
    int64_t txn_doc_ids[8];
    char txn_dates[8][16];
    char txn_descs[8][256];
    int txn_dirs[8]; /* +1 in, -1 out */
    hl_money txn_amounts[8];
    int activity_count;
    int64_t activity_doc_ids[6];
    char activity_descs[6][256];
    char activity_times[6][32]; /* Jalali YYYY/MM/DD HH:MM:SS */
} hl_dashboard_home;
int hl_dashboard_home_data(hl_db *db, int range_mode, hl_dashboard_home *out);

/* Generic string grid for UI tables/reports. Caller frees with hl_table_free. */
typedef struct {
    int cols, rows;
    char **cells; /* rows*cols, row-major */
} hl_table;
int hl_route_table(hl_db *db, const char *route_id, hl_table *out);
/* Reporting section: explicit Gregorian ISO range [from,to] inclusive;
 * NULL/empty bound = open. Period reports (sales/profit/ledger/cash/
 * returns) filter transactions in range; snapshot reports (contacts/
 * stock/balance/trial) are as-of to_iso (from is validated but does
 * not narrow the snapshot). Invalid dates or from>to are rejected. */
int hl_report_is_snapshot(const char *route_id);
int hl_report_table(hl_db *db, const char *route_id, const char *from_iso,
                    const char *to_iso, hl_table *out);
void hl_table_free(hl_table *t);
int hl_export_route_csv(hl_db *db, const char *route_id, const char *path);

/* Invoice PDF export (sale/purchase/return/quotation). Rendered with
 * Cairo+Pango and embedded Vazirmatn when those libraries were found at
 * build time; otherwise returns HL_ERR with a clear message. All data
 * comes from the database. */
enum hl_page_size { HL_PAGE_A4 = 0, HL_PAGE_A5 = 1, HL_PAGE_THERMAL80 = 2 };
int hl_export_invoice_pdf(hl_db *db, int64_t document_id, const char *path,
                          int page_size);
/* Report PDF (A4, landscape when many columns): Helium logo/name +
 * business name, title, Jalali range, all filtered rows. Title and
 * column headers are supplied by the UI route definition. */
int hl_export_report_pdf(hl_db *db, const char *route_id, const char *title,
                         const char *const *headers, int nheaders,
                         const char *from_iso, const char *to_iso,
                         const char *path);
/* Most recent sale/purchase/return/quotation document id. */
int hl_latest_invoice_id(hl_db *db, int64_t *out_id);

/* Product list for invoice editor. */
typedef struct { int64_t id; char name[128]; char sku[64]; char barcode[64];
                 hl_money sale_price, purchase_price; hl_qty stock_milli; } hl_product_info;
int hl_list_products(hl_db *db, hl_product_info *out, int cap, int *count);
/* Barcode scan lookup: exact barcode match among active products,
 * falling back to exact SKU/code. HL_ERR_NOT_FOUND when unknown. */
int hl_product_by_barcode(hl_db *db, const char *code, hl_product_info *out);
/* Set/clear a product barcode (empty clears). Non-empty barcodes are
 * unique among active products; duplicates are rejected. */
int hl_set_product_barcode(hl_db *db, int64_t product_id, const char *barcode);

/* --- Barcode/QR decoding (optional ZXing-C++ at build time) -------
 * Without the decoder hl_barcode_decoder_available() is 0 and decode
 * calls return HL_ERR; manual/USB-scanner entry still works. */
int hl_barcode_decoder_available(void);
/* Decode one code from a grayscale frame (stride 0 = tightly packed).
 * On success out_text holds the code and out_format its symbology
 * (e.g. QRCode, EAN13, Code128); either may be NULL. */
int hl_barcode_decode_gray(const unsigned char *gray, int width, int height,
                           int stride, char *out_text, size_t text_cap,
                           char *out_format, size_t format_cap);
/* Decode one code from a PNG/JPEG image file. */
int hl_barcode_decode_image_file(const char *path, char *out_text,
                                 size_t text_cap, char *out_format,
                                 size_t format_cap);
/* Load a PNG/JPEG image as grayscale (malloc'd, free with
 * hl_barcode_image_free) for preview + decode. */
int hl_barcode_load_image_gray(const char *path, unsigned char **out_gray,
                               int *out_width, int *out_height);
/* Decode a PNG/JPEG held in memory (camera MJPEG frames) to RGBA. */
int hl_image_decode_memory_rgba(const unsigned char *data, size_t size,
                                unsigned char **out_rgba, int *out_width,
                                int *out_height);
void hl_barcode_image_free(void *pixels);


/* --- Functional-spec services (search, pickers, document actions,
 * notifications, preferences/theme, local auth) --- */
typedef struct { int64_t id; char name[160]; char sub[176]; hl_money balance; int archived; } hl_named;
int hl_list_contacts(hl_db *db, hl_named *out, int cap, int *count);
int hl_list_warehouses(hl_db *db, hl_named *out, int cap, int *count);
int hl_list_cash_accounts(hl_db *db, hl_named *out, int cap, int *count);
int hl_set_contact_archived(hl_db *db, int64_t contact_id, int archived);
int hl_set_product_active(hl_db *db, int64_t product_id, int active);
int hl_update_contact(hl_db *db, int64_t id, const char *name, const char *kind,
                      const char *phone, hl_money credit_limit);
int hl_update_product(hl_db *db, int64_t id, const char *name, const char *unit,
                      hl_money purchase_price, hl_money sale_price, hl_qty low_stock_milli);
int hl_find_contact_by_code(hl_db *db, const char *code, int64_t *out_id);
int hl_find_product_by_sku(hl_db *db, const char *sku, int64_t *out_id);
int hl_find_document_by_number(hl_db *db, const char *number, int64_t *out_id, int *out_kind);
/* UI Action Contract v2 typed lookups + scoped tables. */
int hl_find_cheque_by_number(hl_db *db, const char *number, int64_t *out_id);
int hl_find_cash_by_name(hl_db *db, const char *name, int64_t *out_id);
int hl_find_warehouse_by_code(hl_db *db, const char *code, int64_t *out_id);
int hl_find_account_by_code(hl_db *db, const char *code, int64_t *out_id);
int hl_find_product_by_name(hl_db *db, const char *name, int64_t *out_id);
int hl_find_journal_by_number(hl_db *db, const char *number, int64_t *out_id);
int hl_create_account(hl_db *db, const char *code, const char *name,
                      const char *grp, const char *nature, int64_t *out_id);
int hl_create_user(hl_db *db, const char *username, const char *role, int64_t *out_id);
/* tab: 1 invoices, 2 payments, 3 returns — always contact-scoped. */
int hl_contact_documents_table(hl_db *db, int64_t contact_id, int tab, hl_table *out);
int hl_journal_lines_table(hl_db *db, int64_t journal_id, hl_table *out);
int hl_stock_ledger_table(hl_db *db, int64_t product_id, hl_table *out);
int hl_contact_ledger_table(hl_db *db, int64_t contact_id, hl_table *out);
int hl_document_lines_table(hl_db *db, int64_t document_id, hl_table *out);
typedef struct {
    int64_t id; int kind; char number[64]; char status[32];
    char date[32]; char due_date[32]; char contact[160]; char warehouse[128];
    int64_t contact_id, warehouse_id, original_document_id;
    hl_money total, discount, item_discount, tax, paid, remaining;
    hl_money immediate_paid;
    int discount_bps;
    int64_t created_by_user_id, assigned_user_id;
    char created_by[160], assigned_to[160];
    char created_at[32];        /* canonical UTC YYYY-MM-DD HH:MM:SS */
    char created_at_jalali[32]; /* stored Jalali YYYY/MM/DD HH:MM:SS */
    char note[256];
} hl_document_info;
int hl_document_info_get(hl_db *db, int64_t document_id, hl_document_info *out);
/* Per-item discount percent of a product line on a document (returns
 * prefill/validation). HL_ERR_NOT_FOUND if the product is not on it. */
int hl_document_line_discount_bps(hl_db *db, int64_t document_id,
                                  int64_t product_id, int *out_bps);
/* Duplicate into a new draft (no payment/return links). */
int hl_duplicate_document(hl_db *db, int64_t document_id, int64_t *out_draft_id);
/* Delete only an unposted draft; posted documents are rejected. */
int hl_delete_draft(hl_db *db, int64_t document_id);
/* Export an already-filtered grid (all matching rows) as CSV. */
int hl_export_table_csv(const hl_table *t, const char *const *headers, int nheaders,
                        const char *path);

enum hl_search_kind { HL_SEARCH_CONTACT = 1, HL_SEARCH_PRODUCT = 2, HL_SEARCH_DOCUMENT = 3 };
typedef struct { int kind; int64_t id; char title[160]; char sub[160]; } hl_search_result;
/* Normalized (Persian/Arabic letters+digits) search over contacts,
 * products and documents. Query is matched as substring. */
int hl_search_global(hl_db *db, const char *query, hl_search_result *out, int cap, int *count);

typedef struct { char title[160]; char detail[200]; char route[48]; } hl_notification;
int hl_notifications(hl_db *db, hl_notification *out, int cap, int *count);

/* Versioned visual-preference JSON (ui.* settings only, no business data). */
int hl_theme_export(hl_db *db, const char *path);
int hl_theme_import(hl_db *db, const char *path);

/* Local auth (offline onboarding spec): Argon2id password/recovery
 * verifiers via libsodium when built with it, PBKDF2-HMAC-SHA256 via
 * OpenSSL as fallback, otherwise a clear error. Never plaintext. */
int hl_set_user_password(hl_db *db, const char *username, const char *password);
/* HL_OK if correct (or no password set), HL_ERR_VALIDATION if wrong. */
int hl_verify_user_password(hl_db *db, const char *username, const char *password);
int hl_user_has_password(hl_db *db, const char *username);
int hl_user_role(hl_db *db, const char *username, char *out, size_t cap);
/* 1 = protected (password verifier present), 0 = unprotected,
 * -1 = unknown/inactive user. */
int hl_user_protection(hl_db *db, const char *username);
/* Active local users: name=username, sub=display/role, archived=protected. */
int hl_list_local_users(hl_db *db, hl_named *out, int cap, int *count);
/* Active users for assignment pickers: name=display name (or username),
 * sub="username · role", archived=protected. */
int hl_list_assignable_users(hl_db *db, hl_named *out, int cap, int *count);
/* Authenticated current user id (local session or network connection;
 * 0 when none/unknown). */
int hl_current_user_id(hl_db *db, int64_t *out_id);

/* --- User profiles: assigned invoices + related receipts/payments ---
 * Owner may view every profile (including id 0 = unassigned legacy
 * documents); accountant/viewer may view only their own. Enforced in
 * core and again by the network host deriving the caller from the
 * authenticated connection. License read-only may view. */
typedef struct {
    int64_t id; /* 0 = unassigned */
    char username[128];
    char display_name[160];
    char role[32]; /* owner/accountant/viewer, "" for unassigned */
    int active, protected_account;
    int invoice_count, receipt_count, payment_count, return_count;
    int standalone_count;
    hl_money invoice_total, receipt_total, payment_total, open_amount;
} hl_user_profile;
int hl_user_profile_get(hl_db *db, int64_t user_id, hl_user_profile *out);
/* Profiles visible to the caller: owner gets all users plus the
 * unassigned bucket when it has documents; others get only their own. */
int hl_list_user_profiles(hl_db *db, hl_user_profile *out, int cap,
                          int *count);
enum hl_profile_filter {
    HL_PROFILE_ALL = 0, HL_PROFILE_INVOICES = 1, HL_PROFILE_RECEIPTS = 2
};
enum hl_profile_event_type {
    HL_PROFILE_EVENT_INVOICE = 1, HL_PROFILE_EVENT_PAYMENT = 2,
    HL_PROFILE_EVENT_IMMEDIATE = 3, HL_PROFILE_EVENT_RETURN = 4
};
typedef struct {
    int type; /* enum hl_profile_event_type */
    int64_t document_id;        /* event document (invoice/payment/return) */
    int64_t related_document_id;/* invoice group id, 0 = standalone */
    int kind;                   /* HL_DOC_* of the event document */
    int is_receipt;             /* payments/immediate settlements */
    char number[64];
    char contact[160];
    char cash_account[128];
    char status[32];
    int64_t created_by_user_id, assigned_user_id;
    char created_by[160], assigned_to[160];
    hl_money total, amount, paid, remaining;
    char created_at[32];        /* canonical UTC, ordering key */
    char created_at_jalali[32]; /* stored Jalali YYYY/MM/DD HH:MM:SS */
    /* Invoice-block counts (invoice events only, 0 otherwise):
     * line items, related payments (allocated + immediate),
     * payment screenshots and the first screenshot id (block cover). */
    int item_count, payment_count, attachment_count;
    int64_t first_attachment_id;
} hl_profile_event;
/* Payments related to one invoice (allocated + immediate settlement)
 * in chronological order, as profile events. */
int hl_document_payments(hl_db *db, int64_t document_id,
                         hl_profile_event *out, int cap, int *count);
/* Timeline grouped by invoice in chronological order (descending != 0
 * reverses groups and related events): invoice first, then its
 * allocated receipts/payments, immediate settlement and returns in
 * time order; standalone assigned receipts/payments last (first when
 * descending). *count receives events written (<= cap). */
int hl_user_profile_timeline(hl_db *db, int64_t user_id, int filter,
                             int descending, hl_profile_event *out, int cap,
                             int *count);

/* --- Buyer/contact profiles + payment screenshot attachments ------
 * A buyer profile is the contact's financial log only (no full action
 * log): invoices assigned to the contact grouped with their allocated
 * receipts/payments, immediate settlement and returns, plus standalone
 * payments assigned to the contact. Suppliers use the same profile
 * with purchase invoices/payments. Totals cover posted documents;
 * paid_total is invoice-related money (allocated + immediate), while
 * standalone_total is kept separate so open_amount ties out:
 * open = invoiced - returns - paid (floored per invoice at 0). */
typedef struct {
    int64_t id;
    char code[64], name[160], company[160], kind[32];
    char phone[64], mobile[64], national_id[64], tax_id[64];
    char address[320];
    int archived;
    hl_money balance; /* journal debit-credit for the contact */
    int invoice_count, payment_count, return_count, standalone_count;
    int attachment_count;
    hl_money invoiced_total, paid_total, standalone_total;
    hl_money returns_total, open_amount;
} hl_buyer_profile;
int hl_buyer_profile_get(hl_db *db, int64_t contact_id,
                         hl_buyer_profile *out);
/* Same event shape/filters/order as the user-profile timeline. */
typedef hl_profile_event hl_buyer_event;
int hl_buyer_profile_timeline(hl_db *db, int64_t contact_id, int filter,
                              int descending, hl_buyer_event *out,
                              int cap, int *count);
/* Contact detail fields shown on the buyer profile (company, phone,
 * mobile, national/tax id, address). Update is a business write:
 * owner/accountant only, license read-only denied. */
typedef struct {
    char company[160], phone[64], mobile[64];
    char national_id[64], tax_id[64], address[320];
} hl_contact_details;
int hl_contact_details_get(hl_db *db, int64_t contact_id,
                           hl_contact_details *out);
int hl_contact_details_update(hl_db *db, int64_t contact_id,
                              const hl_contact_details *details);

/* Payment screenshots are stored as BLOBs in the workspace database
 * (migration v7) so backup/restore and host networking stay
 * consistent; they are never sent to the licensing server. Only
 * PNG/JPEG/WebP (validated by magic bytes, never by extension), at
 * most HL_ATTACHMENT_MAX_BYTES. Owner/accountant may add/delete;
 * viewer and license read-only may view only. */
#define HL_ATTACHMENT_MAX_BYTES (10 * 1024 * 1024)
typedef struct {
    int64_t id, document_id;      /* invoice the screenshot belongs to */
    int64_t payment_id;           /* payments.id, 0 = none */
    int64_t payment_document_id;  /* payment document id, 0 = none */
    int64_t contact_id;           /* derived from the invoice */
    char filename[256], mime[32];
    int64_t size;
    char sha256[65];              /* lowercase hex of the stored bytes */
    char note[512];
    int64_t created_by_user_id, assigned_user_id;
    char created_by[160], assigned_to[160];
    char created_at[32];          /* canonical UTC */
    char created_at_jalali[32];   /* stored Jalali YYYY/MM/DD HH:MM:SS */
} hl_attachment_info;
/* payment_document_id (optional, 0 = none) must be a payment document
 * allocated to document_id for the same contact. assigned_user_id 0
 * defaults to the current user. */
int hl_attachment_add(hl_db *db, int64_t document_id,
                      int64_t payment_document_id, const char *filename,
                      const unsigned char *data, size_t size,
                      const char *note, int64_t assigned_user_id,
                      int64_t *out_id);
int hl_attachment_list(hl_db *db, int64_t document_id,
                       hl_attachment_info *out, int cap, int *count);
/* info_out/data_out/size_out may individually be NULL; *data_out is
 * malloc'd and released with hl_attachment_free. */
int hl_attachment_get(hl_db *db, int64_t attachment_id,
                      hl_attachment_info *info_out,
                      unsigned char **data_out, size_t *size_out);
void hl_attachment_free(void *data);
int hl_attachment_delete(hl_db *db, int64_t attachment_id);

enum hl_startup_state {
    HL_START_WELCOME = 0,  /* no workspace: first-run onboarding */
    HL_START_LOGIN = 1,    /* protected account: never auto-login */
    HL_START_DASHBOARD = 2,/* unprotected single/saved session */
    HL_START_ACCOUNT_SELECT = 3, /* unprotected multi-user, no session */
    HL_START_ERROR = 4     /* corrupt/inaccessible: never first-run */
};
typedef struct {
    int state;          /* enum hl_startup_state */
    int configured;
    int user_count;
    int protected_count;
    char business_name[128];
    char username[128]; /* remembered/selected identifier only */
    char detail[192];
} hl_workspace_info;
/* Inspect a workspace file WITHOUT modifying it (read-only open,
 * integrity + schema check). Missing/empty file -> HL_START_WELCOME;
 * unreadable/corrupt -> HL_START_ERROR. */
int hl_workspace_inspect(const char *path, hl_workspace_info *out);
/* Startup decision for an opened, configured database. A protected
 * selected account always routes to login at startup, even when a
 * previous session record says active. */
int hl_startup_state(hl_db *db, hl_workspace_info *out);

/* Staged credential verifiers (no plaintext secret inside). */
typedef struct {
    char password_verifier[256];
    char password_salt[64];   /* PBKDF2 fallback only; empty for Argon2id */
    char recovery_verifier[256];
    char recovery_salt[64];
} hl_credential;
/* Validate password policy (12..128 chars) and prepare Argon2id
 * password + recovery verifiers; recovery_key receives a grouped
 * >=128-bit CSPRNG key shown exactly once. Nothing is persisted. */
int hl_credential_prepare(const char *password, hl_credential *out,
                          char *recovery_key, size_t recovery_cap);
int hl_recovery_prepare(hl_credential *out, char *recovery_key,
                        size_t recovery_cap);
/* Commit a prepared credential (set-password / setup): marks the
 * account protected and invalidates any saved session. */
int hl_credential_commit(hl_db *db, const char *username,
                         const hl_credential *cred);
/* Authenticate a protected account. Generic HL_ERR_VALIDATION for
 * unknown/inactive/unprotected/wrong password; persistent capped
 * throttling (wait_seconds > 0 when throttled). On success starts a
 * session and remembers only business/username when remember != 0. */
int hl_authenticate(hl_db *db, const char *username, const char *password,
                    int remember, int *wait_seconds);
int hl_auth_throttle_wait(hl_db *db, const char *username, int *wait_seconds);
int hl_password_change(hl_db *db, const char *username,
                       const char *current_password,
                       const char *new_password);
/* One-shot, short-lived authorization for op "remove" or "rotate",
 * verified by method 0=current password, 1=recovery key. Generic
 * error + throttling on failure. Token is returned once; only its
 * hash is stored. */
int hl_auth_grant(hl_db *db, const char *username, const char *op,
                  int method, const char *secret,
                  char *token_out, size_t token_cap);
/* Consume a remove grant: atomically clears password + recovery
 * verifiers, marks unprotected, invalidates sessions, audits. */
int hl_password_remove(hl_db *db, const char *username, const char *token);
/* Consume a rotate grant and replace only the recovery verifier. */
int hl_recovery_replace_granted(hl_db *db, const char *username,
                                const char *token,
                                const hl_credential *cred);

/* Extended first-run setup (onboarding wizard). All values staged by
 * the UI; secrets arrive only as prepared verifiers. */
typedef struct {
    const char *business_name, *owner_name, *tax_id, *phone, *address;
    const char *currency;       /* ISO base currency, e.g. IRR */
    const char *currency_display; /* presentation, e.g. تومان */
    const char *calendar;       /* display calendar preference */
    const char *fiscal_name, *fiscal_start, *fiscal_end;
    const char *warehouse_name, *cash_account_name;
    const char *admin_display_name, *admin_username;
    int protected_account;
    const hl_credential *credential; /* required when protected */
    const char *backup_path;
    int backup_auto;
    const char *theme;    /* light/dark/system */
    const char *language; /* fa/en */
} hl_setup2;
/* Create a brand-new workspace at path atomically: build in a temp
 * file in the same directory, validate, publish without overwriting
 * an existing file. Refuses when path already exists non-empty. */
int hl_create_workspace(const char *path, const hl_setup2 *setup);
/* Restore: inspect a backup read-only on a temporary copy. */
int hl_restore_inspect(const char *src_path, hl_workspace_info *out);
/* Import a backup as a NEW workspace at dest_path (must not exist);
 * never replaces the active database, preserves credentials, and
 * routes by restored protection (protected -> login state). */
int hl_restore_to_new(const char *src_path, const char *dest_path,
                      hl_workspace_info *out);

/* --- Networking: host-authoritative LAN multi-user -------------------
 * One Helium system is the host; its SQLite workspace is the only
 * business database. Authenticated client systems have no artificial
 * product limit (capacity is host/OS/SQLite resources) and read/write
 * the same host data over an embedded TLS server
 * with a typed, versioned RPC protocol (no SQL, no file paths, no
 * shared database file). Roles: owner (full), accountant (business
 * read/write; no user/networking/backup/fiscal-close/business-admin),
 * viewer (read-only). Permissions are enforced server-side.
 * The host uses a self-signed certificate; clients pin its SHA-256
 * fingerprint after explicit user confirmation before any password
 * is sent. Without OpenSSL, networking is unavailable (no plaintext
 * fallback). */
#define HL_NET_DEFAULT_PORT 47110
int hl_net_available(void);
/* Local, non-secret networking configuration (persisted by the GUI
 * in the app data dir, separate from the business database; the
 * client password is never stored). mode: 0 local, 1 client. */
typedef struct {
    int mode;
    int host_enabled;
    int host_port;
    int host_autostart;
    char client_host[256];
    int client_port;
    char client_username[128];
    char pinned_fingerprint[96];
    char device_name[128];
} hl_net_config;
void hl_net_config_defaults(hl_net_config *cfg);
int hl_net_config_load(const char *path, hl_net_config *cfg);
int hl_net_config_save(const char *path, const hl_net_config *cfg);

typedef struct {
    char fingerprint[96];   /* SHA-256 of host cert, colon hex */
    char business_name[128];
    int protocol;
} hl_net_host_info;
/* Connect (TLS), read the host hello and disconnect. No password is
 * sent; use this to show the fingerprint for confirmation/pinning. */
int hl_net_probe(const char *host, int port, int timeout_ms,
                 hl_net_host_info *out, char *err, size_t err_cap);
typedef struct {
    const char *host;
    int port;
    const char *username;
    const char *password;          /* never persisted */
    const char *device_name;
    const char *expected_fingerprint; /* pinned; mismatch hard-fails
                                       * before the password is sent */
    const char *local_settings_path;  /* client-local ui.* settings */
    int timeout_ms;
} hl_net_connect_opts;
/* Authenticate to a host and return a remote hl_db proxy: the full
 * core API above then operates on host data. */
int hl_net_connect(const hl_net_connect_opts *opts, hl_db **out,
                   char *err, size_t err_cap);
int hl_db_is_remote(hl_db *db);
typedef struct {
    char username[128];
    char role[32];
    char business_name[128];
    char host[256];
    int port;
} hl_net_client_info;
int hl_net_client_info_get(hl_db *db, hl_net_client_info *out);

typedef struct hl_net_server hl_net_server;
typedef struct {
    const char *db_path;   /* host workspace file (only database) */
    const char *cert_dir;  /* host cert/key storage (private perms) */
    int port;              /* 0 = HL_NET_DEFAULT_PORT */
} hl_net_server_opts;
int hl_net_server_start(const hl_net_server_opts *opts,
                        hl_net_server **out, char *err, size_t err_cap);
void hl_net_server_stop(hl_net_server *server);
int hl_net_server_port(hl_net_server *server);
int hl_net_server_fingerprint(hl_net_server *server, char *buf, size_t cap);
/* Ensure the host certificate exists and return its fingerprint
 * (for display in Settings before the server is enabled). */
int hl_net_host_fingerprint(const char *cert_dir, char *buf, size_t cap,
                            char *err, size_t err_cap);
typedef struct {
    int64_t id;
    char username[128];
    char device[128];
    char ip[64];
    char since[32]; /* local HH:MM:SS */
} hl_net_client_entry;
/* Fills up to cap entries; *count is the total authenticated client
 * count, which may exceed cap. There is no product client limit. */
int hl_net_server_clients(hl_net_server *server, hl_net_client_entry *out,
                          int cap, int *count);
int hl_net_server_disconnect(hl_net_server *server, int64_t client_id);
/* This machine's LAN IPv4 addresses (for giving to accountants). */
int hl_net_lan_addresses(char out[][64], int cap, int *count);


/* --- Licensing (per business workspace / network host) -------------
 * Trial code "Helium" = 14 days once, server-claimed online
 * (72h provisional grace offline until claim); paid codes are created in the
 * Go admin dashboard (server/license). Entitlements are Ed25519-signed
 * by the server and stored locally in an AES-256-GCM encrypted file
 * beside the workspace. Without a valid entitlement the workspace is
 * read-only: reads/reports/PDF/CSV/backup/appearance/license
 * activation/notification reading stay available, every business
 * mutation (local core API and host RPC) is denied in core.
 * Network accountant clients inherit the host entitlement.
 * Default endpoint is a local/self-hosted backend; custom production
 * endpoints must be HTTPS (plain HTTP only for localhost). */
#define HL_LICENSE_DEFAULT_ENDPOINT "http://127.0.0.1:8090"
enum hl_license_state {
    HL_LIC_NONE = 0, HL_LIC_TRIAL = 1, HL_LIC_PAID = 2,
    HL_LIC_EXPIRED = 3, HL_LIC_REVOKED = 4, HL_LIC_TAMPERED = 5,
    HL_LIC_UNAVAILABLE = 6, HL_LIC_PROVISIONAL = 7
};
typedef struct {
    int state;          /* enum hl_license_state */
    int can_write;
    int days_left;      /* ceil days until expiry, 0 when expired */
    int64_t issued_at;  /* unix seconds, 0 unknown */
    int64_t expires_at; /* unix seconds, 0 unknown */
    int share_business; /* consent to send business info */
    char plan[64];
    char kind[16];      /* trial / paid / "" */
    char license_id[96];
    char affiliate_code[64]; /* optional referral code (کد معرف) */
    char endpoint[512];
    char device_id[96];
    char business_fingerprint[96];
    char detail[256];
} hl_license_status;
typedef struct {
    char id[96];
    char title[192];
    char body[768];
    char url[512];
    int64_t created_at;
    int read;
} hl_server_notification;
int hl_license_available(void);
int hl_license_status_get(hl_db *db, hl_license_status *out);
/* Activate trial ("Helium", server-claimed; 72h provisional
 * grace if endpoint unreachable) or a paid code (online).
 * endpoint NULL/empty keeps stored/default. share_business <0 keeps
 * stored consent. Business info is sent only when consent is on. */
int hl_license_activate(hl_db *db, const char *code,
                        const char *endpoint, int share_business);
/* Persist endpoint/consent without activating. Endpoint change
 * re-pins the server public key on next successful contact. */
int hl_license_configure(hl_db *db, const char *endpoint,
                         int share_business);
/* Persist the optional affiliate referral code (کد معرف); sent with
 * trial claim, activation and heartbeat for first-touch attribution.
 * Empty clears it. */
int hl_license_set_affiliate_code(hl_db *db, const char *code);
/* Test endpoint health + pinned-key check. */
int hl_license_test_endpoint(hl_db *db, const char *endpoint);
/* Heartbeat (business info only with consent), revocation/renewal
 * check and server-notification fetch. Failure never removes a
 * valid offline entitlement. */
int hl_license_refresh(hl_db *db);
int hl_license_notifications(hl_db *db, hl_server_notification *out,
                             int cap, int *count, int *unread);
int hl_license_notification_mark_read(hl_db *db, const char *id);
int hl_license_notifications_mark_all_read(hl_db *db);

void hl_fmt_date_fa(char *buf, size_t cap, const char *iso);
/* Canonical UTC timestamp "YYYY-MM-DD HH:MM:SS" -> Jalali timestamp
 * text "YYYY/MM/DD HH:MM:SS" (zero-padded, Latin digits) in the
 * host/local timezone. This exact text is stored in the database
 * beside the UTC timestamp. HL_ERR_VALIDATION on malformed input. */
int hl_utc_to_jalali_timestamp(const char *utc, char *out, size_t cap);
/* Stored Jalali timestamp -> same text with Persian digits for display. */
void hl_fmt_jalali_timestamp_fa(char *buf, size_t cap, const char *jalali);
/* Jalali date text (Persian/Arabic/Latin digits, / - . separators)
 * -> canonical Gregorian ISO YYYY-MM-DD. HL_ERR_VALIDATION if invalid. */
int hl_jalali_to_iso(const char *jalali, char *out, size_t cap);
/* Formatting/parsing: Persian digits + thousands separator; parse accepts
 * Persian/Arabic/Latin digits and separators. */
void hl_format_money(char *buf, size_t cap, hl_money value);
void hl_format_qty(char *buf, size_t cap, hl_qty qty_milli);
int hl_parse_money(const char *text, hl_money *out);
/* Percent text -> basis points (1000 = 10%). Accepts decimal percent
 * with Persian/Arabic/Latin digits and . or , decimal separator;
 * rejects negative, >100, or malformed input. Extra fractional digits
 * beyond 2 round half-up to the nearest basis point. */
int hl_parse_percent_bps(const char *text, int *out_bps);
/* Basis points -> Persian percent text, e.g. 1250 -> ۱۲٫۵٪. */
void hl_format_percent_bps(char *buf, size_t cap, int bps);
/* Discount amount for a subtotal at bps percent, half-up rounding,
 * integer arithmetic only. bps must be 0..10000. */
int hl_discount_amount(hl_money subtotal, int discount_bps, hl_money *out);
void hl_normalize_fa(const char *in, char *out, size_t cap);

#ifdef __cplusplus
}
#endif
#endif
