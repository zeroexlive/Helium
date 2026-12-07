#ifndef HL_INTERNAL_H
#define HL_INTERNAL_H
#include "helium.h"
#include <sqlite3.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

struct hl_db { sqlite3 *sq; char err[256]; };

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
#endif
