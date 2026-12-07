/* Licensing client + read-only enforcement.
 *
 * Entitlement state lives in an AES-256-GCM encrypted file beside the
 * workspace (<db>.license) with a per-install secret in <db>.license.key
 * (0600). Server entitlements are Ed25519-signed tokens verified
 * against a pinned server public key. Trial code "Helium" grants
 * 14 days once and works offline; paid codes activate online against
 * the Go backend (server/license). Honest limit: local licensing is
 * not tamper-proof against reverse engineering or deleting both
 * files; signature + encryption + anti-clock-rollback are mitigations.
 * No accounting/financial/customer/product data or passwords are ever
 * sent; business info goes only with explicit consent. */
#include "internal.h"
#include "platform.h"
#include <ctype.h>
#include <time.h>
#include <sys/stat.h>
#if defined(_WIN32)
#include <windows.h>
#elif defined(__APPLE__)
#include <sys/sysctl.h>
#include <unistd.h>
#else
#include <unistd.h>
#endif
#if defined(_WIN32)
#define strtok_r strtok_s
#define strdup _strdup
#endif
#ifdef HELIUM_HAVE_OPENSSL
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <openssl/sha.h>
#include <openssl/ssl.h>
#include <openssl/err.h>
#include <openssl/x509v3.h>
#if defined(_WIN32)
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET hl_sock;
#define HL_SOCK_INVALID INVALID_SOCKET
#else
#include <sys/socket.h>
#include <netdb.h>
#include <unistd.h>
typedef int hl_sock;
#define HL_SOCK_INVALID (-1)
#endif
#endif

#define LIC_FILE_SUFFIX ".license"
#define LIC_MAX_FILE (256 * 1024)
#define LIC_MAX_RESP (256 * 1024)
#define LIC_TRIAL_SECONDS (14LL * 86400LL)
#define LIC_PROVISIONAL_SECONDS (72LL * 3600LL)

typedef struct {
    char endpoint[512];
    char device_id[96];
    char fingerprint[96];
    int share;
    char kind[16], plan[64], license_id[96];
    char affiliate_code[64];
    int64_t issued, expires, last_seen;
    int revoked, trial_used;
    char token[2048];
    char pubkey[128]; /* base64 raw Ed25519 */
    hl_server_notification notes[64];
    int nnotes;
    int loaded;   /* file existed and decrypted */
    int tampered;
} LicState;

static int lic_fail(hl_db *db, const char *msg) {
    return hl_fail(db, HL_ERR_LICENSE, msg);
}
static int is_memory_db(hl_db *db) {
    return !db || !db->path[0] || !strcmp(db->path, ":memory:");
}
static void lic_paths(hl_db *db, char *file, size_t fcap,
                      char *key, size_t kcap) {
    const char *env = getenv("HELIUM_LICENSE_FILE");
    if (env && *env) snprintf(file, fcap, "%s", env);
    else snprintf(file, fcap, "%s%s", db ? db->path : "helium.db",
                  LIC_FILE_SUFFIX);
    snprintf(key, kcap, "%s.key", file);
}
static void state_defaults(LicState *st) {
    memset(st, 0, sizeof *st);
    snprintf(st->endpoint, sizeof st->endpoint, "%s",
             HL_LICENSE_DEFAULT_ENDPOINT);
}
static char *read_file_cap(const char *path, size_t cap, size_t *len) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n < 0 || (size_t)n > cap) { fclose(f); return NULL; }
    char *buf = malloc((size_t)n + 1);
    if (!buf) { fclose(f); return NULL; }
    if (n && fread(buf, 1, (size_t)n, f) != (size_t)n) {
        free(buf); fclose(f); return NULL;
    }
    buf[n] = 0;
    fclose(f);
    if (len) *len = (size_t)n;
    return buf;
}
static int write_file_private(const char *path, const char *data) {
    char tmp[1200];
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = fopen(tmp, "wb");
    if (!f) return -1;
    size_t n = strlen(data);
    int ok = fwrite(data, 1, n, f) == n && fflush(f) == 0;
    fclose(f);
    if (!ok) { remove(tmp); return -1; }
    hl_plat_chmod_private(tmp);
    if (hl_plat_rename_replace(tmp, path) != 0) { remove(tmp); return -1; }
    hl_plat_chmod_private(path);
    return 0;
}
static void hex_encode(const char *in, char *out, size_t cap) {
    static const char *H = "0123456789abcdef";
    size_t o = 0;
    for (const unsigned char *p = (const unsigned char *)in; *p; p++) {
        if (o + 3 > cap) break;
        out[o++] = H[*p >> 4]; out[o++] = H[*p & 15];
    }
    out[o] = 0;
}
static int hex_val(int c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
static void hex_decode(const char *in, char *out, size_t cap) {
    size_t o = 0;
    while (in[0] && in[1] && o + 1 < cap) {
        int a = hex_val((unsigned char)in[0]);
        int b = hex_val((unsigned char)in[1]);
        if (a < 0 || b < 0) break;
        out[o++] = (char)((a << 4) | b);
        in += 2;
    }
    out[o] = 0;
}

#ifdef HELIUM_HAVE_OPENSSL
int hl_license_available(void) { return 1; }
static int b64_encode(const unsigned char *in, size_t n, char *out,
                      size_t cap) {
    if (cap < ((n + 2) / 3) * 4 + 1) return -1;
    int r = EVP_EncodeBlock((unsigned char *)out, in, (int)n);
    return r < 0 ? -1 : 0;
}
static int b64_decode(const char *in, unsigned char *out, size_t cap,
                      size_t *out_len) {
    size_t n = strlen(in);
    if (n % 4) return -1;
    if (cap < n / 4 * 3 + 3) return -1;
    int r = EVP_DecodeBlock(out, (const unsigned char *)in, (int)n);
    if (r < 0) return -1;
    size_t pad = 0;
    if (n >= 1 && in[n - 1] == '=') pad++;
    if (n >= 2 && in[n - 2] == '=') pad++;
    *out_len = (size_t)r - pad;
    return 0;
}
static int b64url_decode(const char *in, unsigned char *out, size_t cap,
                         size_t *out_len) {
    char tmp[4096];
    size_t n = strlen(in);
    if (n >= sizeof tmp - 4) return -1;
    for (size_t i = 0; i < n; i++)
        tmp[i] = in[i] == '-' ? '+' : in[i] == '_' ? '/' : in[i];
    size_t o = n;
    while (o % 4) tmp[o++] = '=';
    tmp[o] = 0;
    return b64_decode(tmp, out, cap, out_len);
}
static void random_hex(char *out, size_t cap, int bytes) {
    unsigned char buf[32];
    if (bytes > 32) bytes = 32;
    if (RAND_bytes(buf, bytes) != 1) {
        /* CSPRNG failure: mix time/pid (device id only, not a secret). */
        srand((unsigned)(time(NULL) ^ (int)(size_t)out));
        for (int i = 0; i < bytes; i++) buf[i] = (unsigned char)rand();
    }
    static const char *H = "0123456789abcdef";
    size_t o = 0;
    for (int i = 0; i < bytes && o + 3 <= cap; i++) {
        out[o++] = H[buf[i] >> 4]; out[o++] = H[buf[i] & 15];
    }
    out[o] = 0;
}
/* Load or create the per-install secret. Returns -1 when the license
 * file exists but its key is gone/corrupt (tamper). */
static int load_secret(const char *key_path, int create,
                       unsigned char secret[32]) {
    size_t len = 0;
    char *txt = read_file_cap(key_path, 4096, &len);
    if (txt) {
        char hex[129] = "";
        sscanf(txt, "%128s", hex);
        free(txt);
        if (strlen(hex) != 64) return -1;
        for (int i = 0; i < 32; i++) {
            int a = hex_val((unsigned char)hex[2 * i]);
            int b = hex_val((unsigned char)hex[2 * i + 1]);
            if (a < 0 || b < 0) return -1;
            secret[i] = (unsigned char)((a << 4) | b);
        }
        return 0;
    }
    if (!create) return -1;
    if (RAND_bytes(secret, 32) != 1) return -1;
    char hex[80];
    static const char *H = "0123456789abcdef";
    for (int i = 0; i < 32; i++) {
        hex[2 * i] = H[secret[i] >> 4];
        hex[2 * i + 1] = H[secret[i] & 15];
    }
    hex[64] = '\n'; hex[65] = 0;
    return write_file_private(key_path, hex);
}
static int derive_key(const unsigned char secret[32],
                      const unsigned char *salt, size_t salt_len,
                      unsigned char key[32]) {
    /* App material binds the file to Helium; the real secret is the
     * per-install key file. */
    static const char *app = "helium-license-v1";
    unsigned char material[32 + 32];
    memcpy(material, secret, 32);
    SHA256((const unsigned char *)app, strlen(app), material + 32);
    int ok = PKCS5_PBKDF2_HMAC((const char *)material, sizeof material,
                               salt, (int)salt_len, 60000,
                               EVP_sha256(), 32, key);
    OPENSSL_cleanse(material, sizeof material);
    return ok == 1 ? 0 : -1;
}
static char *state_serialize(const LicState *st) {
    size_t cap = 65536;
    char *buf = malloc(cap);
    if (!buf) return NULL;
    char hex[4200];
    size_t o = 0;
#define ADD(...) do { int w = snprintf(buf + o, cap - o, __VA_ARGS__); \
    if (w < 0 || (size_t)w >= cap - o) { free(buf); return NULL; } \
    o += (size_t)w; } while (0)
    ADD("v=1\n");
    hex_encode(st->endpoint, hex, sizeof hex); ADD("endpoint=%s\n", hex);
    ADD("device_id=%s\n", st->device_id);
    ADD("fingerprint=%s\n", st->fingerprint);
    ADD("share=%d\n", st->share ? 1 : 0);
    ADD("kind=%s\n", st->kind);
    hex_encode(st->plan, hex, sizeof hex); ADD("plan=%s\n", hex);
    ADD("license_id=%s\n", st->license_id);
    hex_encode(st->affiliate_code, hex, sizeof hex);
    ADD("affiliate_code=%s\n", hex);
    ADD("issued=%lld\n", (long long)st->issued);
    ADD("expires=%lld\n", (long long)st->expires);
    ADD("last_seen=%lld\n", (long long)st->last_seen);
    ADD("revoked=%d\n", st->revoked ? 1 : 0);
    ADD("trial_used=%d\n", st->trial_used ? 1 : 0);
    hex_encode(st->token, hex, sizeof hex); ADD("token=%s\n", hex);
    ADD("pubkey=%s\n", st->pubkey);
    for (int i = 0; i < st->nnotes; i++) {
        const hl_server_notification *n = &st->notes[i];
        char th[512], bh[1700], uh[1100];
        hex_encode(n->title, th, sizeof th);
        hex_encode(n->body, bh, sizeof bh);
        hex_encode(n->url, uh, sizeof uh);
        ADD("notif=%s\t%d\t%lld\t%s\t%s\t%s\n", n->id, n->read ? 1 : 0,
            (long long)n->created_at, th, bh, uh);
    }
#undef ADD
    return buf;
}
static void state_parse(char *txt, LicState *st) {
    char *save = NULL;
    for (char *line = strtok_r(txt, "\n", &save); line;
         line = strtok_r(NULL, "\n", &save)) {
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        const char *v = eq + 1;
        if (!strcmp(line, "endpoint"))
            hex_decode(v, st->endpoint, sizeof st->endpoint);
        else if (!strcmp(line, "device_id"))
            snprintf(st->device_id, sizeof st->device_id, "%s", v);
        else if (!strcmp(line, "fingerprint"))
            snprintf(st->fingerprint, sizeof st->fingerprint, "%s", v);
        else if (!strcmp(line, "share")) st->share = atoi(v) != 0;
        else if (!strcmp(line, "kind"))
            snprintf(st->kind, sizeof st->kind, "%s", v);
        else if (!strcmp(line, "plan"))
            hex_decode(v, st->plan, sizeof st->plan);
        else if (!strcmp(line, "license_id"))
            snprintf(st->license_id, sizeof st->license_id, "%s", v);
        else if (!strcmp(line, "affiliate_code"))
            hex_decode(v, st->affiliate_code, sizeof st->affiliate_code);
        else if (!strcmp(line, "issued")) st->issued = atoll(v);
        else if (!strcmp(line, "expires")) st->expires = atoll(v);
        else if (!strcmp(line, "last_seen")) st->last_seen = atoll(v);
        else if (!strcmp(line, "revoked")) st->revoked = atoi(v) != 0;
        else if (!strcmp(line, "trial_used"))
            st->trial_used = atoi(v) != 0;
        else if (!strcmp(line, "token"))
            hex_decode(v, st->token, sizeof st->token);
        else if (!strcmp(line, "pubkey"))
            snprintf(st->pubkey, sizeof st->pubkey, "%s", v);
        else if (!strcmp(line, "notif") && st->nnotes < 64) {
            hl_server_notification *n = &st->notes[st->nnotes];
            char *f[6] = {0};
            int nf = 0;
            char *cur = (char *)v;
            while (nf < 6) {
                f[nf++] = cur;
                char *tab = strchr(cur, '\t');
                if (!tab) break;
                *tab = 0;
                cur = tab + 1;
            }
            if (nf >= 5) {
                memset(n, 0, sizeof *n);
                snprintf(n->id, sizeof n->id, "%s", f[0]);
                n->read = atoi(f[1]) != 0;
                n->created_at = atoll(f[2]);
                hex_decode(f[3], n->title, sizeof n->title);
                hex_decode(f[4], n->body, sizeof n->body);
                if (nf > 5) hex_decode(f[5], n->url, sizeof n->url);
                st->nnotes++;
            }
        }
    }
}
static int state_save(hl_db *db, LicState *st) {
    char file[1200], key_path[1200];
    lic_paths(db, file, sizeof file, key_path, sizeof key_path);
    unsigned char secret[32];
    if (load_secret(key_path, 1, secret) != 0) return -1;
    char *plain = state_serialize(st);
    if (!plain) return -1;
    unsigned char salt[16], nonce[12], key[32];
    RAND_bytes(salt, sizeof salt);
    RAND_bytes(nonce, sizeof nonce);
    int rc = -1;
    unsigned char *cipher = NULL;
    char *out = NULL;
    if (derive_key(secret, salt, sizeof salt, key) != 0) goto done;
    {
        size_t plen = strlen(plain);
        cipher = malloc(plen + 16);
        if (!cipher) goto done;
        EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
        int len = 0, ok = 0;
        if (ctx &&
            EVP_EncryptInit_ex(ctx, EVP_aes_256_gcm(), NULL, NULL, NULL) == 1 &&
            EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, 12, NULL) == 1 &&
            EVP_EncryptInit_ex(ctx, NULL, NULL, key, nonce) == 1 &&
            EVP_EncryptUpdate(ctx, cipher, &len,
                              (const unsigned char *)plain, (int)plen) == 1) {
            int len2 = 0;
            if (EVP_EncryptFinal_ex(ctx, cipher + len, &len2) == 1 &&
                EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_GET_TAG, 16,
                                    cipher + plen) == 1)
                ok = 1;
        }
        if (ctx) EVP_CIPHER_CTX_free(ctx);
        if (!ok) goto done;
        char salt_b64[64], nonce_b64[64];
        size_t data_cap = ((plen + 16 + 2) / 3) * 4 + 256;
        out = malloc(data_cap);
        if (!out) goto done;
        b64_encode(salt, sizeof salt, salt_b64, sizeof salt_b64);
        b64_encode(nonce, sizeof nonce, nonce_b64, sizeof nonce_b64);
        int o = snprintf(out, data_cap,
                         "HELIUM-LICENSE-1\nsalt=%s\nnonce=%s\ndata=",
                         salt_b64, nonce_b64);
        if (b64_encode(cipher, plen + 16, out + o, data_cap - (size_t)o) != 0)
            goto done;
        strcat(out, "\n");
        rc = write_file_private(file, out);
        if (rc == 0) { st->loaded = 1; st->tampered = 0; }
    }
