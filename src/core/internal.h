#ifndef HL_INTERNAL_H
#define HL_INTERNAL_H
#include "helium.h"
#include <sqlite3.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
/* hl_db is polymorphic: a local SQLite workspace, or a remote proxy
 * (net.c) whose core-API calls become typed RPCs to the host. Core
 * implementation files define/call the hl_local_* forms via the
 * rename macros below; net.c provides the public hl_* wrappers that
 * dispatch local vs remote and enforce nothing themselves (the host
 * server enforces permissions per method). */
struct hl_remote;
struct hl_db { sqlite3 *sq; char err[256]; struct hl_remote *remote;
               char actor[256]; /* audit actor, set for network clients */
               int64_t current_user_id; /* authenticated user (host-set
                                           for network clients; 0 = derive
                                           from the local session) */
               char current_username[128];
               int64_t pending_assigned_user_id; /* next document only */
               char path[1024]; /* local workspace path ("" remote) */
               /* license status cache keyed by entitlement file stat */
               int lic_cached; int64_t lic_mtime; int64_t lic_size;
               unsigned char lic_hash[32];
               hl_license_status lic_status; };
/* license.c: 0 = write allowed, HL_ERR_LICENSE = read-only. */
int hl_license_guard(hl_db *db);
int hl_license_can_write_db(hl_db *db);
void hl_license_cache_clear(hl_db *db);
/* net.c helpers for remote (host) entitlement. */
int hl_net_license_status(hl_db *db, hl_license_status *out);
int hl_net_license_notifications(hl_db *db, hl_server_notification *out,
                                 int cap, int *count, int *unread);
