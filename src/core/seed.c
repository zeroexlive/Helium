#include "internal.h"

/* Sample data is NOT in code. It lives in data/sample.sql and is read and
 * executed at runtime only when explicitly requested (--seed). */
int hl_load_sample_sql(hl_db *db, const char *path) {
    if (!path || !*path)
        return hl_fail(db, HL_ERR_VALIDATION, "sample SQL path required");
    if (hl_scalar_i64(db, "SELECT COUNT(*) FROM contacts WHERE sample=1", 0, NULL) > 0)
        return HL_OK; /* idempotent */
    return hl_exec_sql_file(db, path);
}
int hl_seed_sample(hl_db *db) {
    if (hl_scalar_i64(db, "SELECT COUNT(*) FROM contacts WHERE sample=1", 0, NULL) > 0)
        return HL_OK; /* idempotent */
    return hl_load_sql(db, "data/sample.sql", "HELIUM_SAMPLE_SQL");
}