done:
    OPENSSL_cleanse(secret, sizeof secret);
    OPENSSL_cleanse(key, sizeof key);
    free(plain); free(cipher); free(out);
    if (rc == 0) hl_license_cache_clear(db);
    return rc;
}
static void state_load(hl_db *db, LicState *st) {
    state_defaults(st);
    char file[1200], key_path[1200];
    lic_paths(db, file, sizeof file, key_path, sizeof key_path);
    size_t len = 0;
    char *txt = read_file_cap(file, LIC_MAX_FILE, &len);
    if (!txt) return; /* no entitlement yet */
    st->tampered = 1;
    unsigned char secret[32];
    if (load_secret(key_path, 0, secret) != 0) { free(txt); return; }
    char salt_b64[128] = "", nonce_b64[128] = "";
    char *data_b64 = NULL;
    char *save = NULL;
    int magic = 0;
    for (char *line = strtok_r(txt, "\n", &save); line;
         line = strtok_r(NULL, "\n", &save)) {
        if (!strcmp(line, "HELIUM-LICENSE-1")) magic = 1;
        else if (!strncmp(line, "salt=", 5))
            snprintf(salt_b64, sizeof salt_b64, "%s", line + 5);
        else if (!strncmp(line, "nonce=", 6))
            snprintf(nonce_b64, sizeof nonce_b64, "%s", line + 6);
        else if (!strncmp(line, "data=", 5)) data_b64 = line + 5;
        else if (line[0]) magic = 0; /* unknown content: tampered */
    }
    unsigned char salt[32], nonce[32], key[32];
    size_t salt_len = 0, nonce_len = 0, cipher_len = 0;
    unsigned char *cipher = malloc(LIC_MAX_FILE);
    char *plain = malloc(LIC_MAX_FILE);
    if (magic && data_b64 && cipher && plain &&
        b64_decode(salt_b64, salt, sizeof salt, &salt_len) == 0 &&
        b64_decode(nonce_b64, nonce, sizeof nonce, &nonce_len) == 0 &&
        nonce_len == 12 &&
        b64_decode(data_b64, cipher, LIC_MAX_FILE, &cipher_len) == 0 &&
        cipher_len > 16 &&
        derive_key(secret, salt, salt_len, key) == 0) {
        size_t plen = cipher_len - 16;
        EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
        int len = 0, ok = 0;
        if (ctx &&
            EVP_DecryptInit_ex(ctx, EVP_aes_256_gcm(), NULL, NULL, NULL) == 1 &&
            EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, 12, NULL) == 1 &&
            EVP_DecryptInit_ex(ctx, NULL, NULL, key, nonce) == 1 &&
            EVP_DecryptUpdate(ctx, (unsigned char *)plain, &len,
                              cipher, (int)plen) == 1 &&
            EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_TAG, 16,
                                cipher + plen) == 1) {
            int len2 = 0;
            ok = EVP_DecryptFinal_ex(ctx, (unsigned char *)plain + len,
                                     &len2) == 1;
        }
        if (ctx) EVP_CIPHER_CTX_free(ctx);
        if (ok) {
            plain[plen] = 0;
            state_parse(plain, st);
            st->loaded = 1;
            st->tampered = 0;
        }
    }
    OPENSSL_cleanse(secret, sizeof secret);
    OPENSSL_cleanse(key, sizeof key);
    free(cipher); free(plain); free(txt);
}
#else
int hl_license_available(void) { return 0; }
static void state_load(hl_db *db, LicState *st) {
    (void)db; state_defaults(st); st->tampered = 0;
}
static int state_save(hl_db *db, LicState *st) {
    (void)db; (void)st; return -1;
}
#endif /* HELIUM_HAVE_OPENSSL */