void hl_remote_free(struct hl_remote *remote);
/* Local implementations (defined in db/posting/query/spec/pdf/auth). */
int hl_local_backup(hl_db *db, const char *dest_path);
int hl_local_restore(hl_db *db, const char *src_path);
int hl_local_is_configured(hl_db *db);
int hl_local_setup_business(hl_db *db, const hl_setup *setup);
int hl_local_session_get(hl_db *db, hl_session *out);
int hl_local_session_start(hl_db *db, const char *username);
int hl_local_session_lock(hl_db *db);
int hl_local_session_logout(hl_db *db);
int hl_local_create_contact(hl_db *db, const char *code, const char *name, const char *kind, const char *phone, hl_money credit_limit, int64_t *out_id);
int hl_local_create_product(hl_db *db, const char *sku, const char *name, const char *unit, int is_service, hl_money purchase_price, hl_money sale_price, hl_qty low_stock_milli, int64_t *out_id);
int hl_local_create_warehouse(hl_db *db, const char *code, const char *name, int64_t *out_id);
int hl_local_create_cash_account(hl_db *db, const char *name, const char *kind, int64_t *out_id);
int hl_local_set_setting(hl_db *db, const char *key, const char *value);
int hl_local_get_setting(hl_db *db, const char *key, char *out, size_t cap);
int hl_local_first_id(hl_db *db, const char *table, int64_t *out_id);
int hl_local_post_invoice(hl_db *db, const hl_invoice *inv, int64_t *out_doc_id);
int hl_local_create_draft(hl_db *db, const hl_invoice *inv, int64_t *out_doc_id);
int hl_local_post_payment(hl_db *db, int is_receipt, int64_t contact_id, int64_t cash_account_id, hl_money amount, const char *date, int64_t alloc_document_id, const char *idempotency_key, int64_t *out_doc_id);
int hl_local_post_payment_assigned(hl_db *db, int is_receipt, int64_t contact_id, int64_t cash_account_id, hl_money amount, const char *date, int64_t alloc_document_id, int64_t assigned_user_id, const char *idempotency_key, int64_t *out_doc_id);
int hl_local_post_expense(hl_db *db, int is_income, const char *category, int64_t cash_account_id, hl_money amount, const char *date, int64_t contact_id, int64_t *out_doc_id);
int hl_local_cash_transfer(hl_db *db, int64_t from_cash, int64_t to_cash, hl_money amount, const char *date, int64_t *out_doc_id);
int hl_local_stock_adjust(hl_db *db, int64_t product_id, int64_t warehouse_id, hl_qty delta_milli, hl_money unit_cost, const char *date, const char *reason, int64_t *out_doc_id);
int hl_local_opening_stock(hl_db *db, int64_t product_id, int64_t warehouse_id, hl_qty qty_milli, hl_money unit_cost, const char *date, int64_t *out_doc_id);
int hl_local_stock_transfer(hl_db *db, int64_t product_id, int64_t from_wh, int64_t to_wh, hl_qty qty_milli, const char *date, int64_t *out_doc_id);
int hl_local_create_cheque(hl_db *db, int is_received, int64_t contact_id, const char *number, const char *bank, hl_money amount, const char *due_date, int64_t *out_cheque_id);
int hl_local_settle_cheque(hl_db *db, int64_t cheque_id, int64_t cash_account_id, const char *date);
int hl_local_manual_journal(hl_db *db, const char *debit_code, const char *credit_code, hl_money amount, const char *date, const char *note, int64_t *out_doc_id);
int hl_local_void_document(hl_db *db, int64_t document_id, const char *reason);
int hl_local_opening_balance(hl_db *db, int64_t contact_id, hl_money debit_minus_credit, const char *date, int64_t *out_doc_id);
int hl_local_close_fiscal_period(hl_db *db, const char *name, const char *start, const char *end);
int hl_local_contact_balance(hl_db *db, int64_t contact_id, hl_money *debit_minus_credit);
int hl_local_stock(hl_db *db, int64_t product_id, int64_t warehouse_id, hl_qty *qty_milli, hl_money *value);
int hl_local_net_sales(hl_db *db, hl_money *out);
int hl_local_cogs(hl_db *db, hl_money *out);
int hl_local_journals_balanced(hl_db *db, int *balanced);
int hl_local_dashboard_data(hl_db *db, hl_dashboard *out);
int hl_local_chart_data(hl_db *db, hl_chart *out);
int hl_local_dashboard_home_data(hl_db *db, int range_mode, hl_dashboard_home *out);
int hl_local_route_table(hl_db *db, const char *route_id, hl_table *out);
int hl_local_report_table(hl_db *db, const char *route_id, const char *from_iso, const char *to_iso, hl_table *out);
int hl_local_export_route_csv(hl_db *db, const char *route_id, const char *path);
int hl_local_export_invoice_pdf(hl_db *db, int64_t document_id, const char *path, int page_size);
int hl_local_export_report_pdf(hl_db *db, const char *route_id, const char *title, const char *const *headers, int nheaders, const char *from_iso, const char *to_iso, const char *path);
int hl_local_latest_invoice_id(hl_db *db, int64_t *out_id);
int hl_local_list_products(hl_db *db, hl_product_info *out, int cap, int *count);
int hl_local_product_by_barcode(hl_db *db, const char *code, hl_product_info *out);
int hl_local_set_product_barcode(hl_db *db, int64_t product_id, const char *barcode);
int hl_local_list_contacts(hl_db *db, hl_named *out, int cap, int *count);
int hl_local_list_warehouses(hl_db *db, hl_named *out, int cap, int *count);
int hl_local_list_cash_accounts(hl_db *db, hl_named *out, int cap, int *count);
int hl_local_set_contact_archived(hl_db *db, int64_t contact_id, int archived);
int hl_local_set_product_active(hl_db *db, int64_t product_id, int active);
int hl_local_update_contact(hl_db *db, int64_t id, const char *name, const char *kind, const char *phone, hl_money credit_limit);
int hl_local_update_product(hl_db *db, int64_t id, const char *name, const char *unit, hl_money purchase_price, hl_money sale_price, hl_qty low_stock_milli);
int hl_local_find_contact_by_code(hl_db *db, const char *code, int64_t *out_id);
int hl_local_find_product_by_sku(hl_db *db, const char *sku, int64_t *out_id);
int hl_local_find_document_by_number(hl_db *db, const char *number, int64_t *out_id, int *out_kind);
int hl_local_find_cheque_by_number(hl_db *db, const char *number, int64_t *out_id);
int hl_local_find_cash_by_name(hl_db *db, const char *name, int64_t *out_id);
int hl_local_find_warehouse_by_code(hl_db *db, const char *code, int64_t *out_id);
int hl_local_find_account_by_code(hl_db *db, const char *code, int64_t *out_id);
int hl_local_find_product_by_name(hl_db *db, const char *name, int64_t *out_id);
int hl_local_find_journal_by_number(hl_db *db, const char *number, int64_t *out_id);
int hl_local_create_account(hl_db *db, const char *code, const char *name, const char *grp, const char *nature, int64_t *out_id);
int hl_local_create_user(hl_db *db, const char *username, const char *role, int64_t *out_id);
int hl_local_contact_documents_table(hl_db *db, int64_t contact_id, int tab, hl_table *out);
int hl_local_journal_lines_table(hl_db *db, int64_t journal_id, hl_table *out);
int hl_local_stock_ledger_table(hl_db *db, int64_t product_id, hl_table *out);
int hl_local_contact_ledger_table(hl_db *db, int64_t contact_id, hl_table *out);
int hl_local_document_lines_table(hl_db *db, int64_t document_id, hl_table *out);
int hl_local_document_info_get(hl_db *db, int64_t document_id, hl_document_info *out);
int hl_local_document_line_discount_bps(hl_db *db, int64_t document_id, int64_t product_id, int *out_bps);
int hl_local_duplicate_document(hl_db *db, int64_t document_id, int64_t *out_draft_id);
int hl_local_delete_draft(hl_db *db, int64_t document_id);
int hl_local_search_global(hl_db *db, const char *query, hl_search_result *out, int cap, int *count);
int hl_local_notifications(hl_db *db, hl_notification *out, int cap, int *count);
int hl_local_theme_export(hl_db *db, const char *path);
int hl_local_theme_import(hl_db *db, const char *path);
int hl_local_set_user_password(hl_db *db, const char *username, const char *password);
int hl_local_verify_user_password(hl_db *db, const char *username, const char *password);
int hl_local_user_has_password(hl_db *db, const char *username);
int hl_local_user_role(hl_db *db, const char *username, char *out, size_t cap);
int hl_local_user_protection(hl_db *db, const char *username);
int hl_local_list_local_users(hl_db *db, hl_named *out, int cap, int *count);
int hl_local_list_assignable_users(hl_db *db, hl_named *out, int cap, int *count);
int hl_local_current_user_id(hl_db *db, int64_t *out_id);
int hl_local_user_profile_get(hl_db *db, int64_t user_id, hl_user_profile *out);
int hl_local_list_user_profiles(hl_db *db, hl_user_profile *out, int cap, int *count);
int hl_local_user_profile_timeline(hl_db *db, int64_t user_id, int filter, int descending, hl_profile_event *out, int cap, int *count);
int hl_local_buyer_profile_get(hl_db *db, int64_t contact_id, hl_buyer_profile *out);
int hl_local_buyer_profile_timeline(hl_db *db, int64_t contact_id, int filter, int descending, hl_buyer_event *out, int cap, int *count);
int hl_local_document_payments(hl_db *db, int64_t document_id, hl_profile_event *out, int cap, int *count);
int hl_local_contact_details_get(hl_db *db, int64_t contact_id, hl_contact_details *out);
int hl_local_contact_details_update(hl_db *db, int64_t contact_id, const hl_contact_details *details);
int hl_local_attachment_add(hl_db *db, int64_t document_id, int64_t payment_document_id, const char *filename, const unsigned char *data, size_t size, const char *note, int64_t assigned_user_id, int64_t *out_id);
int hl_local_attachment_list(hl_db *db, int64_t document_id, hl_attachment_info *out, int cap, int *count);
int hl_local_attachment_get(hl_db *db, int64_t attachment_id, hl_attachment_info *info_out, unsigned char **data_out, size_t *size_out);
int hl_local_attachment_delete(hl_db *db, int64_t attachment_id);
int hl_local_startup_state(hl_db *db, hl_workspace_info *out);
int hl_local_credential_commit(hl_db *db, const char *username, const hl_credential *cred);
int hl_local_authenticate(hl_db *db, const char *username, const char *password, int remember, int *wait_seconds);
int hl_local_auth_throttle_wait(hl_db *db, const char *username, int *wait_seconds);
int hl_local_password_change(hl_db *db, const char *username, const char *current_password, const char *new_password);
int hl_local_auth_grant(hl_db *db, const char *username, const char *op, int method, const char *secret, char *token_out, size_t token_cap);
int hl_local_password_remove(hl_db *db, const char *username, const char *token);
int hl_local_recovery_replace_granted(hl_db *db, const char *username, const char *token, const hl_credential *cred);

