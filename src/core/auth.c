/* Offline onboarding / local security core (HELIUM_OFFLINE_ONBOARDING_SPEC).
 * Password and recovery-key verifiers are Argon2id via libsodium when
 * available, PBKDF2-HMAC-SHA256 via OpenSSL as fallback. No hand-rolled
 * cryptography, no plaintext secrets stored or logged. */
#include "internal.h"
#include "platform.h"
#include <ctype.h>
#include <time.h>
#ifdef HELIUM_HAVE_SODIUM
#include <sodium.h>
#endif
#ifdef HELIUM_HAVE_OPENSSL
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <openssl/sha.h>
#endif
#if defined(__linux__)
#include <sys/random.h>
#endif
#if defined(_WIN32)
#include <bcrypt.h>
#endif

static void wipe(void *p, size_t n) {
#if defined(HELIUM_HAVE_SODIUM)
    sodium_memzero(p, n);
#else
    volatile unsigned char *v = p;
    while (n--) *v++ = 0;
#endif
}
static int random_bytes(unsigned char *out, size_t n) {
#if defined(HELIUM_HAVE_SODIUM)
    if (sodium_init() < 0) return -1;
    randombytes_buf(out, n);
    return 0;
#elif defined(HELIUM_HAVE_OPENSSL)
    return RAND_bytes(out, (int)n) == 1 ? 0 : -1;
#elif defined(_WIN32)
    return BCryptGenRandom(NULL, out, (ULONG)n,
                           BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0
               ? 0
               : -1;
#elif defined(__linux__)
    size_t done = 0;
    while (done < n) {
        ssize_t r = getrandom(out + done, n - done, 0);
        if (r <= 0) return -1;
        done += (size_t)r;
    }
    return 0;
#else
    (void)out; (void)n;
    return -1;
#endif
}
static void to_hex(const unsigned char *in, size_t n, char *out) {
    static const char *H = "0123456789abcdef";
    for (size_t i = 0; i < n; i++) {
        out[i * 2] = H[in[i] >> 4];
        out[i * 2 + 1] = H[in[i] & 15];
    }
    out[n * 2] = 0;
}
static int from_hex(const char *in, unsigned char *out, size_t cap) {
    size_t n = strlen(in);
    if (n % 2 || n / 2 > cap) return -1;
    for (size_t i = 0; i < n / 2; i++) {
        unsigned v;
        if (sscanf(in + i * 2, "%2x", &v) != 1) return -1;
        out[i] = (unsigned char)v;
    }
    return (int)(n / 2);
}
static int const_time_eq(const unsigned char *a, const unsigned char *b, size_t n) {
    unsigned diff = 0;
    for (size_t i = 0; i < n; i++) diff |= (unsigned)(a[i] ^ b[i]);
    return diff == 0;
}

/* Hash a secret into a verifier (+ salt for the PBKDF2 fallback). */
static int hash_secret(const char *secret, char *verifier, size_t vcap,
                       char *salt_out, size_t scap) {
    if (salt_out && scap) salt_out[0] = 0;
#if defined(HELIUM_HAVE_SODIUM)
    if (sodium_init() < 0) return HL_ERR;
    /* Argon2id, ops=2, mem=16 MiB: interactive on low-end hardware. */
    if (vcap <= crypto_pwhash_STRBYTES) return HL_ERR;
    if (crypto_pwhash_str_alg(verifier, secret, strlen(secret), 2,
                              16u * 1024u * 1024u,
                              crypto_pwhash_ALG_ARGON2ID13) != 0)
        return HL_ERR;
    return HL_OK;
#elif defined(HELIUM_HAVE_OPENSSL)
    unsigned char salt[16], hash[32];
    if (random_bytes(salt, sizeof salt) != 0) return HL_ERR;
    if (PKCS5_PBKDF2_HMAC(secret, -1, salt, (int)sizeof salt, 210000,
                          EVP_sha256(), (int)sizeof hash, hash) != 1)
        return HL_ERR;
    if (vcap < 65 || !salt_out || scap < 33) return HL_ERR;
    to_hex(hash, sizeof hash, verifier);
    to_hex(salt, sizeof salt, salt_out);
    wipe(hash, sizeof hash);
    return HL_OK;
#else
    (void)secret; (void)verifier; (void)vcap;
    return HL_ERR;
#endif
}
static int verify_secret(const char *secret, const char *verifier,
                         const char *salt_hex) {
    if (!verifier || !verifier[0]) return HL_ERR_VALIDATION;
    if (strncmp(verifier, "$argon2", 7) == 0) {
#if defined(HELIUM_HAVE_SODIUM)
        if (sodium_init() < 0) return HL_ERR;
        return crypto_pwhash_str_verify(verifier, secret ? secret : "",
                                        strlen(secret ? secret : "")) == 0
                   ? HL_OK : HL_ERR_VALIDATION;
#else
        return HL_ERR;
#endif
    }
#if defined(HELIUM_HAVE_OPENSSL)
    unsigned char salt[32], want[32], got[32];
    int salt_len = from_hex(salt_hex ? salt_hex : "", salt, sizeof salt);
    int want_len = from_hex(verifier, want, sizeof want);
    if (salt_len <= 0 || want_len != 32) return HL_ERR;
    if (PKCS5_PBKDF2_HMAC(secret ? secret : "", -1, salt, salt_len, 210000,
                          EVP_sha256(), 32, got) != 1)
        return HL_ERR;
    int ok = const_time_eq(got, want, 32);
    wipe(got, sizeof got);
    return ok ? HL_OK : HL_ERR_VALIDATION;
#else
    (void)secret; (void)salt_hex;
    return HL_ERR;
#endif
}
static int sha256_hex(const char *in, char *out, size_t cap) {
    unsigned char digest[32];
#if defined(HELIUM_HAVE_SODIUM)
    if (sodium_init() < 0) return HL_ERR;
    crypto_hash_sha256(digest, (const unsigned char *)in, strlen(in));
#elif defined(HELIUM_HAVE_OPENSSL)
    SHA256((const unsigned char *)in, strlen(in), digest);
#else
    (void)in;
    return HL_ERR;
#endif
    if (cap < 65) return HL_ERR;
    to_hex(digest, sizeof digest, out);
    return HL_OK;
}

static void trim_copy(const char *in, char *out, size_t cap) {
    const char *s = in ? in : "";
    while (*s && isspace((unsigned char)*s)) s++;
    size_t n = strlen(s);
    while (n && isspace((unsigned char)s[n - 1])) n--;
    if (n >= cap) n = cap - 1;
    memcpy(out, s, n);
    out[n] = 0;
}
typedef struct {
    int64_t id;
    char username[128], display[128], role[32];
    char hash[256], salt[64], recovery_hash[256], recovery_salt[64];
    char protection[16];
    int active;
} UserRow;
static void col_copy(char *out, size_t cap, sqlite3_stmt *st, int col) {
    const unsigned char *t = sqlite3_column_text(st, col);
    snprintf(out, cap, "%s", t ? (const char *)t : "");
}
/* Username lookup is normalization-insensitive (trim, Persian/Arabic
 * letter and digit folding, Latin case) without mutating stored names. */
static int find_user(hl_db *db, const char *username, UserRow *out) {
    char want[256], trimmed[128];
    trim_copy(username, trimmed, sizeof trimmed);
    hl_normalize_fa(trimmed, want, sizeof want);
    sqlite3_stmt *st = hl_prep(db,
        "SELECT id,username,display_name,role,password_hash,password_salt,"
        "recovery_hash,recovery_salt,protection,active FROM users ORDER BY id");
    if (!st) return HL_ERR;
    int rc = HL_ERR_NOT_FOUND;
    while (sqlite3_step(st) == SQLITE_ROW) {
        UserRow u;
        memset(&u, 0, sizeof u);
        u.id = sqlite3_column_int64(st, 0);
        col_copy(u.username, sizeof u.username, st, 1);
        col_copy(u.display, sizeof u.display, st, 2);
        col_copy(u.role, sizeof u.role, st, 3);
        col_copy(u.hash, sizeof u.hash, st, 4);
        col_copy(u.salt, sizeof u.salt, st, 5);
        col_copy(u.recovery_hash, sizeof u.recovery_hash, st, 6);
        col_copy(u.recovery_salt, sizeof u.recovery_salt, st, 7);
        col_copy(u.protection, sizeof u.protection, st, 8);
        u.active = sqlite3_column_int(st, 9);
        char have[256];
        hl_normalize_fa(u.username, have, sizeof have);
        if (!strcmp(want, have)) {
            if (out) *out = u;
            rc = HL_OK;
            break;
        }
    }
    sqlite3_finalize(st);
    return rc;
}
static int user_is_protected(const UserRow *u) {
    return u->hash[0] != 0;
}
int hl_user_protection(hl_db *db, const char *username) {
    UserRow u;
    if (find_user(db, username, &u) != HL_OK || !u.active) return -1;
    return user_is_protected(&u) ? 1 : 0;
}
int hl_user_has_password(hl_db *db, const char *username) {
    return hl_user_protection(db, username) == 1;
}
int hl_list_local_users(hl_db *db, hl_named *out, int cap, int *count) {
    sqlite3_stmt *st = hl_prep(db,
        "SELECT id,username,display_name,role,LENGTH(password_hash) "
        "FROM users WHERE active=1 ORDER BY id");
    if (!st) return HL_ERR;
    int n = 0;
    while (sqlite3_step(st) == SQLITE_ROW && n < cap) {
        memset(&out[n], 0, sizeof out[n]);
        out[n].id = sqlite3_column_int64(st, 0);
        col_copy(out[n].name, sizeof out[n].name, st, 1);
        char display[128], role[32];
        col_copy(display, sizeof display, st, 2);
        col_copy(role, sizeof role, st, 3);
        snprintf(out[n].sub, sizeof out[n].sub, "%s%s%s",
                 display[0] ? display : role, display[0] ? " — " : "",
                 display[0] ? role : "");
        out[n].archived = sqlite3_column_int64(st, 4) > 0; /* protected */
        n++;
    }
    sqlite3_finalize(st);
    if (count) *count = n;
    return HL_OK;
}

/* --- persistent capped throttling (settings auth.*) --- */
static void throttle_keys(const char *username, char *fail_key, size_t fcap,
                          char *next_key, size_t ncap) {
    char norm[160];
    hl_normalize_fa(username ? username : "", norm, sizeof norm);
    snprintf(fail_key, fcap, "auth.fail.%s", norm);
    snprintf(next_key, ncap, "auth.next.%s", norm);
}
int hl_auth_throttle_wait(hl_db *db, const char *username, int *wait_seconds) {
    char fk[200], nk[200], v[32] = "";
    throttle_keys(username, fk, sizeof fk, nk, sizeof nk);
    long next = 0;
    if (hl_get_setting(db, nk, v, sizeof v) == HL_OK) next = strtol(v, NULL, 10);
    long wait = next - (long)time(NULL);
    if (wait_seconds) *wait_seconds = wait > 0 ? (int)wait : 0;
    return HL_OK;
}
static void throttle_record_failure(hl_db *db, const char *username) {
    char fk[200], nk[200], v[32] = "";
    throttle_keys(username, fk, sizeof fk, nk, sizeof nk);
    long fails = 0;
    if (hl_get_setting(db, fk, v, sizeof v) == HL_OK) fails = strtol(v, NULL, 10);
    fails++;
    snprintf(v, sizeof v, "%ld", fails);
    hl_set_setting(db, fk, v);
    if (fails >= 3) {
        long delay = 1L << (fails - 3 > 8 ? 8 : fails - 3);
        if (delay > 300) delay = 300; /* capped, never permanent lockout */
        snprintf(v, sizeof v, "%ld", (long)time(NULL) + delay);
        hl_set_setting(db, nk, v);
    }
}
static void throttle_clear(hl_db *db, const char *username) {
    char fk[200], nk[200];
    throttle_keys(username, fk, sizeof fk, nk, sizeof nk);
    hl_set_setting(db, fk, "0");
    hl_set_setting(db, nk, "0");
}

static int password_policy_ok(const char *password) {
    if (!password) return 0;
    size_t n = strlen(password);
    return n >= 12 && n <= 128;
}
/* >=128-bit recovery key, Crockford-style grouping XXXX-XXXX-... */
static int generate_recovery_key(char *out, size_t cap) {
    static const char *ALPH = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";
    unsigned char raw[20]; /* 160 bits of CSPRNG entropy */
    if (random_bytes(raw, sizeof raw) != 0) return HL_ERR;
    char plain[33];
    for (int i = 0; i < 32; i++) {
        int byte = i * 5 / 8, shift = i * 5 % 8;
        unsigned bits = raw[byte] |
                        (byte + 1 < 20 ? (unsigned)raw[byte + 1] << 8 : 0);
        plain[i] = ALPH[(bits >> shift) & 31];
    }
    plain[32] = 0;
    wipe(raw, sizeof raw);
    size_t o = 0;
    for (int i = 0; i < 32 && o + 2 < cap; i++) {
        if (i && i % 4 == 0) out[o++] = '-';
        out[o++] = plain[i];
    }
    out[o] = 0;
    wipe(plain, sizeof plain);
    return o > 0 ? HL_OK : HL_ERR;
}
static void normalize_recovery_key(const char *in, char *out, size_t cap) {
    size_t o = 0;
    for (const char *p = in ? in : ""; *p && o + 1 < cap; p++) {
        if (*p == '-' || *p == ' ') continue;
        out[o++] = (char)toupper((unsigned char)*p);
    }
    out[o] = 0;
}
int hl_recovery_prepare(hl_credential *out, char *recovery_key,
                        size_t recovery_cap) {
    if (!out || !recovery_key || recovery_cap < 40) return HL_ERR_VALIDATION;
    if (generate_recovery_key(recovery_key, recovery_cap) != HL_OK)
        return HL_ERR;
    char norm[64];
    normalize_recovery_key(recovery_key, norm, sizeof norm);
    int rc = hash_secret(norm, out->recovery_verifier,
                         sizeof out->recovery_verifier,
                         out->recovery_salt, sizeof out->recovery_salt);
    wipe(norm, sizeof norm);
    if (rc != HL_OK) wipe(recovery_key, recovery_cap);
    return rc;
}
int hl_credential_prepare(const char *password, hl_credential *out,
                          char *recovery_key, size_t recovery_cap) {
    if (!out || !password_policy_ok(password)) return HL_ERR_VALIDATION;
    memset(out, 0, sizeof *out);
    int rc = hash_secret(password, out->password_verifier,
                         sizeof out->password_verifier,
                         out->password_salt, sizeof out->password_salt);
    if (rc != HL_OK) return rc;
    return hl_recovery_prepare(out, recovery_key, recovery_cap);
}
static int apply_credential(hl_db *db, const char *username,
                            const hl_credential *cred, int invalidate) {
    UserRow u;
    if (find_user(db, username, &u) != HL_OK || !u.active)
        return hl_fail(db, HL_ERR_NOT_FOUND, "user not found");
    sqlite3_stmt *st = hl_prep(db,
        "UPDATE users SET password_hash=?1,password_salt=?2,"
        "recovery_hash=?3,recovery_salt=?4,protection='password' WHERE id=?5");
    if (!st) return HL_ERR;
    sqlite3_bind_text(st, 1, cred->password_verifier, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 2, cred->password_salt, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 3, cred->recovery_verifier, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 4, cred->recovery_salt, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(st, 5, u.id);
    int rc = hl_step_done(db, st);
    if (rc == HL_OK && invalidate) {
        /* Credential change invalidates existing sessions. */
        hl_set_setting(db, "session.state", "logged_out");
        hl_set_setting(db, "session.user_id", "0");
    }
    if (rc == HL_OK) hl_audit(db, "تعریف رمز عبور", 0, u.username);
    return rc;
}
int hl_credential_commit(hl_db *db, const char *username,
                         const hl_credential *cred) {
    if (!cred || !cred->password_verifier[0])
        return hl_fail(db, HL_ERR_VALIDATION, "credential required");
    return apply_credential(db, username, cred, 1);
}
int hl_set_user_password(hl_db *db, const char *username, const char *password) {
    if (!username || !*username || !password || strlen(password) < 4)
        return hl_fail(db, HL_ERR_VALIDATION,
                       "username and a 4+ character password required");
    char verifier[256], salt[64];
    if (hash_secret(password, verifier, sizeof verifier, salt, sizeof salt) != HL_OK)
        return hl_fail(db, HL_ERR, "password hashing not built (OpenSSL not found)");
    UserRow u;
    if (find_user(db, username, &u) == HL_OK) {
        sqlite3_stmt *st = hl_prep(db,
            "UPDATE users SET password_hash=?1,password_salt=?2,"
            "protection='password' WHERE id=?3");
        if (!st) return HL_ERR;
        sqlite3_bind_text(st, 1, verifier, -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(st, 2, salt, -1, SQLITE_TRANSIENT);
        sqlite3_bind_int64(st, 3, u.id);
        return hl_step_done(db, st);
    }
    sqlite3_stmt *st = hl_prep(db,
        "INSERT INTO users(username,role,password_hash,password_salt,protection) "
        "VALUES(?1,'owner',?2,?3,'password')");
    if (!st) return HL_ERR;
    sqlite3_bind_text(st, 1, username, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 2, verifier, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 3, salt, -1, SQLITE_TRANSIENT);
    return hl_step_done(db, st);
}
int hl_verify_user_password(hl_db *db, const char *username, const char *password) {
    UserRow u;
    if (find_user(db, username, &u) != HL_OK || !u.active)
        return hl_fail(db, HL_ERR_NOT_FOUND, "user not found");
    if (!u.hash[0]) return HL_OK; /* no password set (legacy semantics) */
    int rc = verify_secret(password ? password : "", u.hash, u.salt);
    if (rc == HL_ERR_VALIDATION)
        return hl_fail(db, HL_ERR_VALIDATION, "wrong password");
    return rc;
}
int hl_authenticate(hl_db *db, const char *username, const char *password,
                    int remember, int *wait_seconds) {
    int wait = 0;
    hl_auth_throttle_wait(db, username, &wait);
    if (wait_seconds) *wait_seconds = wait;
    if (wait > 0)
        return hl_fail(db, HL_ERR_VALIDATION, "invalid credentials");
    UserRow u;
    int ok = find_user(db, username, &u) == HL_OK && u.active &&
             user_is_protected(&u) &&
             verify_secret(password ? password : "", u.hash, u.salt) == HL_OK;
    if (!ok) {
        throttle_record_failure(db, username);
        hl_auth_throttle_wait(db, username, &wait);
        if (wait_seconds) *wait_seconds = wait;
        return hl_fail(db, HL_ERR_VALIDATION, "invalid credentials");
    }
    throttle_clear(db, username);
    /* Upgrade a legacy PBKDF2 verifier to Argon2id on successful login. */
#if defined(HELIUM_HAVE_SODIUM)
    if (strncmp(u.hash, "$argon2", 7) != 0) {
        char verifier[256], salt[64];
        if (hash_secret(password, verifier, sizeof verifier,
                        salt, sizeof salt) == HL_OK) {
            sqlite3_stmt *st = hl_prep(db,
                "UPDATE users SET password_hash=?1,password_salt='' WHERE id=?2");
            if (st) {
                sqlite3_bind_text(st, 1, verifier, -1, SQLITE_TRANSIENT);
                sqlite3_bind_int64(st, 2, u.id);
                hl_step_done(db, st);
            }
        }
    }
#endif
    int rc = hl_session_start(db, u.username);
    if (rc != HL_OK) return rc;
    hl_set_setting(db, "auth.remember", remember ? "1" : "0");
    hl_set_setting(db, "auth.remember_user", remember ? u.username : "");
    if (!remember) hl_set_setting(db, "session.username", "");
    return HL_OK;
}
/* Network login: same throttling/protected rules as hl_authenticate
 * but no local session record is touched (the connection is the
 * session). Unprotected accounts are refused: network accounts must
 * have a password. Generic error for every failure mode. */
int hl_net_authenticate(hl_db *db, const char *username,
                        const char *password, char *role_out,
                        size_t role_cap, char *user_out, size_t user_cap,
                        int *wait_seconds) {
    int wait = 0;
    hl_auth_throttle_wait(db, username, &wait);
    if (wait_seconds) *wait_seconds = wait;
    if (wait > 0)
        return hl_fail(db, HL_ERR_VALIDATION, "invalid credentials");
    UserRow u;
    int ok = username && password &&
             find_user(db, username, &u) == HL_OK && u.active &&
             user_is_protected(&u) &&
             verify_secret(password, u.hash, u.salt) == HL_OK;
    if (!ok) {
        if (username && *username) throttle_record_failure(db, username);
        hl_auth_throttle_wait(db, username, &wait);
        if (wait_seconds) *wait_seconds = wait;
        return hl_fail(db, HL_ERR_VALIDATION, "invalid credentials");
    }
    throttle_clear(db, username);
    if (role_out && role_cap)
        snprintf(role_out, role_cap, "%s", u.role[0] ? u.role : "viewer");
    if (user_out && user_cap)
        snprintf(user_out, user_cap, "%s", u.username);
    return HL_OK;
}
int hl_password_change(hl_db *db, const char *username,
                       const char *current_password,
                       const char *new_password) {
    if (!password_policy_ok(new_password))
        return hl_fail(db, HL_ERR_VALIDATION, "password must be 12-128 characters");
    int wait = 0;
    hl_auth_throttle_wait(db, username, &wait);
    if (wait > 0) return hl_fail(db, HL_ERR_VALIDATION, "invalid credentials");
    UserRow u;
    int ok = find_user(db, username, &u) == HL_OK && u.active &&
             user_is_protected(&u) &&
             verify_secret(current_password ? current_password : "",
                           u.hash, u.salt) == HL_OK;
    if (!ok) {
        throttle_record_failure(db, username);
        return hl_fail(db, HL_ERR_VALIDATION, "invalid credentials");
    }
    throttle_clear(db, username);
    char verifier[256], salt[64];
    if (hash_secret(new_password, verifier, sizeof verifier,
                    salt, sizeof salt) != HL_OK)
        return hl_fail(db, HL_ERR, "password hashing failed");
    sqlite3_stmt *st = hl_prep(db,
        "UPDATE users SET password_hash=?1,password_salt=?2,"
        "protection='password' WHERE id=?3");
    if (!st) return HL_ERR;
    sqlite3_bind_text(st, 1, verifier, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 2, salt, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(st, 3, u.id);
    int rc = hl_step_done(db, st);
    if (rc == HL_OK) {
        hl_set_setting(db, "session.state", "logged_out");
        hl_set_setting(db, "session.user_id", "0");
        hl_audit(db, "تغییر رمز عبور", 0, u.username);
    }
    return rc;
}

/* --- one-shot grants (remove / rotate) --- */
int hl_auth_grant(hl_db *db, const char *username, const char *op,
                  int method, const char *secret,
                  char *token_out, size_t token_cap) {
    if (!op || (strcmp(op, "remove") && strcmp(op, "rotate")) ||
        !token_out || token_cap < 33)
        return hl_fail(db, HL_ERR_VALIDATION, "invalid credentials");
    int wait = 0;
    hl_auth_throttle_wait(db, username, &wait);
    if (wait > 0) return hl_fail(db, HL_ERR_VALIDATION, "invalid credentials");
    UserRow u;
    int ok = 0;
    if (find_user(db, username, &u) == HL_OK && u.active &&
        user_is_protected(&u)) {
        if (method == 1) {
            char norm[64];
            normalize_recovery_key(secret ? secret : "", norm, sizeof norm);
            ok = u.recovery_hash[0] &&
                 verify_secret(norm, u.recovery_hash, u.recovery_salt) == HL_OK;
            wipe(norm, sizeof norm);
        } else {
            ok = verify_secret(secret ? secret : "", u.hash, u.salt) == HL_OK;
        }
    }
    if (!ok) {
        throttle_record_failure(db, username);
        return hl_fail(db, HL_ERR_VALIDATION, "invalid credentials");
    }
    throttle_clear(db, username);
    unsigned char raw[16];
    if (random_bytes(raw, sizeof raw) != 0) return HL_ERR;
    to_hex(raw, sizeof raw, token_out);
    wipe(raw, sizeof raw);
    char hash[65], exp[32];
    if (sha256_hex(token_out, hash, sizeof hash) != HL_OK) return HL_ERR;
    snprintf(exp, sizeof exp, "%ld", (long)time(NULL) + 300);
    hl_set_setting(db, "auth.grant.hash", hash);
    hl_set_setting(db, "auth.grant.user", u.username);
    hl_set_setting(db, "auth.grant.op", op);
    hl_set_setting(db, "auth.grant.exp", exp);
    return HL_OK;
}
static int grant_consume(hl_db *db, const char *username, const char *op,
                         const char *token) {
    char hash[65] = "", want[65] = "", user[128] = "", gop[16] = "", exp[32] = "";
    hl_get_setting(db, "auth.grant.hash", want, sizeof want);
    hl_get_setting(db, "auth.grant.user", user, sizeof user);
    hl_get_setting(db, "auth.grant.op", gop, sizeof gop);
    hl_get_setting(db, "auth.grant.exp", exp, sizeof exp);
    /* One-shot: always destroy the grant, valid or not. */
    hl_set_setting(db, "auth.grant.hash", "");
    hl_set_setting(db, "auth.grant.exp", "0");
    if (!token || sha256_hex(token, hash, sizeof hash) != HL_OK ||
        !want[0] || strcmp(hash, want) != 0 || strcmp(gop, op) != 0 ||
        strtol(exp, NULL, 10) < (long)time(NULL))
        return hl_fail(db, HL_ERR_VALIDATION, "invalid credentials");
    char a[256], b[256];
    hl_normalize_fa(username ? username : "", a, sizeof a);
    hl_normalize_fa(user, b, sizeof b);
    if (strcmp(a, b) != 0)
        return hl_fail(db, HL_ERR_VALIDATION, "invalid credentials");
    return HL_OK;
}
int hl_password_remove(hl_db *db, const char *username, const char *token) {
    if (grant_consume(db, username, "remove", token) != HL_OK)
        return HL_ERR_VALIDATION;
    UserRow u;
    if (find_user(db, username, &u) != HL_OK || !u.active ||
        !user_is_protected(&u))
        return hl_fail(db, HL_ERR_VALIDATION, "invalid credentials");
    if (hl_begin(db) != HL_OK) return HL_ERR;
    sqlite3_stmt *st = hl_prep(db,
        "UPDATE users SET password_hash='',password_salt='',"
        "recovery_hash='',recovery_salt='',protection='none' WHERE id=?1");
    if (!st) { hl_rollback(db); return HL_ERR; }
    sqlite3_bind_int64(st, 1, u.id);
    int rc = hl_step_done(db, st);
    if (rc == HL_OK) rc = hl_set_setting(db, "session.state", "logged_out");
    if (rc == HL_OK) rc = hl_set_setting(db, "session.user_id", "0");
    if (rc == HL_OK) rc = hl_audit(db, "حذف رمز عبور", 0, u.username);
    if (rc != HL_OK) { hl_rollback(db); return rc; }
    return hl_commit(db);
}
int hl_recovery_replace_granted(hl_db *db, const char *username,
                                const char *token, const hl_credential *cred) {
    if (!cred || !cred->recovery_verifier[0])
        return hl_fail(db, HL_ERR_VALIDATION, "credential required");
    if (grant_consume(db, username, "rotate", token) != HL_OK)
        return HL_ERR_VALIDATION;
    UserRow u;
    if (find_user(db, username, &u) != HL_OK || !u.active ||
        !user_is_protected(&u))
        return hl_fail(db, HL_ERR_VALIDATION, "invalid credentials");
    sqlite3_stmt *st = hl_prep(db,
        "UPDATE users SET recovery_hash=?1,recovery_salt=?2 WHERE id=?3");
    if (!st) return HL_ERR;
    sqlite3_bind_text(st, 1, cred->recovery_verifier, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 2, cred->recovery_salt, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(st, 3, u.id);
    int rc = hl_step_done(db, st);
    if (rc == HL_OK) hl_audit(db, "تولید کلید اضطراری جدید", 0, u.username);
    return rc;
}

/* --- workspace inspection / startup state --- */
static int table_exists(sqlite3 *sq, const char *name) {
    sqlite3_stmt *st = NULL;
    if (sqlite3_prepare_v2(sq,
            "SELECT COUNT(*) FROM sqlite_master WHERE type='table' AND name=?1",
            -1, &st, NULL) != SQLITE_OK)
        return 0;
    sqlite3_bind_text(st, 1, name, -1, SQLITE_TRANSIENT);
    int ok = sqlite3_step(st) == SQLITE_ROW && sqlite3_column_int64(st, 0) > 0;
    sqlite3_finalize(st);
    return ok;
}
static long long scalar_ll(sqlite3 *sq, const char *sql) {
    sqlite3_stmt *st = NULL;
    long long v = 0;
    if (sqlite3_prepare_v2(sq, sql, -1, &st, NULL) == SQLITE_OK) {
        if (sqlite3_step(st) == SQLITE_ROW) v = sqlite3_column_int64(st, 0);
        sqlite3_finalize(st);
    }
    return v;
}
static void setting_of(sqlite3 *sq, const char *key, char *out, size_t cap) {
    sqlite3_stmt *st = NULL;
    out[0] = 0;
    if (sqlite3_prepare_v2(sq, "SELECT value FROM settings WHERE key=?1",
                           -1, &st, NULL) != SQLITE_OK)
        return;
    sqlite3_bind_text(st, 1, key, -1, SQLITE_TRANSIENT);
    if (sqlite3_step(st) == SQLITE_ROW) {
        const unsigned char *t = sqlite3_column_text(st, 0);
        snprintf(out, cap, "%s", t ? (const char *)t : "");
    }
    sqlite3_finalize(st);
}
int hl_workspace_inspect(const char *path, hl_workspace_info *out) {
    if (!path || !out) return HL_ERR_VALIDATION;
    memset(out, 0, sizeof *out);
    out->state = HL_START_WELCOME;
    long long fsize = 0;
    if (hl_plat_file_size(path, &fsize) != 0 || fsize == 0)
        return HL_OK; /* no workspace */
    FILE *f = fopen(path, "rb");
    if (!f) {
        out->state = HL_START_ERROR;
        snprintf(out->detail, sizeof out->detail, "workspace inaccessible");
        return HL_OK;
    }
    char magic[16] = "";
    size_t got = fread(magic, 1, 15, f);
    fclose(f);
    if (got < 15 || memcmp(magic, "SQLite format 3", 15) != 0) {
        out->state = HL_START_ERROR;
        snprintf(out->detail, sizeof out->detail, "not a Helium workspace file");
        return HL_OK;
    }
    sqlite3 *sq = NULL;
    if (sqlite3_open_v2(path, &sq, SQLITE_OPEN_READONLY, NULL) != SQLITE_OK) {
        if (sq) sqlite3_close(sq);
        out->state = HL_START_ERROR;
        snprintf(out->detail, sizeof out->detail, "workspace cannot be opened");
        return HL_OK;
    }
    sqlite3_busy_timeout(sq, 2000);
    char integrity[64] = "";
    sqlite3_stmt *st = NULL;
    if (sqlite3_prepare_v2(sq, "PRAGMA integrity_check(1)", -1, &st, NULL) == SQLITE_OK) {
        if (sqlite3_step(st) == SQLITE_ROW) {
            const unsigned char *t = sqlite3_column_text(st, 0);
            snprintf(integrity, sizeof integrity, "%s", t ? (const char *)t : "");
        }
        sqlite3_finalize(st);
    }
    if (strcmp(integrity, "ok") != 0 ||
        !table_exists(sq, "businesses") || !table_exists(sq, "users") ||
        !table_exists(sq, "settings")) {
        sqlite3_close(sq);
        out->state = HL_START_ERROR;
        snprintf(out->detail, sizeof out->detail,
                 "workspace is corrupt or incompatible");
        return HL_OK;
    }
    out->configured = scalar_ll(sq, "SELECT COUNT(*) FROM businesses") > 0;
    if (!out->configured) { /* schema-only file: still first run */
        sqlite3_close(sq);
        out->state = HL_START_WELCOME;
        return HL_OK;
    }
    out->user_count = (int)scalar_ll(sq,
        "SELECT COUNT(*) FROM users WHERE active=1");
    out->protected_count = (int)scalar_ll(sq,
        "SELECT COUNT(*) FROM users WHERE active=1 AND LENGTH(password_hash)>0");
    setting_of(sq, "business_name", out->business_name,
               sizeof out->business_name);
    setting_of(sq, "auth.remember_user", out->username, sizeof out->username);
    if (!out->username[0])
        setting_of(sq, "session.username", out->username, sizeof out->username);
    if (!out->username[0])
        setting_of(sq, "owner_username", out->username, sizeof out->username);
    sqlite3_close(sq);
    out->state = out->protected_count > 0 ? HL_START_LOGIN : HL_START_DASHBOARD;
    return HL_OK;
}
int hl_startup_state(hl_db *db, hl_workspace_info *out) {
    if (!db || !out) return HL_ERR_VALIDATION;
    memset(out, 0, sizeof *out);
    if (!hl_is_configured(db)) {
        out->state = HL_START_WELCOME;
        return HL_OK;
    }
    out->configured = 1;
    out->user_count = (int)hl_scalar_i64(db,
        "SELECT COUNT(*) FROM users WHERE active=1", 0, NULL);
    out->protected_count = (int)hl_scalar_i64(db,
        "SELECT COUNT(*) FROM users WHERE active=1 AND LENGTH(password_hash)>0",
        0, NULL);
    hl_get_setting(db, "business_name", out->business_name,
                   sizeof out->business_name);
    hl_session sess;
    hl_session_get(db, &sess);
    snprintf(out->username, sizeof out->username, "%s", sess.username);
    if (!out->username[0])
        hl_get_setting(db, "auth.remember_user", out->username,
                       sizeof out->username);
    if (!out->username[0])
        hl_get_setting(db, "owner_username", out->username,
                       sizeof out->username);
    int protection = out->username[0] ? hl_user_protection(db, out->username) : -1;
    if (protection == 1 || (protection < 0 && out->protected_count > 0)) {
        /* Protected accounts are never auto-logged-in at startup. */
        out->state = HL_START_LOGIN;
    } else if (sess.state == HL_SESSION_ACTIVE && protection == 0) {
        out->state = HL_START_DASHBOARD;
    } else if (out->user_count <= 1) {
        out->state = HL_START_DASHBOARD;
    } else {
        out->state = HL_START_ACCOUNT_SELECT;
    }
    return HL_OK;
}

/* --- atomic workspace creation / restore-to-new --- */
/* Unlink path+suffix only when the full name fits; a truncated name
 * could unlink the wrong file, so overlong paths are skipped. */
static void unlink_suffix(const char *path, const char *suffix) {
    char buf[1200];
    size_t pl = strlen(path), sl = strlen(suffix);
    if (pl + sl >= sizeof buf) return;
    memcpy(buf, path, pl);
    memcpy(buf + pl, suffix, sl + 1);
    hl_plat_remove(buf);
}
static void unlink_db_files(const char *path) {
    hl_plat_remove(path);
    unlink_suffix(path, "-wal");
    unlink_suffix(path, "-shm");
    unlink_suffix(path, "-journal");
}
static int temp_sibling(const char *path, char *out, size_t cap) {
    unsigned char raw[8];
    char hex[17];
    if (random_bytes(raw, sizeof raw) != 0) return HL_ERR;
    to_hex(raw, sizeof raw, hex);
    snprintf(out, cap, "%s.tmp-%s", path, hex);
    return HL_OK;
}
int hl_create_workspace(const char *path, const hl_setup2 *setup) {
    if (!path || !setup || !setup->business_name || !setup->business_name[0] ||
        !setup->fiscal_start || !setup->fiscal_end ||
        strcmp(setup->fiscal_end, setup->fiscal_start) < 0 ||
        !setup->warehouse_name || !setup->warehouse_name[0] ||
        !setup->cash_account_name || !setup->cash_account_name[0] ||
        !setup->admin_username || !setup->admin_username[0])
        return HL_ERR_VALIDATION;
    if (setup->protected_account &&
        (!setup->credential || !setup->credential->password_verifier[0]))
        return HL_ERR_VALIDATION;
    hl_workspace_info info;
    hl_workspace_inspect(path, &info);
    if (info.state == HL_START_ERROR || info.configured)
        return HL_ERR_VALIDATION; /* never overwrite an existing workspace */
    hl_plat_ensure_parents(path);
    char tmp[1100];
    if (temp_sibling(path, tmp, sizeof tmp) != HL_OK) return HL_ERR;
    char err[256] = "";
    hl_db *db = hl_open(tmp, err, sizeof err);
    if (!db) { unlink_db_files(tmp); return HL_ERR; }
    hl_setup legacy = {
        .business_name = setup->business_name,
        .currency = setup->currency_display && setup->currency_display[0]
                        ? setup->currency_display : setup->currency,
        .fiscal_name = setup->fiscal_name && setup->fiscal_name[0]
                           ? setup->fiscal_name : setup->fiscal_start,
        .fiscal_start = setup->fiscal_start,
        .fiscal_end = setup->fiscal_end,
        .warehouse_name = setup->warehouse_name,
        .cash_account_name = setup->cash_account_name,
        .bank_account_name = "",
        .owner_username = setup->admin_username,
    };
    int rc = hl_setup_business(db, &legacy);
    if (rc == HL_OK && setup->admin_display_name) {
        sqlite3_stmt *st = hl_prep(db,
            "UPDATE users SET display_name=?1 WHERE username=?2");
        if (st) {
            sqlite3_bind_text(st, 1, setup->admin_display_name, -1,
                              SQLITE_TRANSIENT);
            sqlite3_bind_text(st, 2, setup->admin_username, -1,
                              SQLITE_TRANSIENT);
            rc = hl_step_done(db, st);
        } else rc = HL_ERR;
    }
    if (rc == HL_OK && setup->protected_account)
        rc = apply_credential(db, setup->admin_username, setup->credential, 0);
    if (rc == HL_OK) {
        struct { const char *k, *v; } kv[] = {
            {"business_owner", setup->owner_name},
            {"business_tax_id", setup->tax_id},
            {"business_phone", setup->phone},
            {"business_address", setup->address},
            {"currency_iso", setup->currency},
            {"currency_display", setup->currency_display},
            {"calendar", setup->calendar},
            {"backup.path", setup->backup_path},
            {"backup.auto", setup->backup_auto ? "1" : "0"},
            {"language", setup->language},
        };
        for (size_t i = 0; i < sizeof kv / sizeof kv[0] && rc == HL_OK; i++)
            if (kv[i].v) rc = hl_set_setting(db, kv[i].k, kv[i].v);
        if (rc == HL_OK && setup->theme) {
            int mode = !strcmp(setup->theme, "dark") ? 1 :
                       !strcmp(setup->theme, "system") ? 2 : 0;
            char mv[4];
            snprintf(mv, sizeof mv, "%d", mode);
            rc = hl_set_setting(db, "ui.theme_mode", mv);
        }
        if (rc == HL_OK)
            rc = hl_set_setting(db, "auth.remember_user", setup->admin_username);
    }
    if (rc == HL_OK && !hl_is_configured(db)) rc = HL_ERR;
    hl_close(db);
    if (rc != HL_OK) { unlink_db_files(tmp); return rc; }
    /* Publish: rename over an empty/unconfigured file only; a
     * configured workspace was refused above. */
    if (hl_plat_rename_replace(tmp, path) != 0) { unlink_db_files(tmp); return HL_ERR; }
    unlink_suffix(tmp, "-wal");
    unlink_suffix(tmp, "-shm");
    return HL_OK;
}
static int copy_file(const char *src, const char *dst) {
    FILE *in = fopen(src, "rb");
    if (!in) return HL_ERR;
    FILE *out = fopen(dst, "wb");
    if (!out) { fclose(in); return HL_ERR; }
    char buf[16384];
    size_t n;
    int rc = HL_OK;
    while ((n = fread(buf, 1, sizeof buf, in)) > 0)
        if (fwrite(buf, 1, n, out) != n) { rc = HL_ERR; break; }
    if (ferror(in)) rc = HL_ERR;
    fclose(in);
    if (fclose(out) != 0) rc = HL_ERR;
    return rc;
}
int hl_restore_inspect(const char *src_path, hl_workspace_info *out) {
    if (!src_path || !out) return HL_ERR_VALIDATION;
    long long fsize = 0;
    if (hl_plat_file_size(src_path, &fsize) != 0 || fsize == 0) {
        memset(out, 0, sizeof *out);
        out->state = HL_START_ERROR;
        snprintf(out->detail, sizeof out->detail, "backup file not found");
        return HL_OK;
    }
    /* Inspect a temporary copy; the source is never mutated. */
    const char *tmpdir = hl_plat_temp_dir();
    char tmp[1100];
    unsigned char raw[8];
    char hex[17];
    if (random_bytes(raw, sizeof raw) != 0) return HL_ERR;
    to_hex(raw, sizeof raw, hex);
    snprintf(tmp, sizeof tmp, "%s/helium-restore-inspect-%s.db",
             tmpdir, hex);
    if (copy_file(src_path, tmp) != HL_OK) {
        memset(out, 0, sizeof *out);
        out->state = HL_START_ERROR;
        snprintf(out->detail, sizeof out->detail, "backup cannot be read");
        return HL_OK;
    }
    int rc = hl_workspace_inspect(tmp, out);
    unlink_db_files(tmp);
    if (rc == HL_OK && !out->configured) {
        out->state = HL_START_ERROR;
        snprintf(out->detail, sizeof out->detail,
                 "backup has no configured workspace");
    }
    return rc;
}
int hl_restore_to_new(const char *src_path, const char *dest_path,
                      hl_workspace_info *out) {
    if (!src_path || !dest_path) return HL_ERR_VALIDATION;
    hl_workspace_info info;
    if (hl_restore_inspect(src_path, &info) != HL_OK ||
        info.state == HL_START_ERROR || !info.configured)
        return HL_ERR_VALIDATION;
    long long fsize = 0;
    if (hl_plat_file_size(dest_path, &fsize) == 0 && fsize > 0)
        return HL_ERR_VALIDATION; /* import to a new workspace only */
    hl_plat_ensure_parents(dest_path);
    char tmp[1100];
    if (temp_sibling(dest_path, tmp, sizeof tmp) != HL_OK) return HL_ERR;
    sqlite3 *src = NULL, *dst = NULL;
    int rc = HL_ERR;
    if (sqlite3_open_v2(src_path, &src, SQLITE_OPEN_READONLY, NULL) == SQLITE_OK &&
        sqlite3_open(tmp, &dst) == SQLITE_OK) {
        sqlite3_backup *bk = sqlite3_backup_init(dst, "main", src, "main");
        int brc = bk ? sqlite3_backup_step(bk, -1) : SQLITE_ERROR;
        if (bk) sqlite3_backup_finish(bk);
        if (brc == SQLITE_DONE) rc = HL_OK;
    }
    if (dst) sqlite3_close(dst);
    if (src) sqlite3_close(src);
    if (rc != HL_OK) { unlink_db_files(tmp); return rc; }
    if (hl_plat_publish_no_replace(tmp, dest_path) != 0) {
        /* atomic, refuses overwrite */
        unlink_db_files(tmp);
        return HL_ERR_VALIDATION;
    }
    unlink_db_files(tmp);
    /* Route by restored protection; credentials are preserved. */
    char err[256] = "";
    hl_db *db = hl_open(dest_path, err, sizeof err);
    if (!db) return HL_ERR;
    hl_workspace_info restored;
    hl_startup_state(db, &restored);
    if (restored.state == HL_START_LOGIN) {
        hl_set_setting(db, "session.state", "logged_out");
        hl_set_setting(db, "session.user_id", "0");
    } else if (restored.username[0]) {
        hl_session_start(db, restored.username);
    }
    hl_audit(db, "بازیابی نسخه پشتیبان", 0, src_path);
    hl_close(db);
    if (out) hl_workspace_inspect(dest_path, out);
    return HL_OK;
}