void hl_license_cache_clear(hl_db *db) {
    if (db) db->lic_cached = 0;
}
static int64_t effective_now(const LicState *st) {
    int64_t now = (int64_t)time(NULL);
    /* Anti-clock-rollback: never let effective time go backwards. */
    return st->last_seen > now ? st->last_seen : now;
}
static void status_from_state(const LicState *st, hl_license_status *out) {
    memset(out, 0, sizeof *out);
    snprintf(out->endpoint, sizeof out->endpoint, "%s", st->endpoint);
    snprintf(out->device_id, sizeof out->device_id, "%s", st->device_id);
    snprintf(out->business_fingerprint, sizeof out->business_fingerprint,
             "%s", st->fingerprint);
    snprintf(out->plan, sizeof out->plan, "%s", st->plan);
    snprintf(out->kind, sizeof out->kind, "%s", st->kind);
    snprintf(out->license_id, sizeof out->license_id, "%s", st->license_id);
    snprintf(out->affiliate_code, sizeof out->affiliate_code, "%s",
             st->affiliate_code);
    out->issued_at = st->issued;
    out->expires_at = st->expires;
    out->share_business = st->share;
    if (!hl_license_available()) {
        out->state = HL_LIC_UNAVAILABLE;
        snprintf(out->detail, sizeof out->detail,
                 "licensing not built: OpenSSL not found");
        return;
    }
    if (st->tampered) {
        out->state = HL_LIC_TAMPERED;
        snprintf(out->detail, sizeof out->detail,
                 "license file is damaged or tampered; reactivate");
        return;
    }
    if (!st->loaded || !st->kind[0] || st->expires <= 0) {
        out->state = HL_LIC_NONE;
        snprintf(out->detail, sizeof out->detail,
                 "no trial or license activated");
        return;
    }
    int64_t now = effective_now(st);
    if (st->revoked) {
        out->state = HL_LIC_REVOKED;
        snprintf(out->detail, sizeof out->detail, "license revoked");
        return;
    }
    if (now >= st->expires) {
        out->state = HL_LIC_EXPIRED;
        snprintf(out->detail, sizeof out->detail,
                 "trial/license expired; buy Helium to restore writing");
        return;
    }
    out->can_write = 1;
    out->days_left = (int)((st->expires - now + 86399) / 86400);
    out->state = !strcmp(st->kind, "trial") ? HL_LIC_TRIAL
                 : !strcmp(st->kind, "provisional") ? HL_LIC_PROVISIONAL
                                                    : HL_LIC_PAID;
    snprintf(out->detail, sizeof out->detail, "%s",
             out->state == HL_LIC_TRIAL ? "trial active"
             : out->state == HL_LIC_PROVISIONAL
                 ? "provisional grace: connect to claim the 14-day trial"
                 : "license active");
}
static int status_cached(hl_db *db, hl_license_status *out) {
    if (db->remote) return hl_net_license_status(db, out);
    if (is_memory_db(db)) {
        memset(out, 0, sizeof *out);
        out->state = HL_LIC_PAID;
        out->can_write = 1;
        out->days_left = 36500;
        snprintf(out->endpoint, sizeof out->endpoint, "%s",
                 HL_LICENSE_DEFAULT_ENDPOINT);
        snprintf(out->detail, sizeof out->detail,
                 "in-memory workspace (not a licensed installation)");
        return HL_OK;
    }
    char file[1200], key_path[1200];
    lic_paths(db, file, sizeof file, key_path, sizeof key_path);
    struct stat sb;
    int64_t mtime = 0, size = -1;
    unsigned char hash[32] = {0};
    if (stat(file, &sb) == 0) {
        mtime = (int64_t)sb.st_mtime;
        size = (int64_t)sb.st_size;
#ifdef HELIUM_HAVE_OPENSSL
        /* Hash key: mtime granularity is 1s, activation+renewal can
         * land in the same second at the same file size. */
        size_t flen = 0;
        char *fdata = read_file_cap(file, LIC_MAX_FILE, &flen);
        if (fdata) {
            SHA256((const unsigned char *)fdata, flen, hash);
            free(fdata);
        }
#endif
    }
    if (db->lic_cached && db->lic_mtime == mtime && db->lic_size == size &&
        !memcmp(db->lic_hash, hash, sizeof hash)) {
        *out = db->lic_status;
        /* Recompute expiry against the clock without decrypting. */
        if (out->can_write && out->expires_at > 0 &&
            (int64_t)time(NULL) >= out->expires_at) {
            out->can_write = 0;
            out->days_left = 0;
            out->state = HL_LIC_EXPIRED;
        } else if (out->can_write && out->expires_at > 0) {
            int64_t left = out->expires_at - (int64_t)time(NULL);
            out->days_left = (int)((left + 86399) / 86400);
        }
        return HL_OK;
    }
    LicState st;
    state_load(db, &st);
    status_from_state(&st, out);
    db->lic_status = *out;
    db->lic_mtime = mtime;
    db->lic_size = size;
    memcpy(db->lic_hash, hash, sizeof hash);
    db->lic_cached = 1;
    return HL_OK;
}
int hl_license_status_get(hl_db *db, hl_license_status *out) {
    if (!db || !out) return HL_ERR_VALIDATION;
    return status_cached(db, out);
}
int hl_license_can_write_db(hl_db *db) {
    if (!db) return 0;
    hl_license_status st;
    if (status_cached(db, &st) != HL_OK) return 0;
    return st.can_write;
}
int hl_license_guard(hl_db *db) {
    if (!db || db->remote) return 0; /* host enforces for RPC */
    if (hl_license_can_write_db(db)) return 0;
    return lic_fail(db, "license expired or not activated: "
                        "read-only mode; buy Helium and activate a "
                        "license to restore writing");
}

/* ---------- bounded JSON helpers ---------- */
static void json_escape(const char *in, char *out, size_t cap) {
    size_t o = 0;
    for (const unsigned char *p = (const unsigned char *)(in ? in : "");
         *p && o + 7 < cap; p++) {
        if (*p == '"' || *p == '\\') { out[o++] = '\\'; out[o++] = *p; }
        else if (*p == '\n') { out[o++] = '\\'; out[o++] = 'n'; }
        else if (*p == '\r') { out[o++] = '\\'; out[o++] = 'r'; }
        else if (*p == '\t') { out[o++] = '\\'; out[o++] = 't'; }
        else if (*p < 0x20) o += (size_t)snprintf(out + o, cap - o,
                                                  "\\u%04x", *p);
        else out[o++] = *p;
    }
    out[o] = 0;
}
static const char *json_find(const char *json, const char *key) {
    char pat[96];
    snprintf(pat, sizeof pat, "\"%s\"", key);
    const char *p = json;
    while ((p = strstr(p, pat)) != NULL) {
        const char *q = p + strlen(pat);
        while (*q == ' ' || *q == '\t' || *q == '\n' || *q == '\r') q++;
        if (*q == ':') return q + 1;
        p += strlen(pat);
    }
    return NULL;
}
static void utf8_encode(char *out, size_t cap, size_t *o, unsigned cp) {
    if (cp < 0x80) { if (*o + 1 < cap) out[(*o)++] = (char)cp; }
    else if (cp < 0x800) {
        if (*o + 2 < cap) {
            out[(*o)++] = (char)(0xC0 | (cp >> 6));
            out[(*o)++] = (char)(0x80 | (cp & 63));
        }
    } else if (cp < 0x10000) {
        if (*o + 3 < cap) {
            out[(*o)++] = (char)(0xE0 | (cp >> 12));
            out[(*o)++] = (char)(0x80 | ((cp >> 6) & 63));
            out[(*o)++] = (char)(0x80 | (cp & 63));
        }
    } else if (*o + 4 < cap) {
        out[(*o)++] = (char)(0xF0 | (cp >> 18));
        out[(*o)++] = (char)(0x80 | ((cp >> 12) & 63));
        out[(*o)++] = (char)(0x80 | ((cp >> 6) & 63));
        out[(*o)++] = (char)(0x80 | (cp & 63));
    }
}
static int json_string_at(const char *p, char *out, size_t cap) {
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    if (*p != '"') return -1;
    p++;
    size_t o = 0;
    while (*p && *p != '"') {
        if (*p == '\\' && p[1]) {
            p++;
            if (*p == 'n') { if (o + 1 < cap) out[o++] = '\n'; }
            else if (*p == 'r') { if (o + 1 < cap) out[o++] = '\r'; }
            else if (*p == 't') { if (o + 1 < cap) out[o++] = '\t'; }
            else if (*p == 'u') {
                unsigned cp = 0;
                int ok = 1;
                for (int i = 1; i <= 4; i++) {
                    int v = hex_val((unsigned char)p[i]);
                    if (v < 0) { ok = 0; break; }
                    cp = cp * 16 + (unsigned)v;
                }
                if (ok) {
                    p += 4;
                    if (cp >= 0xD800 && cp <= 0xDBFF && p[1] == '\\' &&
                        p[2] == 'u') {
                        unsigned lo = 0;
                        int ok2 = 1;
                        for (int i = 3; i <= 6; i++) {
                            int v = hex_val((unsigned char)p[i]);
                            if (v < 0) { ok2 = 0; break; }
                            lo = lo * 16 + (unsigned)v;
                        }
                        if (ok2 && lo >= 0xDC00 && lo <= 0xDFFF) {
                            cp = 0x10000 + ((cp - 0xD800) << 10) +
                                 (lo - 0xDC00);
                            p += 6;
                        }
                    }
                    utf8_encode(out, cap, &o, cp);
                }
            } else if (o + 1 < cap) out[o++] = *p;
            p++;
        } else {
            if (o + 1 < cap) out[o++] = *p;
            p++;
        }
    }
    out[o] = 0;
    return *p == '"' ? 0 : -1;
}
static int json_get_string(const char *json, const char *key,
                           char *out, size_t cap) {
    const char *p = json_find(json, key);
    if (!p) return -1;
    return json_string_at(p, out, cap);
}
static int json_get_i64(const char *json, const char *key, int64_t *out) {
    const char *p = json_find(json, key);
    if (!p) return -1;
    while (*p == ' ' || *p == '\t') p++;
    char *end = NULL;
    long long v = strtoll(p, &end, 10);
    if (end == p) return -1;
    *out = v;
    return 0;
}
static int json_get_bool(const char *json, const char *key) {
    const char *p = json_find(json, key);
    if (!p) return 0;
    while (*p == ' ' || *p == '\t') p++;
    return !strncmp(p, "true", 4);
}