/* Rename public names to local forms inside core impl files. */
#define hl_backup hl_local_backup
#define hl_restore hl_local_restore
#define hl_is_configured hl_local_is_configured
#define hl_setup_business hl_local_setup_business
#define hl_session_get hl_local_session_get
#define hl_session_start hl_local_session_start
#define hl_session_lock hl_local_session_lock
#define hl_session_logout hl_local_session_logout
#define hl_create_contact hl_local_create_contact
#define hl_create_product hl_local_create_product
#define hl_create_warehouse hl_local_create_warehouse
#define hl_create_cash_account hl_local_create_cash_account
#define hl_set_setting hl_local_set_setting
#define hl_get_setting hl_local_get_setting
#define hl_first_id hl_local_first_id
#define hl_post_invoice hl_local_post_invoice
#define hl_create_draft hl_local_create_draft
#define hl_post_payment hl_local_post_payment
#define hl_post_payment_assigned hl_local_post_payment_assigned
#define hl_post_expense hl_local_post_expense
#define hl_cash_transfer hl_local_cash_transfer
#define hl_stock_adjust hl_local_stock_adjust
#define hl_opening_stock hl_local_opening_stock
#define hl_stock_transfer hl_local_stock_transfer
#define hl_create_cheque hl_local_create_cheque
#define hl_settle_cheque hl_local_settle_cheque
#define hl_manual_journal hl_local_manual_journal
#define hl_void_document hl_local_void_document
#define hl_opening_balance hl_local_opening_balance
#define hl_close_fiscal_period hl_local_close_fiscal_period
#define hl_contact_balance hl_local_contact_balance
#define hl_stock hl_local_stock
#define hl_net_sales hl_local_net_sales
#define hl_cogs hl_local_cogs
#define hl_journals_balanced hl_local_journals_balanced
#define hl_dashboard_data hl_local_dashboard_data
#define hl_chart_data hl_local_chart_data
#define hl_dashboard_home_data hl_local_dashboard_home_data
#define hl_route_table hl_local_route_table
#define hl_report_table hl_local_report_table
#define hl_export_route_csv hl_local_export_route_csv
#define hl_export_invoice_pdf hl_local_export_invoice_pdf
#define hl_export_report_pdf hl_local_export_report_pdf
#define hl_latest_invoice_id hl_local_latest_invoice_id
#define hl_list_products hl_local_list_products
#define hl_product_by_barcode hl_local_product_by_barcode
#define hl_set_product_barcode hl_local_set_product_barcode
#define hl_list_contacts hl_local_list_contacts
#define hl_list_warehouses hl_local_list_warehouses
#define hl_list_cash_accounts hl_local_list_cash_accounts
#define hl_set_contact_archived hl_local_set_contact_archived
#define hl_set_product_active hl_local_set_product_active
#define hl_update_contact hl_local_update_contact
#define hl_update_product hl_local_update_product
#define hl_find_contact_by_code hl_local_find_contact_by_code
#define hl_find_product_by_sku hl_local_find_product_by_sku
#define hl_find_document_by_number hl_local_find_document_by_number
#define hl_find_cheque_by_number hl_local_find_cheque_by_number
#define hl_find_cash_by_name hl_local_find_cash_by_name
#define hl_find_warehouse_by_code hl_local_find_warehouse_by_code
#define hl_find_account_by_code hl_local_find_account_by_code
#define hl_find_product_by_name hl_local_find_product_by_name
#define hl_find_journal_by_number hl_local_find_journal_by_number
#define hl_create_account hl_local_create_account
#define hl_create_user hl_local_create_user
#define hl_contact_documents_table hl_local_contact_documents_table
#define hl_journal_lines_table hl_local_journal_lines_table
#define hl_stock_ledger_table hl_local_stock_ledger_table
#define hl_contact_ledger_table hl_local_contact_ledger_table
#define hl_document_lines_table hl_local_document_lines_table
#define hl_document_info_get hl_local_document_info_get
#define hl_document_line_discount_bps hl_local_document_line_discount_bps
#define hl_duplicate_document hl_local_duplicate_document
#define hl_delete_draft hl_local_delete_draft
#define hl_search_global hl_local_search_global
#define hl_notifications hl_local_notifications
#define hl_theme_export hl_local_theme_export
#define hl_theme_import hl_local_theme_import
#define hl_set_user_password hl_local_set_user_password
#define hl_verify_user_password hl_local_verify_user_password
#define hl_user_has_password hl_local_user_has_password
#define hl_user_role hl_local_user_role
#define hl_user_protection hl_local_user_protection
#define hl_list_local_users hl_local_list_local_users
#define hl_list_assignable_users hl_local_list_assignable_users
#define hl_current_user_id hl_local_current_user_id
#define hl_user_profile_get hl_local_user_profile_get
#define hl_list_user_profiles hl_local_list_user_profiles
#define hl_user_profile_timeline hl_local_user_profile_timeline
#define hl_buyer_profile_get hl_local_buyer_profile_get
#define hl_buyer_profile_timeline hl_local_buyer_profile_timeline
#define hl_document_payments hl_local_document_payments
#define hl_contact_details_get hl_local_contact_details_get
#define hl_contact_details_update hl_local_contact_details_update
#define hl_attachment_add hl_local_attachment_add
#define hl_attachment_list hl_local_attachment_list
#define hl_attachment_get hl_local_attachment_get
#define hl_attachment_delete hl_local_attachment_delete
#define hl_startup_state hl_local_startup_state
#define hl_credential_commit hl_local_credential_commit
#define hl_authenticate hl_local_authenticate
#define hl_auth_throttle_wait hl_local_auth_throttle_wait
#define hl_password_change hl_local_password_change
#define hl_auth_grant hl_local_auth_grant
#define hl_password_remove hl_local_password_remove
#define hl_recovery_replace_granted hl_local_recovery_replace_granted


