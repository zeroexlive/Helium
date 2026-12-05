/* Offline onboarding spec tests: startup state machine, atomic
 * workspace creation, Argon2id credentials, recovery key, throttling,
 * password set/change/remove, restore-to-new. */
#include "helium.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>

#define CHECK(cond) do { if (!(cond)) { \
    fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
    return 1; } } while (0)

static void rm_db(const char *path) {
    char buf[256];
    remove(path);
    snprintf(buf, sizeof buf, "%s-wal", path); remove(buf);
    snprintf(buf, sizeof buf, "%s-shm", path); remove(buf);
    snprintf(buf, sizeof buf, "%s-journal", path); remove(buf);
}
static int file_contains(const char *path, const char *needle) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    char buf[8192];
    size_t n, nl = strlen(needle), carry = 0;
    int found = 0;
    while ((n = fread(buf + carry, 1, sizeof buf - carry, f)) > 0) {
        size_t total = carry + n;
        for (size_t i = 0; i + nl <= total; i++)
            if (!memcmp(buf + i, needle, nl)) { found = 1; break; }
        if (found) break;
        carry = nl > 1 ? nl - 1 : 0;
        if (carry > total) carry = total;
        memmove(buf, buf + total - carry, carry);
    }
    fclose(f);
    return found;
}
static hl_setup2 base_setup(const hl_credential *cred, int protected_) {
    hl_setup2 s = {
        .business_name = "کسب‌وکار آزمون", .owner_name = "مالک",
        .tax_id = "00123", .phone = "000", .address = "تهران",
        .currency = "IRR", .currency_display = "تومان", .calendar = "jalali",
        .fiscal_name = "۱۴۰۵", .fiscal_start = "2026-03-21",
        .fiscal_end = "2027-03-20", .warehouse_name = "انبار اصلی",
        .cash_account_name = "صندوق", .admin_display_name = "مدیر",
        .admin_username = "admin", .protected_account = protected_,
        .credential = cred, .backup_path = "", .backup_auto = 0,
        .theme = "light", .language = "fa",
    };
    return s;
}