/* ---------- endpoint + HTTP(S) client ---------- */
typedef struct {
    int https;
    char host[256];
    int port;
    char prefix[256];
} Endpoint;
static int endpoint_parse(const char *url, Endpoint *ep, char *err,
                          size_t cap) {
    memset(ep, 0, sizeof *ep);
    const char *p = NULL;
    if (url && !strncmp(url, "https://", 8)) { ep->https = 1; p = url + 8; }
    else if (url && !strncmp(url, "http://", 7)) p = url + 7;
    else {
        snprintf(err, cap, "endpoint must start with https:// "
                           "(http:// only for localhost)");
        return -1;
    }
    const char *slash = strchr(p, '/');
    char hostport[320];
    size_t hn = slash ? (size_t)(slash - p) : strlen(p);
    if (hn == 0 || hn >= sizeof hostport) {
        snprintf(err, cap, "invalid endpoint host");
        return -1;
    }
    memcpy(hostport, p, hn);
    hostport[hn] = 0;
    if (strchr(hostport, '@') || strchr(hostport, ' ') ||
        strchr(hostport, '?') || strchr(hostport, '#')) {
        snprintf(err, cap, "invalid endpoint");
        return -1;
    }
    ep->port = ep->https ? 443 : 80;
    if (hostport[0] == '[') { /* IPv6 literal */
        char *close = strchr(hostport, ']');
        if (!close) { snprintf(err, cap, "invalid endpoint host"); return -1; }
        *close = 0;
        snprintf(ep->host, sizeof ep->host, "%s", hostport + 1);
        if (close[1] == ':') ep->port = atoi(close + 2);
        else if (close[1]) { snprintf(err, cap, "invalid endpoint"); return -1; }
    } else {
        char *colon = strrchr(hostport, ':');
        if (colon) { *colon = 0; ep->port = atoi(colon + 1); }
        snprintf(ep->host, sizeof ep->host, "%.255s", hostport);
    }
    if (!ep->host[0] || ep->port <= 0 || ep->port > 65535) {
        snprintf(err, cap, "invalid endpoint host/port");
        return -1;
    }
    int local = !strcmp(ep->host, "localhost") ||
                !strcmp(ep->host, "127.0.0.1") ||
                !strcmp(ep->host, "::1");
    if (!ep->https && !local) {
        snprintf(err, cap, "custom endpoint must use HTTPS "
                           "(plain HTTP only for localhost)");
        return -1;
    }
    if (slash && slash[1]) {
        snprintf(ep->prefix, sizeof ep->prefix, "%s", slash);
        size_t n = strlen(ep->prefix);
        while (n && ep->prefix[n - 1] == '/') ep->prefix[--n] = 0;
        if (strchr(ep->prefix, '?') || strchr(ep->prefix, '#') ||
            strstr(ep->prefix, "..")) {
            snprintf(err, cap, "invalid endpoint path");
            return -1;
        }
    }
    return 0;
}
#ifdef HELIUM_HAVE_OPENSSL
static void sock_close(hl_sock s) {
#if defined(_WIN32)
    closesocket(s);
#else
    close(s);
#endif
}
static void sock_timeout(hl_sock s, int ms) {
#if defined(_WIN32)
    DWORD t = (DWORD)ms;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&t, sizeof t);
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char *)&t, sizeof t);
#else
    struct timeval tv;
    tv.tv_sec = ms / 1000;
    tv.tv_usec = (ms % 1000) * 1000;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
#endif
}
/* Returns 0 with malloc'd body, 1 transport error, 2 HTTP error
 * (body still returned when present). No redirects are followed. */
static int http_request(const Endpoint *ep, const char *method,
                        const char *path, const char *json_body,
                        char **body_out, int *status_out) {
    *body_out = NULL;
    *status_out = 0;
#if defined(_WIN32)
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return 1;
#endif
    char port_str[16];
    snprintf(port_str, sizeof port_str, "%d", ep->port);
    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof hints);
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_family = AF_UNSPEC;
    hl_sock sock = HL_SOCK_INVALID;
    if (getaddrinfo(ep->host, port_str, &hints, &res) != 0) return 1;
    for (struct addrinfo *ai = res; ai; ai = ai->ai_next) {
        sock = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (sock == HL_SOCK_INVALID) continue;
        sock_timeout(sock, 4000);
        if (connect(sock, ai->ai_addr, (int)ai->ai_addrlen) == 0) break;
        sock_close(sock);
        sock = HL_SOCK_INVALID;
    }
    freeaddrinfo(res);
    if (sock == HL_SOCK_INVALID) return 1;
    SSL_CTX *ctx = NULL;
    SSL *ssl = NULL;
    if (ep->https) {
        ctx = SSL_CTX_new(TLS_client_method());
        if (!ctx) { sock_close(sock); return 1; }
        SSL_CTX_set_min_proto_version(ctx, TLS1_2_VERSION);
        SSL_CTX_set_verify(ctx, SSL_VERIFY_PEER, NULL);
        if (SSL_CTX_set_default_verify_paths(ctx) != 1) {
            SSL_CTX_free(ctx); sock_close(sock); return 1;
        }
        ssl = SSL_new(ctx);
        if (!ssl) { SSL_CTX_free(ctx); sock_close(sock); return 1; }
        SSL_set_fd(ssl, (int)sock);
        SSL_set_tlsext_host_name(ssl, ep->host);
        SSL_set1_host(ssl, ep->host);
        if (SSL_connect(ssl) != 1 ||
            SSL_get_verify_result(ssl) != X509_V_OK) {
            SSL_free(ssl); SSL_CTX_free(ctx); sock_close(sock);
            return 1;
        }
    }
    char req[8192];
    size_t body_len = json_body ? strlen(json_body) : 0;
    int rn = snprintf(req, sizeof req,
        "%s %s%s HTTP/1.1\r\nHost: %s\r\nUser-Agent: Helium/0.1\r\n"
        "Accept: application/json\r\nConnection: close\r\n"
        "%sContent-Length: %zu\r\n\r\n%s",
        method, ep->prefix, path, ep->host,
        json_body ? "Content-Type: application/json\r\n" : "",
        body_len, json_body ? json_body : "");
    int rc = 1;
    char *resp = NULL;
    if (rn > 0 && (size_t)rn < sizeof req) {
        int sent = ssl ? SSL_write(ssl, req, rn)
                       : (int)send(sock, req, (size_t)rn, 0);
        if (sent == rn) {
            resp = malloc(LIC_MAX_RESP + 1);
            size_t used = 0;
            if (resp) {
                for (;;) {
                    if (used >= LIC_MAX_RESP) { used = 0; break; }
                    int r = ssl ? SSL_read(ssl, resp + used,
                                           (int)(LIC_MAX_RESP - used))
                                : (int)recv(sock, resp + used,
                                            LIC_MAX_RESP - used, 0);
                    if (r > 0) used += (size_t)r;
                    else break;
                }
                resp[used] = 0;
                if (used) rc = 0;
            }
        }
    }
    if (ssl) { SSL_shutdown(ssl); SSL_free(ssl); }
    if (ctx) SSL_CTX_free(ctx);
    sock_close(sock);
    if (rc != 0) { free(resp); return 1; }
    int status = 0;
    if (sscanf(resp, "HTTP/%*s %d", &status) != 1) { free(resp); return 1; }
    *status_out = status;
    char *split = strstr(resp, "\r\n\r\n");
    if (!split) { free(resp); return 1; }
    char *body = split + 4;
    /* Minimal chunked decoding (Go usually sends Content-Length). */
    if (strstr(resp, "chunked") && split > resp &&
        (size_t)(split - resp) < LIC_MAX_RESP) {
        char *decoded = malloc(LIC_MAX_RESP + 1);
        if (!decoded) { free(resp); return 1; }
        size_t o = 0;
        char *p = body;
        int bad = 0;
        while (1) {
            char *end = NULL;
            long chunk = strtol(p, &end, 16);
            if (end == p || chunk < 0) { bad = 1; break; }
            p = strstr(end, "\r\n");
            if (!p) { bad = 1; break; }
            p += 2;
            if (chunk == 0) break;
            if ((size_t)chunk > LIC_MAX_RESP - o ||
                strlen(p) < (size_t)chunk) { bad = 1; break; }
            memcpy(decoded + o, p, (size_t)chunk);
            o += (size_t)chunk;
            p += chunk + 2;
        }
        free(resp);
        if (bad) { free(decoded); return 1; }
        decoded[o] = 0;
        *body_out = decoded;
    } else {
        *body_out = strdup(body);
        free(resp);
        if (!*body_out) return 1;
    }
    return status >= 200 && status < 300 ? 0 : 2;
}
#else
static int http_request(const Endpoint *ep, const char *method,
                        const char *path, const char *json_body,
                        char **body_out, int *status_out) {
    (void)ep; (void)method; (void)path; (void)json_body;
    *body_out = NULL; *status_out = 0;
    return 1;
}
#endif