int hl_fail(hl_db *db, int code, const char *msg);
int hl_exec(hl_db *db, const char *sql);
/* Read and execute a SQL file. rel is like "migrations/001_init.sql";
 * env_var (may be NULL) names an env var holding an
 * explicit file path override. Search: env override, $HELIUM_DATA_DIR/rel,
 * <exe>/../share/helium/rel, <exe>/share/helium/rel, <exe>/rel, ./rel,
 * ../rel, build-time source dir, installed share/helium dir. */
int hl_load_sql(hl_db *db, const char *rel, const char *env_var);
int hl_exec_sql_file(hl_db *db, const char *path);
int hl_begin(hl_db *db);
int hl_commit(hl_db *db);
void hl_rollback(hl_db *db);
/* Prepared helpers: bind text/int64 by 1-based index via format-free calls. */
sqlite3_stmt *hl_prep(hl_db *db, const char *sql);
int hl_step_done(hl_db *db, sqlite3_stmt *st);
int64_t hl_scalar_i64(hl_db *db, const char *sql, int64_t p1, int *found);
int hl_audit(hl_db *db, const char *action, int64_t doc_id, const char *detail);
int64_t hl_account_id(hl_db *db, const char *code);
int hl_journal_begin(hl_db *db, int64_t doc_id, const char *date, const char *note,
                     int64_t *out_journal_id);