int main(void) {
    char err[256] = "";
    hl_workspace_info info;

    /* Fresh: no workspace -> welcome; corrupt -> error, never welcome. */
    rm_db("helium-ob-fresh.db");
    CHECK(hl_workspace_inspect("helium-ob-fresh.db", &info) == HL_OK);
    CHECK(info.state == HL_START_WELCOME && !info.configured);
    FILE *f = fopen("helium-ob-corrupt.db", "wb");
    CHECK(f != NULL);
    fputs("this is not sqlite at all, just garbage bytes........", f);
    fclose(f);
    CHECK(hl_workspace_inspect("helium-ob-corrupt.db", &info) == HL_OK);
    CHECK(info.state == HL_START_ERROR);
    /* Truncated real header also errors. */
    f = fopen("helium-ob-corrupt.db", "wb");
    CHECK(f != NULL);
    fwrite("SQLite format 3\0garbage", 1, 23, f);
    fclose(f);
    CHECK(hl_workspace_inspect("helium-ob-corrupt.db", &info) == HL_OK);
    CHECK(info.state == HL_START_ERROR);
    remove("helium-ob-corrupt.db");

    /* Unprotected setup: atomic create, next startup -> dashboard. */
    rm_db("helium-ob-open.db");
    hl_setup2 open_setup = base_setup(NULL, 0);
    CHECK(hl_create_workspace("helium-ob-open.db", &open_setup) == HL_OK);
    CHECK(hl_workspace_inspect("helium-ob-open.db", &info) == HL_OK);
    CHECK(info.configured && info.state == HL_START_DASHBOARD);
    CHECK(info.user_count == 1 && info.protected_count == 0);
    /* No overwrite of an existing workspace. */
    CHECK(hl_create_workspace("helium-ob-open.db", &open_setup) ==
          HL_ERR_VALIDATION);
    hl_db *db = hl_open("helium-ob-open.db", err, sizeof err);
    CHECK(db != NULL);
    CHECK(hl_startup_state(db, &info) == HL_OK);
    CHECK(info.state == HL_START_DASHBOARD);
    CHECK(hl_user_protection(db, "admin") == 0);
    /* Zero stock/balances: no documents were generated. */
    hl_money net = -1;
    CHECK(hl_net_sales(db, &net) == HL_OK && net == 0);

    /* Set password: policy, prepare, commit, session invalidated. */
    hl_credential cred;
    char recovery[64] = "";
    CHECK(hl_credential_prepare("short", &cred, recovery, sizeof recovery) ==
          HL_ERR_VALIDATION);
    CHECK(hl_credential_prepare("correct horse battery", &cred,
                                recovery, sizeof recovery) == HL_OK);
    CHECK(strlen(recovery) >= 32); /* grouped >=128-bit key */
    CHECK(hl_credential_commit(db, "admin", &cred) == HL_OK);
    CHECK(hl_user_protection(db, "admin") == 1);
    hl_session sess;
    CHECK(hl_session_get(db, &sess) == HL_OK);
    CHECK(sess.state == HL_SESSION_LOGGED_OUT);
    /* Protected startup -> login, never auto-login. */
    CHECK(hl_startup_state(db, &info) == HL_OK);
    CHECK(info.state == HL_START_LOGIN);
    hl_close(db);
    CHECK(!file_contains("helium-ob-open.db", "correct horse battery"));
    CHECK(!file_contains("helium-ob-open.db", recovery));
    db = hl_open("helium-ob-open.db", err, sizeof err);
    CHECK(db != NULL);
    CHECK(hl_startup_state(db, &info) == HL_OK && info.state == HL_START_LOGIN);

    /* Generic auth errors + persistent capped throttling. */
    int wait = -1;
    CHECK(hl_authenticate(db, "admin", "wrong-password-1", 1, &wait) ==
          HL_ERR_VALIDATION);
    CHECK(hl_authenticate(db, "nobody", "wrong-password-1", 1, &wait) ==
          HL_ERR_VALIDATION);
    CHECK(hl_authenticate(db, "admin", "wrong-password-2", 1, &wait) ==
          HL_ERR_VALIDATION);
    CHECK(hl_authenticate(db, "admin", "wrong-password-3", 1, &wait) ==
          HL_ERR_VALIDATION);
    CHECK(wait >= 0 && wait <= 1); /* 3rd failure: 2^(3-3) = 1s delay */
    /* That 1s window (second-resolution clock) can legitimately expire
     * before a close/reopen on a slow machine, so it cannot prove
     * persistence. Escalate with real failures to a longer documented
     * delay instead: clearing only the next-allowed timestamp (the
     * failure count stays) lets each further wrong password record a
     * genuine failure, doubling the delay 2s -> 4s -> 8s -> 16s.
     * Throttled attempts themselves must not extend the delay. */
    for (int i = 4; i <= 7; i++) {
        char wrong[32];
        snprintf(wrong, sizeof wrong, "wrong-password-%d", i);
        hl_set_setting(db, "auth.next.admin", "0");
        CHECK(hl_authenticate(db, "admin", wrong, 1, &wait) ==
              HL_ERR_VALIDATION);
    }
    CHECK(wait > 4 && wait <= 16); /* 7th failure: 2^(7-3) = 16s delay */
    /* Even the correct password is throttled now. */
    CHECK(hl_authenticate(db, "admin", "correct horse battery", 1, &wait) ==
          HL_ERR_VALIDATION);
    CHECK(wait > 0);
    hl_close(db);
    db = hl_open("helium-ob-open.db", err, sizeof err);
    CHECK(db != NULL);
    CHECK(hl_auth_throttle_wait(db, "admin", &wait) == HL_OK && wait > 0);
    /* Clear throttle the way time passing would (test-only settings). */
    hl_set_setting(db, "auth.next.admin", "0");
    hl_set_setting(db, "auth.fail.admin", "0");
    CHECK(hl_authenticate(db, "admin", "correct horse battery", 1, &wait) ==
          HL_OK);
    CHECK(hl_session_get(db, &sess) == HL_OK && sess.state == HL_SESSION_ACTIVE);
    char remembered[128] = "";
    CHECK(hl_get_setting(db, "auth.remember_user", remembered,
                         sizeof remembered) == HL_OK);
    CHECK(strcmp(remembered, "admin") == 0);

    /* Change password: old fails, new works, recovery retained. */
    CHECK(hl_password_change(db, "admin", "wrong-current-1",
                             "new passphrase 42") == HL_ERR_VALIDATION);
    CHECK(hl_password_change(db, "admin", "correct horse battery",
                             "new passphrase 42") == HL_OK);
    CHECK(hl_session_get(db, &sess) == HL_OK &&
          sess.state == HL_SESSION_LOGGED_OUT);
    CHECK(hl_authenticate(db, "admin", "correct horse battery", 0, &wait) ==
          HL_ERR_VALIDATION);
    hl_set_setting(db, "auth.next.admin", "0");
    hl_set_setting(db, "auth.fail.admin", "0");
    CHECK(hl_authenticate(db, "admin", "new passphrase 42", 0, &wait) == HL_OK);

    /* Removal: wrong key fails, valid key alone does not remove,
     * grant is one-shot, cancel-equivalent (no consume) keeps password. */
    char token[64] = "";
    CHECK(hl_auth_grant(db, "admin", "remove", 1, "XXXX-XXXX-XXXX",
                        token, sizeof token) == HL_ERR_VALIDATION);
    hl_set_setting(db, "auth.next.admin", "0");
    hl_set_setting(db, "auth.fail.admin", "0");
    CHECK(hl_auth_grant(db, "admin", "remove", 1, recovery,
                        token, sizeof token) == HL_OK);
    CHECK(hl_user_protection(db, "admin") == 1); /* not removed yet */
    CHECK(hl_password_remove(db, "admin", "deadbeefdeadbeef") ==
          HL_ERR_VALIDATION);
    CHECK(hl_user_protection(db, "admin") == 1);
    /* The bad consume destroyed the grant; issue a fresh one. */
    CHECK(hl_auth_grant(db, "admin", "remove", 0, "new passphrase 42",
                        token, sizeof token) == HL_OK);
    CHECK(hl_password_remove(db, "admin", token) == HL_OK);
    CHECK(hl_user_protection(db, "admin") == 0);
    CHECK(hl_password_remove(db, "admin", token) == HL_ERR_VALIDATION);
    /* Old recovery key is dead too. */
    CHECK(hl_auth_grant(db, "admin", "remove", 1, recovery,
                        token, sizeof token) == HL_ERR_VALIDATION);
    CHECK(hl_startup_state(db, &info) == HL_OK);
    CHECK(info.state == HL_START_DASHBOARD);
    hl_close(db);
    rm_db("helium-ob-open.db");

    /* Protected setup from scratch + restore-to-new preserves auth. */
    rm_db("helium-ob-prot.db");
    rm_db("helium-ob-restored.db");
    hl_credential cred2;
    char recovery2[64] = "";
    CHECK(hl_credential_prepare("protected setup pw", &cred2,
                                recovery2, sizeof recovery2) == HL_OK);
    hl_setup2 prot_setup = base_setup(&cred2, 1);
    CHECK(hl_create_workspace("helium-ob-prot.db", &prot_setup) == HL_OK);
    CHECK(hl_workspace_inspect("helium-ob-prot.db", &info) == HL_OK);
    CHECK(info.state == HL_START_LOGIN && info.protected_count == 1);
    CHECK(!file_contains("helium-ob-prot.db", "protected setup pw"));
    CHECK(!file_contains("helium-ob-prot.db", recovery2));

    /* Restore: inspect on temp copy, import to new only. */
    CHECK(hl_restore_inspect("helium-ob-prot.db", &info) == HL_OK);
    CHECK(info.configured && info.protected_count == 1);
    CHECK(hl_restore_to_new("helium-ob-prot.db", "helium-ob-prot.db",
                            &info) == HL_ERR_VALIDATION);
    CHECK(hl_restore_to_new("helium-ob-prot.db", "helium-ob-restored.db",
                            &info) == HL_OK);
    CHECK(info.state == HL_START_LOGIN && info.protected_count == 1);
    db = hl_open("helium-ob-restored.db", err, sizeof err);
    CHECK(db != NULL);
    CHECK(hl_startup_state(db, &info) == HL_OK && info.state == HL_START_LOGIN);
    CHECK(hl_authenticate(db, "admin", "protected setup pw", 1, &wait) == HL_OK);
    /* Rotate recovery key with grant; old key dies, password intact. */
    hl_credential rot;
    char recovery3[64] = "";
    memset(&rot, 0, sizeof rot);
    CHECK(hl_recovery_prepare(&rot, recovery3, sizeof recovery3) == HL_OK);
    CHECK(hl_auth_grant(db, "admin", "rotate", 0, "protected setup pw",
                        token, sizeof token) == HL_OK);
    CHECK(hl_recovery_replace_granted(db, "admin", token, &rot) == HL_OK);
    CHECK(hl_auth_grant(db, "admin", "remove", 1, recovery2,
                        token, sizeof token) == HL_ERR_VALIDATION);
    hl_set_setting(db, "auth.next.admin", "0");
    hl_set_setting(db, "auth.fail.admin", "0");
    CHECK(hl_auth_grant(db, "admin", "remove", 1, recovery3,
                        token, sizeof token) == HL_OK);
    hl_close(db);
    /* Original untouched by restore. */
    CHECK(hl_workspace_inspect("helium-ob-prot.db", &info) == HL_OK);
    CHECK(info.protected_count == 1);
    rm_db("helium-ob-prot.db");
    rm_db("helium-ob-restored.db");

    /* Bad backup inspect is an explicit error. */
    f = fopen("helium-ob-bad.db", "wb");
    CHECK(f != NULL);
    fputs("nope", f);
    fclose(f);
    CHECK(hl_restore_inspect("helium-ob-bad.db", &info) == HL_OK);
    CHECK(info.state == HL_START_ERROR);
    remove("helium-ob-bad.db");

    printf("onboarding ok\n");
    return 0;
}