/* ---------- business identity (minimal, consent-gated) ---------- */
typedef struct {
    char name[128], owner[128], username[128], phone[64], tax[64];
    char address[256];
} BizInfo;
static void biz_gather(hl_db *db, BizInfo *b) {
    memset(b, 0, sizeof *b);
    if (!db || db->remote) return;
    hl_local_get_setting(db, "business_name", b->name, sizeof b->name);
    hl_local_get_setting(db, "business_owner", b->owner, sizeof b->owner);
    hl_local_get_setting(db, "owner_username", b->username,
                         sizeof b->username);
    hl_local_get_setting(db, "business_phone", b->phone, sizeof b->phone);
    hl_local_get_setting(db, "business_tax_id", b->tax, sizeof b->tax);
    hl_local_get_setting(db, "business_address", b->address,
                         sizeof b->address);
}
static void fingerprint_compute(const BizInfo *b, char *out, size_t cap) {
#ifdef HELIUM_HAVE_OPENSSL
    char material[1024];
    snprintf(material, sizeof material, "%s|%s|%s|%s", b->name, b->owner,
             b->username, b->tax);
    unsigned char digest[32];
    SHA256((const unsigned char *)material, strlen(material), digest);
    static const char *H = "0123456789abcdef";
    size_t o = 0;
    for (int i = 0; i < 32 && o + 3 <= cap; i++) {
        out[o++] = H[digest[i] >> 4];
        out[o++] = H[digest[i] & 15];
    }
    out[o] = 0;
#else
    (void)b;
    snprintf(out, cap, "unavailable");
#endif
}
static const char *os_name(void) {
#if defined(_WIN32)
    return "windows";
#elif defined(__APPLE__)
    return "macos";
#else
    return "linux";
#endif
}

static const char *os_name(void);
/* --- anti-cheat identity: hashed signals only, never raw values --- */
static void hash_hex(const char *domain, const char *type,
                     const char *value, char *out, size_t cap) {
#ifdef HELIUM_HAVE_OPENSSL
    char material[1024];
    snprintf(material, sizeof material, "%s|%s|%s", domain, type, value);
    unsigned char digest[32];
    SHA256((const unsigned char *)material, strlen(material), digest);
    static const char *H = "0123456789abcdef";
    size_t o = 0;
    for (int i = 0; i < 32 && o + 3 <= cap; i++) {
        out[o++] = H[digest[i] >> 4];
        out[o++] = H[digest[i] & 15];
    }
    out[o] = 0;
#else
    (void)domain; (void)type; (void)value;
    snprintf(out, cap, "unavailable");
#endif
}
static void normalize_signal(char *v) {
    size_t n = strlen(v);
    while (n && isspace((unsigned char)v[n - 1])) v[--n] = 0;
    size_t start = 0;
    while (v[start] && isspace((unsigned char)v[start])) start++;
    if (start) memmove(v, v + start, strlen(v + start) + 1);
    for (char *p = v; *p; p++)
        if (*p >= 'A' && *p <= 'Z') *p = (char)(*p - 'A' + 'a');
}
static int read_first_line(const char *path, char *out, size_t cap) {
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    if (!fgets(out, (int)cap, f)) { fclose(f); return -1; }
    fclose(f);
    out[strcspn(out, "\r\n")] = 0;
    return out[0] ? 0 : -1;
}
#define LIC_MAX_SIGNALS 8
typedef struct {
    char device_fingerprint[96];
    char signals[LIC_MAX_SIGNALS][96];
    int nsignals;
    char business_hashes[LIC_MAX_SIGNALS][96];
    int nbusiness;
} IdentityHashes;
static void add_signal(IdentityHashes *id, const char *type,
                       const char *raw) {
    if (!raw || !*raw || id->nsignals >= LIC_MAX_SIGNALS) return;
    char v[512];
    snprintf(v, sizeof v, "%s", raw);
    normalize_signal(v);
    if (!v[0] || !strcmp(v, "unknown") || !strcmp(v, "none") ||
        !strcmp(v, "to be filled by o.e.m."))
        return;
    hash_hex("helium-device-signal-v1", type, v,
             id->signals[id->nsignals], 96);
    id->nsignals++;
}
static void collect_device_signals(IdentityHashes *id) {
    char v[512] = "";
#if defined(_WIN32)
    {
        HKEY key;
        if (RegOpenKeyExA(HKEY_LOCAL_MACHINE,
                          "SOFTWARE\\Microsoft\\Cryptography", 0,
                          KEY_READ | KEY_WOW64_64KEY, &key) == ERROR_SUCCESS) {
            DWORD n = sizeof v;
            if (RegQueryValueExA(key, "MachineGuid", NULL, NULL,
                                 (LPBYTE)v, &n) == ERROR_SUCCESS)
                add_signal(id, "machine-guid", v);
            RegCloseKey(key);
        }
        const char *cn = getenv("COMPUTERNAME");
        if (cn) add_signal(id, "hostname", cn);
        const char *proc = getenv("PROCESSOR_IDENTIFIER");
        if (proc) add_signal(id, "cpu", proc);
    }
#else
    if (read_first_line("/etc/machine-id", v, sizeof v) == 0 ||
        read_first_line("/var/lib/dbus/machine-id", v, sizeof v) == 0)
        add_signal(id, "machine-id", v);
    if (gethostname(v, sizeof v) == 0) add_signal(id, "hostname", v);
    if (read_first_line("/sys/class/dmi/id/product_uuid", v,
                        sizeof v) == 0)
        add_signal(id, "product-uuid", v);
    if (read_first_line("/sys/class/dmi/id/board_serial", v,
                        sizeof v) == 0)
        add_signal(id, "board-serial", v);
    {
        FILE *f = fopen("/proc/cpuinfo", "rb");
        if (f) {
            char line[512];
            while (fgets(line, sizeof line, f)) {
                if (!strncmp(line, "model name", 10)) {
                    char *colon = strchr(line, ':');
                    if (colon) add_signal(id, "cpu", colon + 1);
                    break;
                }
            }
            fclose(f);
        }
    }
#if defined(__APPLE__)
    {
        size_t n = sizeof v;
        if (sysctlbyname("kern.uuid", v, &n, NULL, 0) == 0)
            add_signal(id, "kern-uuid", v);
        n = sizeof v;
        if (sysctlbyname("hw.model", v, &n, NULL, 0) == 0)
            add_signal(id, "hw-model", v);
    }
#endif
#endif
    char osarch[128];
    snprintf(osarch, sizeof osarch, "%s", os_name());
    add_signal(id, "os", osarch);
    char joined[1024] = "";
    for (int i = 0; i < id->nsignals; i++) {
        strncat(joined, id->signals[i], sizeof joined - strlen(joined) - 2);
        strncat(joined, "|", sizeof joined - strlen(joined) - 1);
    }
    hash_hex("helium-device-fingerprint-v1", "signals", joined,
             id->device_fingerprint, sizeof id->device_fingerprint);
}
static void add_business_hash(IdentityHashes *id, const char *type,
                              const char *raw, int digits_only) {
    if (!raw || !*raw || id->nbusiness >= LIC_MAX_SIGNALS) return;
    char v[640];
    size_t o = 0;
    for (const char *p = raw; *p && o + 1 < sizeof v; p++) {
        if (digits_only) {
            if (*p >= '0' && *p <= '9') v[o++] = *p;
        } else if (!isspace((unsigned char)*p) || (o && v[o - 1] != ' '))
            v[o++] = *p;
    }
    v[o] = 0;
    normalize_signal(v);
    if (strlen(v) < 3) return;
    hash_hex("helium-business-identity-v1", type, v,
             id->business_hashes[id->nbusiness], 96);
    id->nbusiness++;
}
static void identity_hashes(const BizInfo *b, IdentityHashes *id) {
    memset(id, 0, sizeof *id);
    collect_device_signals(id);
    add_business_hash(id, "tax", b->tax, 1);
    add_business_hash(id, "phone", b->phone, 1);
    char combo[512];
    snprintf(combo, sizeof combo, "%s|%s", b->name, b->owner);
    add_business_hash(id, "name-owner", combo, 0);
    snprintf(combo, sizeof combo, "%s|%s", b->name, b->username);
    add_business_hash(id, "name-username", combo, 0);
}
static void hash_array_json(char hashes[][96], int n, char *out,
                            size_t cap) {
    size_t o = 0;
    o += (size_t)snprintf(out + o, cap - o, "[");
    for (int i = 0; i < n; i++)
        o += (size_t)snprintf(out + o, cap - o, "%s\"%s\"",
                              i ? "," : "", hashes[i]);
    snprintf(out + o, cap - o, "]");
}
/* Machine-wide disclosed trial marker: survives normal uninstall of
 * app data, contains only an encrypted claim reference (device hash,
 * provisional expiry, claimed flag). Users/admins can remove it;
 * the server claim is the real anti-cheat control. */