int hl_journal_line(hl_db *db, int64_t journal_id, const char *account_code,
                    hl_money debit, hl_money credit, int64_t contact_id,
                    int64_t cash_account_id);
int hl_new_document(hl_db *db, int kind, const char *status, int64_t contact_id,
                    int64_t warehouse_id, const char *date, const char *due,
                    hl_money total, hl_money discount, int discount_bps, hl_money tax,
                    int64_t original_id, const char *idem, const char *note,
                    int64_t *out_id, char *number_out, size_t number_cap);
int hl_check_open_period(hl_db *db, const char *date);
int hl_stock_move(hl_db *db, int64_t doc_id, int64_t product_id, int64_t warehouse_id,
                  hl_qty delta_milli, hl_money value_delta, const char *date,
                  const char *kind);
/* Outbound at weighted average; returns value removed. Checks negative stock. */
int hl_stock_out(hl_db *db, int64_t product_id, int64_t warehouse_id,
                 hl_qty qty_milli, hl_money *value_out);
int hl_stock_in(hl_db *db, int64_t product_id, int64_t warehouse_id,
                hl_qty qty_milli, hl_money value_in);
int hl_is_service(hl_db *db, int64_t product_id);
/* Gregorian ISO date -> Jalali with Persian digits (query.c). */
void hl_fmt_date_fa(char *buf, size_t cap, const char *iso);
/* Current canonical UTC + stored Jalali timestamp pair (query.c). */
void hl_now_timestamps(char *utc, size_t ucap, char *jalali, size_t jcap);
/* Authenticated caller (network host-set, else active local session).
 * Returns user id or 0; username/role filled when known. */
int64_t hl_current_user(hl_db *db, char *username, size_t ucap,
                        char *role, size_t rcap);
/* Validate an assignee for a new invoice/payment: 0 defaults to the
 * current user; a named assignee must be an active user; a known
 * viewer caller may not create/assign. */
int hl_validate_assignee(hl_db *db, int64_t assigned_user_id,
                         int64_t *out_assigned);
/* Network login check (auth.c): throttling + protected-account +
 * password verify, without touching the local session record.
 * Generic HL_ERR_VALIDATION for unknown/inactive/unprotected/wrong. */
int hl_net_authenticate(hl_db *db, const char *username,
                        const char *password, char *role_out,
                        size_t role_cap, char *user_out, size_t user_cap,
                        int *wait_seconds);
#endif