static void marker_path(char *out, size_t cap) {
    const char *env = getenv("HELIUM_LICENSE_MARKER");
    if (env && *env) { snprintf(out, cap, "%s", env); return; }
#if defined(_WIN32)
    const char *base = getenv("ProgramData");
    if (!base || !*base) base = getenv("APPDATA");
    snprintf(out, cap, "%s/Helium/license-marker.dat",
             base && *base ? base : ".");
#elif defined(__APPLE__)
    const char *home = getenv("HOME");
    snprintf(out, cap,
             "%s/Library/Application Support/Helium/license-marker.dat",
             home && *home ? home : ".");
#else
    const char *xdg = getenv("XDG_CONFIG_HOME");
    const char *home = getenv("HOME");
    if (xdg && *xdg)
        snprintf(out, cap, "%s/helium-license-marker.dat", xdg);
    else
        snprintf(out, cap, "%s/.config/helium-license-marker.dat",
                 home && *home ? home : ".");
#endif
}
#ifdef HELIUM_HAVE_OPENSSL
static int marker_crypt(const char *device_fp, const char *plain_in,
                        char *plain_out, size_t cap, int encrypt) {
    char path[1024];
    marker_path(path, sizeof path);
    unsigned char key[32];
    char material[256];
    snprintf(material, sizeof material, "helium-marker-v1|%s", device_fp);
    SHA256((const unsigned char *)material, strlen(material), key);
    if (encrypt) {
        unsigned char nonce[12];
        RAND_bytes(nonce, sizeof nonce);
        size_t plen = strlen(plain_in);
        unsigned char *cipher = malloc(plen + 16);
        char *out = malloc(plen * 2 + 512);
        if (!cipher || !out) { free(cipher); free(out); return -1; }
        EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
        int len = 0, ok = 0;
        if (ctx &&
            EVP_EncryptInit_ex(ctx, EVP_aes_256_gcm(), NULL, NULL, NULL) == 1 &&
            EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, 12, NULL) == 1 &&
            EVP_EncryptInit_ex(ctx, NULL, NULL, key, nonce) == 1 &&
            EVP_EncryptUpdate(ctx, cipher, &len,
                              (const unsigned char *)plain_in,
                              (int)plen) == 1) {
            int len2 = 0;
            ok = EVP_EncryptFinal_ex(ctx, cipher + len, &len2) == 1 &&
                 EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_GET_TAG, 16,
                                     cipher + plen) == 1;
        }
        if (ctx) EVP_CIPHER_CTX_free(ctx);
        int rc = -1;
        if (ok) {
            char nonce_b64[64];
            b64_encode(nonce, sizeof nonce, nonce_b64, sizeof nonce_b64);
            int o = snprintf(out, plen * 2 + 512,
                             "HELIUM-TRIAL-MARKER-1\nnonce=%s\ndata=",
                             nonce_b64);
            if (b64_encode(cipher, plen + 16, out + o,
                           plen * 2 + 512 - (size_t)o) == 0) {
                strcat(out, "\n");
                hl_plat_ensure_parents(path);
                rc = write_file_private(path, out);
            }
        }
        free(cipher); free(out);
        return rc;
    }
    size_t flen = 0;
    char *txt = read_file_cap(path, 8192, &flen);
    if (!txt) return 1; /* no marker */
    char nonce_b64[128] = "";
    char *data_b64 = NULL;
    char *save = NULL;
    int magic = 0;
    for (char *line = strtok_r(txt, "\n", &save); line;
         line = strtok_r(NULL, "\n", &save)) {
        if (!strcmp(line, "HELIUM-TRIAL-MARKER-1")) magic = 1;
        else if (!strncmp(line, "nonce=", 6))
            snprintf(nonce_b64, sizeof nonce_b64, "%s", line + 6);
        else if (!strncmp(line, "data=", 5)) data_b64 = line + 5;
    }
    unsigned char nonce[32], cipher[4096];
    size_t nonce_len = 0, cipher_len = 0;
    int rc = -1;
    if (magic && data_b64 &&
        b64_decode(nonce_b64, nonce, sizeof nonce, &nonce_len) == 0 &&
        nonce_len == 12 &&
        b64_decode(data_b64, cipher, sizeof cipher, &cipher_len) == 0 &&
        cipher_len > 16 && cipher_len - 16 < cap) {
        size_t plen = cipher_len - 16;
        EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
        int len = 0;
        if (ctx &&
            EVP_DecryptInit_ex(ctx, EVP_aes_256_gcm(), NULL, NULL, NULL) == 1 &&
            EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, 12, NULL) == 1 &&
            EVP_DecryptInit_ex(ctx, NULL, NULL, key, nonce) == 1 &&
            EVP_DecryptUpdate(ctx, (unsigned char *)plain_out, &len,
                              cipher, (int)plen) == 1 &&
            EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_TAG, 16,
                                cipher + plen) == 1) {
            int len2 = 0;
            if (EVP_DecryptFinal_ex(ctx,
                                    (unsigned char *)plain_out + len,
                                    &len2) == 1) {
                plain_out[plen] = 0;
                rc = 0;
            }
        }
        if (ctx) EVP_CIPHER_CTX_free(ctx);
    }
    free(txt);
    return rc;
}
static int marker_load(const char *device_fp, int64_t *expires,
                       int *claimed) {
    char plain[512] = "";
    int rc = marker_crypt(device_fp, NULL, plain, sizeof plain, 0);
    if (rc != 0) return rc;
    char fp[96] = "";
    long long exp = 0;
    int cl = 0;
    if (sscanf(plain, "%95s %lld %d", fp, &exp, &cl) != 3 ||
        strcmp(fp, device_fp))
        return -1;
    *expires = exp;
    *claimed = cl;
    return 0;
}
static int marker_save(const char *device_fp, int64_t expires,
                       int claimed) {
    char plain[256];
    snprintf(plain, sizeof plain, "%s %lld %d", device_fp,
             (long long)expires, claimed ? 1 : 0);
    return marker_crypt(device_fp, plain, NULL, 0, 1);
}
#else
static int marker_load(const char *device_fp, int64_t *expires,
                       int *claimed) {
    (void)device_fp; (void)expires; (void)claimed; return 1;
}
static int marker_save(const char *device_fp, int64_t expires,
                       int claimed) {
    (void)device_fp; (void)expires; (void)claimed; return -1;
}
#endif

static void biz_json(const BizInfo *b, int share, char *out, size_t cap) {
    if (!share) {
        snprintf(out, cap, "{\"os\":\"%s\",\"app_version\":\"0.1.0\"}",
                 os_name());
        return;
    }
    char name[800], owner[800], user[800], phone[400], tax[400],
         addr[1600];
    json_escape(b->name, name, sizeof name);
    json_escape(b->owner, owner, sizeof owner);
    json_escape(b->username, user, sizeof user);
    json_escape(b->phone, phone, sizeof phone);
    json_escape(b->tax, tax, sizeof tax);
    json_escape(b->address, addr, sizeof addr);
    snprintf(out, cap,
        "{\"name\":\"%s\",\"owner_name\":\"%s\",\"username\":\"%s\","
        "\"phone\":\"%s\",\"tax_id\":\"%s\",\"address\":\"%s\","
        "\"os\":\"%s\",\"app_version\":\"0.1.0\"}",
        name, owner, user, phone, tax, addr, os_name());
}
static void ensure_identity(hl_db *db, LicState *st) {
    BizInfo b;
    biz_gather(db, &b);
    if (!st->device_id[0]) {
#ifdef HELIUM_HAVE_OPENSSL
        char rnd[33];
        random_hex(rnd, sizeof rnd, 16);
        snprintf(st->device_id, sizeof st->device_id, "dev-%s", rnd);
#else
        snprintf(st->device_id, sizeof st->device_id, "dev-unavailable");
#endif
    }
    if (!st->fingerprint[0])
        fingerprint_compute(&b, st->fingerprint, sizeof st->fingerprint);
}
static int verify_token(const char *token, const char *pubkey_b64,
                        const LicState *st, char *kind, size_t kcap,
                        char *plan, size_t pcap, char *lic_id, size_t lcap,
                        int64_t *issued, int64_t *expires) {
#ifdef HELIUM_HAVE_OPENSSL
    const char *dot = strchr(token, '.');
    if (!dot || strchr(dot + 1, '.')) return -1;
    char payload_b64[3072];
    size_t pn = (size_t)(dot - token);
    if (pn >= sizeof payload_b64) return -1;
    memcpy(payload_b64, token, pn);
    payload_b64[pn] = 0;
    unsigned char payload[2048], sig[128], pub[64];
    size_t payload_len = 0, sig_len = 0, pub_len = 0;
    if (b64url_decode(payload_b64, payload, sizeof payload - 1,
                      &payload_len) != 0 ||
        b64url_decode(dot + 1, sig, sizeof sig, &sig_len) != 0 ||
        sig_len != 64 ||
        b64_decode(pubkey_b64, pub, sizeof pub, &pub_len) != 0 ||
        pub_len != 32)
        return -1;
    payload[payload_len] = 0;
    EVP_PKEY *pkey = EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519, NULL,
                                                 pub, 32);
    if (!pkey) return -1;
    EVP_MD_CTX *ctx = EVP_MD_CTX_new();
    int ok = ctx &&
             EVP_DigestVerifyInit(ctx, NULL, NULL, NULL, pkey) == 1 &&
             EVP_DigestVerify(ctx, sig, sig_len, payload,
                              payload_len) == 1;
    if (ctx) EVP_MD_CTX_free(ctx);
    EVP_PKEY_free(pkey);
    if (!ok) return -1;
    char dev[96] = "", fp[96] = "";
    json_get_string((char *)payload, "kind", kind, kcap);
    json_get_string((char *)payload, "plan", plan, pcap);
    json_get_string((char *)payload, "license_id", lic_id, lcap);
    json_get_string((char *)payload, "device_id", dev, sizeof dev);
    json_get_string((char *)payload, "business_fingerprint", fp,
                    sizeof fp);
    if (json_get_i64((char *)payload, "issued_at", issued) != 0 ||
        json_get_i64((char *)payload, "expires_at", expires) != 0)
        return -1;
    if (strcmp(dev, st->device_id) || strcmp(fp, st->fingerprint))
        return -1;
    if (strcmp(kind, "trial") && strcmp(kind, "paid")) return -1;
    return 0;
#else
    (void)token; (void)pubkey_b64; (void)st; (void)kind; (void)kcap;
    (void)plan; (void)pcap; (void)lic_id; (void)lcap;
    (void)issued; (void)expires;
    return -1;
#endif
}
static int apply_entitlement(hl_db *db, LicState *st, const char *resp) {
    char token[2048] = "", pubkey[128] = "";
    if (json_get_string(resp, "entitlement", token, sizeof token) != 0 ||
        json_get_string(resp, "public_key", pubkey, sizeof pubkey) != 0)
        return lic_fail(db, "license server returned no entitlement");
    if (st->pubkey[0] && strcmp(st->pubkey, pubkey))
        return lic_fail(db, "license server key changed; endpoint "
                            "re-pinning required in Settings");
    char kind[16] = "", plan[64] = "", lic_id[96] = "";
    int64_t issued = 0, expires = 0;
    if (verify_token(token, pubkey, st, kind, sizeof kind, plan,
                     sizeof plan, lic_id, sizeof lic_id, &issued,
                     &expires) != 0)
        return lic_fail(db, "license entitlement signature invalid");
    snprintf(st->kind, sizeof st->kind, "%s", kind);
    snprintf(st->plan, sizeof st->plan, "%s", plan[0] ? plan : kind);
    snprintf(st->license_id, sizeof st->license_id, "%s", lic_id);
    snprintf(st->token, sizeof st->token, "%s", token);
    snprintf(st->pubkey, sizeof st->pubkey, "%s", pubkey);
    st->issued = issued;
    st->expires = expires;
    st->revoked = 0;
    if (!strcmp(kind, "trial")) {
        st->trial_used = 1;
        BizInfo biz;
        biz_gather(db, &biz);
        IdentityHashes idh;
        identity_hashes(&biz, &idh);
        marker_save(idh.device_fingerprint, expires, 1);
    }
    int64_t now = (int64_t)time(NULL);
    if (now > st->last_seen) st->last_seen = now;
    if (state_save(db, st) != 0)
        return lic_fail(db, "cannot save encrypted license file");
    return HL_OK;
}
static int server_error(hl_db *db, const char *body, const char *fallback) {
    char msg[256] = "";
    if (body) json_get_string(body, "error", msg, sizeof msg);
    return lic_fail(db, msg[0] ? msg : fallback);
}
static int is_trial_code(const char *code) {
    if (!code) return 0;
    while (*code && isspace((unsigned char)*code)) code++;
    const char *want = "helium";
    size_t i = 0;
    while (want[i]) {
        if (tolower((unsigned char)code[i]) != want[i]) return 0;
        i++;
    }
    while (code[i] && isspace((unsigned char)code[i])) i++;
    return code[i] == 0;
}
int hl_license_configure(hl_db *db, const char *endpoint,
                         int share_business) {
    if (!db || db->remote)
        return lic_fail(db, "license is managed on the host");
    if (!hl_license_available())
        return lic_fail(db, "licensing not built: OpenSSL not found");
    LicState st;
    state_load(db, &st);
    if (st.tampered)
        return lic_fail(db, "license file is damaged or tampered; "
                            "reactivate");
    ensure_identity(db, &st);
    if (endpoint && *endpoint) {
        Endpoint ep;
        char err[256] = "";
        if (endpoint_parse(endpoint, &ep, err, sizeof err) != 0)
            return lic_fail(db, err);
        if (strcmp(st.endpoint, endpoint)) {
            /* Endpoint change re-pins on next successful contact. */
            st.pubkey[0] = 0;
            snprintf(st.endpoint, sizeof st.endpoint, "%s", endpoint);
        }
    }
    if (share_business >= 0) st.share = share_business != 0;
    if (state_save(db, &st) != 0)
        return lic_fail(db, "cannot save encrypted license file");
    return HL_OK;
}
int hl_license_set_affiliate_code(hl_db *db, const char *code) {
    if (!db || db->remote)
        return lic_fail(db, "license is managed on the host");
    if (!hl_license_available())
        return lic_fail(db, "licensing not built: OpenSSL not found");
    LicState st;
    state_load(db, &st);
    if (st.tampered)
        return lic_fail(db, "license file is damaged or tampered; "
                            "reactivate");
    ensure_identity(db, &st);
    /* Trim surrounding whitespace; referral codes are short tokens. */
    char trimmed[64] = "";
    if (code) {
        while (*code && isspace((unsigned char)*code)) code++;
        size_t n = strlen(code);
        while (n && isspace((unsigned char)code[n - 1])) n--;
        if (n >= sizeof trimmed)
            return lic_fail(db, "affiliate code is too long");
        memcpy(trimmed, code, n);
    }
    snprintf(st.affiliate_code, sizeof st.affiliate_code, "%s", trimmed);
    if (state_save(db, &st) != 0)
        return lic_fail(db, "cannot save encrypted license file");
    return HL_OK;
}
int hl_license_test_endpoint(hl_db *db, const char *endpoint) {
    if (!db) return HL_ERR_VALIDATION;
    LicState st;
    state_load(db, &st);
    const char *url = endpoint && *endpoint ? endpoint : st.endpoint;
    Endpoint ep;
    char err[256] = "";
    if (endpoint_parse(url, &ep, err, sizeof err) != 0)
        return lic_fail(db, err);
    char *body = NULL;
    int status = 0;
    int rc = http_request(&ep, "GET", "/api/v1/health", NULL, &body,
                          &status);
    if (rc == 1) return lic_fail(db, "license endpoint unreachable");
    if (rc != 0) {
        int r = server_error(db, body, "license endpoint error");
        free(body);
        return r;
    }
    char pubkey[128] = "";
    json_get_string(body, "public_key", pubkey, sizeof pubkey);
    free(body);
    if (!pubkey[0])
        return lic_fail(db, "license endpoint returned no public key");
    if (st.pubkey[0] && !strcmp(st.endpoint, url) &&
        strcmp(st.pubkey, pubkey))
        return lic_fail(db, "license server key changed; refusing");
    return HL_OK;
}
int hl_license_activate(hl_db *db, const char *code,
                        const char *endpoint, int share_business) {
    if (!db || db->remote)
        return lic_fail(db, "license is managed on the host");
    if (!hl_license_available())
        return lic_fail(db, "licensing not built: OpenSSL not found");
    if (!code || !*code)
        return lic_fail(db, "enter a trial or license code");
    LicState st;
    state_load(db, &st);
    if (st.tampered)
        return lic_fail(db, "license file is damaged or tampered; "
                            "reactivate");
    ensure_identity(db, &st);
    if (endpoint && *endpoint && strcmp(st.endpoint, endpoint)) {
        Endpoint ep;
        char err[256] = "";
        if (endpoint_parse(endpoint, &ep, err, sizeof err) != 0)
            return lic_fail(db, err);
        st.pubkey[0] = 0; /* re-pin to the new endpoint */
        snprintf(st.endpoint, sizeof st.endpoint, "%s", endpoint);
    }
    if (share_business >= 0) st.share = share_business != 0;
    int trial = is_trial_code(code);
    if (trial && st.trial_used)
        return lic_fail(db, "trial already used; buy Helium and "
                            "activate a license code");
    Endpoint ep;
    char err[256] = "";
    if (endpoint_parse(st.endpoint, &ep, err, sizeof err) != 0)
        return lic_fail(db, err);
    BizInfo biz;
    biz_gather(db, &biz);
    IdentityHashes idh;
    identity_hashes(&biz, &idh);
    char bizj[4096], code_esc[512], aff_esc[256], body[8192];
    char sigj[1024], bizhj[1024];
    biz_json(&biz, st.share, bizj, sizeof bizj);
    hash_array_json(idh.signals, idh.nsignals, sigj, sizeof sigj);
    hash_array_json(idh.business_hashes, idh.nbusiness, bizhj,
                    sizeof bizhj);
    json_escape(code, code_esc, sizeof code_esc);
    json_escape(st.affiliate_code, aff_esc, sizeof aff_esc);
    snprintf(body, sizeof body,
        "{\"code\":\"%s\",\"affiliate_code\":\"%s\","
        "\"device_id\":\"%s\","
        "\"business_fingerprint\":\"%s\","
        "\"device_fingerprint\":\"%s\",\"device_signals\":%s,"
        "\"business_identity_hashes\":%s,\"consent\":%s,"
        "\"business\":%s}",
        code_esc, aff_esc, st.device_id, st.fingerprint,
        idh.device_fingerprint,
        sigj, bizhj, st.share ? "true" : "false", bizj);
    char *resp = NULL;
    int status = 0;
    int rc = http_request(&ep, "POST",
                          trial ? "/api/v1/trial/activate"
                                : "/api/v1/license/activate",
                          body, &resp, &status);
    if (rc == 1) {
        if (!trial)
            return lic_fail(db, "license endpoint unreachable; paid "
                                "activation needs the server");
        /* Offline: only a 72h provisional grace to reach the server
         * and claim the full trial. Marker prevents renewal. */
        int64_t now = (int64_t)time(NULL);
        int64_t marker_expires = 0;
        int marker_claimed = 0;
        int mrc = marker_load(idh.device_fingerprint, &marker_expires,
                              &marker_claimed);
        if (mrc == 0 && marker_claimed)
            return lic_fail(db, "trial already claimed on this device; "
                                "connect to the license server or buy "
                                "Helium");
        if (mrc == 0 && marker_expires > 0 && marker_expires <= now)
            return lic_fail(db, "provisional grace expired; connect to "
                                "the license server to claim the trial "
                                "or buy Helium");
        int64_t expires = mrc == 0 && marker_expires > now
                              ? marker_expires
                              : now + LIC_PROVISIONAL_SECONDS;
        marker_save(idh.device_fingerprint, expires, 0);
        snprintf(st.kind, sizeof st.kind, "provisional");
        snprintf(st.plan, sizeof st.plan, "provisional-72h");
        snprintf(st.license_id, sizeof st.license_id, "provisional-%.70s",
                 st.device_id);
        st.issued = expires - LIC_PROVISIONAL_SECONDS;
        st.expires = expires;
        st.last_seen = now;
        st.revoked = 0;
        st.token[0] = 0;
        if (state_save(db, &st) != 0)
            return lic_fail(db, "cannot save encrypted license file");
        return HL_OK;
    }
    if (rc != 0) {
        if (trial && resp && strstr(resp, "trial_already_used"))
            marker_save(idh.device_fingerprint, st.expires, 1);
        int r = server_error(db, resp,
                             trial ? "trial activation refused"
                                   : "license code refused");
        free(resp);
        return r;
    }
    int r = apply_entitlement(db, &st, resp);
    free(resp);
    return r;
}
static void merge_notifications(LicState *st, const char *resp) {
    const char *p = json_find(resp, "notifications");
    if (!p) return;
    p = strchr(p, '[');
    if (!p) return;
    p++;
    while (*p) {
        while (*p && *p != '{' && *p != ']') p++;
        if (*p != '{') break;
        const char *start = p;
        int depth = 0, in_str = 0, esc = 0;
        while (*p) {
            if (esc) esc = 0;
            else if (*p == '\\' && in_str) esc = 1;
            else if (*p == '"') in_str = !in_str;
            else if (!in_str && *p == '{') depth++;
            else if (!in_str && *p == '}') {
                depth--;
                if (depth == 0) { p++; break; }
            }
            p++;
        }
        size_t n = (size_t)(p - start);
        if (n == 0 || n > 4096) continue;
        char obj[4097];
        memcpy(obj, start, n);
        obj[n] = 0;
        hl_server_notification note;
        memset(&note, 0, sizeof note);
        if (json_get_string(obj, "id", note.id, sizeof note.id) != 0 ||
            !note.id[0])
            continue;
        json_get_string(obj, "title", note.title, sizeof note.title);
        json_get_string(obj, "body", note.body, sizeof note.body);
        json_get_string(obj, "url", note.url, sizeof note.url);
        json_get_i64(obj, "created_at", &note.created_at);
        int found = -1;
        for (int i = 0; i < st->nnotes; i++)
            if (!strcmp(st->notes[i].id, note.id)) found = i;
        if (found >= 0) {
            int read = st->notes[found].read;
            st->notes[found] = note;
            st->notes[found].read = read;
        } else if (st->nnotes < 64) {
            st->notes[st->nnotes++] = note;
        }
    }
}
int hl_license_refresh(hl_db *db) {
    if (!db || db->remote)
        return lic_fail(db, "license is managed on the host");
    if (!hl_license_available())
        return lic_fail(db, "licensing not built: OpenSSL not found");
    LicState st;
    state_load(db, &st);
    if (st.tampered)
        return lic_fail(db, "license file is damaged or tampered; "
                            "reactivate");
    ensure_identity(db, &st);
    Endpoint ep;
    char err[256] = "";
    if (endpoint_parse(st.endpoint, &ep, err, sizeof err) != 0)
        return lic_fail(db, err);
    /* Provisional grace: try to claim the full trial first. */
    if (!strcmp(st.kind, "provisional")) {
        int arc = hl_license_activate(db, "Helium", NULL, -1);
        if (arc == HL_OK) {
            LicState fresh;
            state_load(db, &fresh);
            if (!strcmp(fresh.kind, "trial")) return HL_OK;
        } else if (strstr(db->err, "trial_already_used") ||
                   strstr(db->err, "already claimed")) {
            st.expires = (int64_t)time(NULL);
            state_save(db, &st);
            return arc;
        }
        /* Unreachable: fall through to heartbeat error path. */
    }
    BizInfo biz;
    biz_gather(db, &biz);
    IdentityHashes idh;
    identity_hashes(&biz, &idh);
    char bizj[4096], body[8192], sigj[1024], bizhj[1024], aff_esc[256];
    biz_json(&biz, st.share, bizj, sizeof bizj);
    hash_array_json(idh.signals, idh.nsignals, sigj, sizeof sigj);
    hash_array_json(idh.business_hashes, idh.nbusiness, bizhj,
                    sizeof bizhj);
    json_escape(st.affiliate_code, aff_esc, sizeof aff_esc);
    snprintf(body, sizeof body,
        "{\"affiliate_code\":\"%s\",\"device_id\":\"%s\","
        "\"business_fingerprint\":\"%s\","
        "\"device_fingerprint\":\"%s\",\"device_signals\":%s,"
        "\"business_identity_hashes\":%s,"
        "\"consent\":%s,\"license_id\":\"%s\",\"app_version\":\"0.1.0\","
        "\"os\":\"%s\",\"business\":%s}",
        aff_esc, st.device_id, st.fingerprint, idh.device_fingerprint,
        sigj, bizhj, st.share ? "true" : "false",
        st.license_id, os_name(), bizj);
    char *resp = NULL;
    int status = 0;
    int rc = http_request(&ep, "POST", "/api/v1/business/heartbeat",
                          body, &resp, &status);
    if (rc == 1)
        return lic_fail(db, "license endpoint unreachable");
    if (rc != 0) {
        int r = server_error(db, resp, "license refresh refused");
        free(resp);
        return r;
    }
    int64_t now = (int64_t)time(NULL);
    if (now > st.last_seen) st.last_seen = now;
    int result = HL_OK;
    if (json_get_bool(resp, "revoked")) {
        st.revoked = 1;
        if (state_save(db, &st) != 0)
            result = lic_fail(db, "cannot save encrypted license file");
        free(resp);
        return result;
    }
    char token[2048] = "";
    if (json_get_string(resp, "entitlement", token, sizeof token) == 0 &&
        token[0]) {
        result = apply_entitlement(db, &st, resp);
        if (result != HL_OK) { free(resp); return result; }
        /* apply_entitlement saved; reload merged state fields. */
        LicState fresh;
        state_load(db, &fresh);
        st = fresh;
    }
    free(resp);
    /* Fetch broadcast/targeted notifications. */
    char path[512];
    snprintf(path, sizeof path,
             "/api/v1/notifications?device_id=%s&business_fingerprint=%s",
             st.device_id, st.fingerprint);
    resp = NULL;
    rc = http_request(&ep, "GET", path, NULL, &resp, &status);
    if (rc == 0 && resp) merge_notifications(&st, resp);
    free(resp);
    if (state_save(db, &st) != 0)
        return lic_fail(db, "cannot save encrypted license file");
    return HL_OK;
}
int hl_license_notifications(hl_db *db, hl_server_notification *out,
                             int cap, int *count, int *unread) {
    if (!db) return HL_ERR_VALIDATION;
    if (db->remote)
        return hl_net_license_notifications(db, out, cap, count, unread);
    LicState st;
    state_load(db, &st);
    int n = st.nnotes < cap ? st.nnotes : cap;
    int un = 0;
    for (int i = 0; i < st.nnotes; i++)
        if (!st.notes[i].read) un++;
    if (out && n > 0) memcpy(out, st.notes, (size_t)n * sizeof *out);
    if (count) *count = n;
    if (unread) *unread = un;
    return HL_OK;
}
int hl_license_notification_mark_read(hl_db *db, const char *id) {
    if (!db || db->remote || !id) return HL_ERR_VALIDATION;
    LicState st;
    state_load(db, &st);
    for (int i = 0; i < st.nnotes; i++)
        if (!strcmp(st.notes[i].id, id)) st.notes[i].read = 1;
    return state_save(db, &st) == 0 ? HL_OK
                                    : lic_fail(db, "cannot save license file");
}
int hl_license_notifications_mark_all_read(hl_db *db) {
    if (!db || db->remote) return HL_ERR_VALIDATION;
    LicState st;
    state_load(db, &st);
    for (int i = 0; i < st.nnotes; i++) st.notes[i].read = 1;
    return state_save(db, &st) == 0 ? HL_OK
                                    : lic_fail(db, "cannot save license file");
}
/* Test hook (not in public header): short-lived offline entitlement
 * for expiry/read-only tests. */
int hl_license_activate_for_test(hl_db *db, int64_t seconds);
int hl_license_activate_for_test(hl_db *db, int64_t seconds) {
    LicState st;
    state_load(db, &st);
    ensure_identity(db, &st);
    int64_t now = (int64_t)time(NULL);
    snprintf(st.kind, sizeof st.kind, "trial");
    snprintf(st.plan, sizeof st.plan, "trial-test");
    snprintf(st.license_id, sizeof st.license_id, "trial-test");
    st.issued = now;
    st.expires = now + seconds;
    st.last_seen = now;
    st.revoked = 0;
    st.trial_used = 1;
    return state_save(db, &st) == 0 ? HL_OK : HL_ERR;
}
