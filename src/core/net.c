/* Helium networking: host-authoritative LAN multi-user.
 *
 * One system is the host: an embedded TLS server (OpenSSL) in the
 * host process serves typed RPCs against the host's SQLite workspace
 * (the only business database). Authenticated clients have no
 * artificial product limit; they and the host local user read/write
 * the same data concurrently, bounded by host resources. Each
 * connection gets its own SQLite connection (WAL + busy timeout),
 * mutations are serialized server-side, and permissions are checked
 * per method (owner / accountant / viewer).
 *
 * Wire protocol v7 (older clients/hosts are rejected at hello/frame
 * version check rather than misparsing barcode fields):
 * 4-byte big-endian frame length, version byte,
 * type byte, then typed fields (i64 big-endian; length-prefixed
 * strings/bytes). No SQL, no file paths, no raw structs from
 * clients. Frame limits and socket timeouts bound every message.
 * The host certificate is self-signed; clients pin its SHA-256
 * fingerprint (confirmed by the user) before sending a password.
 * Without OpenSSL this file provides clear "unavailable" stubs and
 * local mode is untouched. There is no plaintext fallback. */
#include "internal.h"
#include "platform.h"
#undef hl_backup
#undef hl_restore
#undef hl_is_configured
#undef hl_setup_business
#undef hl_session_get
#undef hl_session_start
#undef hl_session_lock
#undef hl_session_logout
#undef hl_create_contact
#undef hl_create_product
#undef hl_create_warehouse
#undef hl_create_cash_account
#undef hl_set_setting
#undef hl_get_setting
#undef hl_first_id
#undef hl_post_invoice
#undef hl_create_draft
#undef hl_post_payment
#undef hl_post_payment_assigned
#undef hl_post_expense
#undef hl_cash_transfer
#undef hl_stock_adjust
#undef hl_opening_stock
#undef hl_stock_transfer
#undef hl_create_cheque
#undef hl_settle_cheque
#undef hl_manual_journal
#undef hl_void_document
#undef hl_opening_balance
#undef hl_close_fiscal_period
#undef hl_contact_balance
#undef hl_stock
#undef hl_net_sales
#undef hl_cogs
#undef hl_journals_balanced
#undef hl_dashboard_data
#undef hl_chart_data
#undef hl_dashboard_home_data
#undef hl_route_table
#undef hl_report_table
#undef hl_export_route_csv
#undef hl_export_invoice_pdf
#undef hl_export_report_pdf
#undef hl_latest_invoice_id
#undef hl_list_products
#undef hl_product_by_barcode
#undef hl_set_product_barcode
#undef hl_list_contacts
#undef hl_list_warehouses
#undef hl_list_cash_accounts
#undef hl_set_contact_archived
#undef hl_set_product_active
#undef hl_update_contact
#undef hl_update_product
#undef hl_find_contact_by_code
#undef hl_find_product_by_sku
#undef hl_find_document_by_number
#undef hl_find_cheque_by_number
#undef hl_find_cash_by_name
#undef hl_find_warehouse_by_code
#undef hl_find_account_by_code
#undef hl_find_product_by_name
#undef hl_find_journal_by_number
#undef hl_create_account
#undef hl_create_user
#undef hl_contact_documents_table
#undef hl_journal_lines_table
#undef hl_stock_ledger_table
#undef hl_contact_ledger_table
#undef hl_document_lines_table
#undef hl_document_info_get
#undef hl_document_line_discount_bps
#undef hl_duplicate_document
#undef hl_delete_draft
#undef hl_search_global
#undef hl_notifications
#undef hl_theme_export
#undef hl_theme_import
#undef hl_set_user_password
#undef hl_verify_user_password
#undef hl_user_has_password
#undef hl_user_role
#undef hl_user_protection
#undef hl_list_local_users
#undef hl_user_profile_timeline
#undef hl_list_user_profiles
#undef hl_user_profile_get
#undef hl_buyer_profile_get
#undef hl_buyer_profile_timeline
#undef hl_document_payments
#undef hl_contact_details_get
#undef hl_contact_details_update
#undef hl_attachment_add
#undef hl_attachment_list
#undef hl_attachment_get
#undef hl_attachment_delete
#undef hl_current_user_id
#undef hl_list_assignable_users
#undef hl_startup_state
#undef hl_credential_commit
#undef hl_authenticate
#undef hl_auth_throttle_wait
#undef hl_password_change
#undef hl_auth_grant
#undef hl_password_remove
#undef hl_recovery_replace_granted
#include <ctype.h>
#include <time.h>

#define HL_NET_PROTOCOL 7
#define HL_NET_FRAME_MAX (16u * 1024u * 1024u) /* PDF bytes */
#define HL_NET_REQ_MAX (12u * 1024u * 1024u)   /* client -> host: 10 MiB screenshot + fields */
#define HL_NET_STR_MAX (64u * 1024u)
#define HL_NET_CACHE_TTL_MS 1000

/* ---------- small utilities ---------- */
#ifdef HELIUM_HAVE_OPENSSL
static void wipe_mem(void *p, size_t n) {
    volatile unsigned char *v = p;
    while (n--) *v++ = 0;
}
static int64_t now_ms(void) {
#if defined(_WIN32)
    return (int64_t)GetTickCount64();
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
#endif
}
#endif /* HELIUM_HAVE_OPENSSL */
static char *xstrndup(const char *s, size_t n) {
    char *p = malloc(n + 1);
    if (!p) return NULL;
    memcpy(p, s, n);
    p[n] = 0;
    return p;
}

/* ---------- field codec ---------- */
typedef struct { unsigned char *p; size_t len, cap; int oom; } Buf;
static void buf_put(Buf *b, const void *data, size_t n) {
    if (b->oom || !n) return;
    if (b->len + n > b->cap) {
        size_t cap = b->cap ? b->cap : 256;
        while (cap < b->len + n) cap *= 2;
        unsigned char *np = realloc(b->p, cap);
        if (!np) { b->oom = 1; return; }
        b->p = np; b->cap = cap;
    }
    memcpy(b->p + b->len, data, n);
    b->len += n;
}
static void buf_u8(Buf *b, unsigned v) {
    unsigned char c = (unsigned char)v;
    buf_put(b, &c, 1);
}
static void buf_u32(Buf *b, uint32_t v) {
    unsigned char c[4] = {(unsigned char)(v >> 24), (unsigned char)(v >> 16),
                          (unsigned char)(v >> 8), (unsigned char)v};
    buf_put(b, c, 4);
}
static void buf_i64(Buf *b, int64_t v) {
    uint64_t u = (uint64_t)v;
    unsigned char c[8];
    for (int i = 7; i >= 0; i--) { c[i] = (unsigned char)u; u >>= 8; }
    buf_put(b, c, 8);
}
static void buf_bytes(Buf *b, const void *data, size_t n) {
    buf_u32(b, (uint32_t)n);
    if (n) buf_put(b, data, n);
}
static void buf_str(Buf *b, const char *s) {
    if (!s) { buf_u8(b, 0); return; }
    buf_u8(b, 1);
    buf_bytes(b, s, strlen(s));
}
static void buf_free(Buf *b) { free(b->p); memset(b, 0, sizeof *b); }

typedef struct { const unsigned char *p; size_t len, pos; int err; } Reader;
static int rd_bytes(Reader *r, const unsigned char **out, size_t n) {
    if (r->err || r->pos + n > r->len) { r->err = 1; return -1; }
    *out = r->p + r->pos;
    r->pos += n;
    return 0;
}
static int64_t rd_i64(Reader *r) {
    const unsigned char *c;
    if (rd_bytes(r, &c, 8)) return 0;
    uint64_t u = 0;
    for (int i = 0; i < 8; i++) u = (u << 8) | c[i];
    return (int64_t)u;
}
static uint32_t rd_u32(Reader *r) {
    const unsigned char *c;
    if (rd_bytes(r, &c, 4)) return 0;
    return ((uint32_t)c[0] << 24) | ((uint32_t)c[1] << 16) |
           ((uint32_t)c[2] << 8) | c[3];
}
/* Returns malloc'd string or NULL for absent; sets r->err on malformed. */
static char *rd_str(Reader *r) {
    const unsigned char *c;
    if (rd_bytes(r, &c, 1)) return NULL;
    if (!c[0]) return NULL;
    uint32_t n = rd_u32(r);
    if (r->err || n > HL_NET_STR_MAX) { r->err = 1; return NULL; }
    const unsigned char *s;
    if (rd_bytes(r, &s, n)) return NULL;
    if (memchr(s, 0, n)) { r->err = 1; return NULL; }
    char *out = xstrndup((const char *)s, n);
    if (!out) r->err = 1;
    return out;
}
static int rd_str_into(Reader *r, char *out, size_t cap) {
    char *s = rd_str(r);
    if (r->err) { free(s); return -1; }
    snprintf(out, cap, "%s", s ? s : "");
    free(s);
    return 0;
}
static unsigned char *rd_blob(Reader *r, size_t *out_len) {
    uint32_t n = rd_u32(r);
    *out_len = 0;
    if (r->err || n > HL_NET_FRAME_MAX) { r->err = 1; return NULL; }
    const unsigned char *s;
    if (rd_bytes(r, &s, n)) return NULL;
    unsigned char *out = malloc(n ? n : 1);
    if (!out) { r->err = 1; return NULL; }
    memcpy(out, s, n);
    *out_len = n;
    return out;
}

/* ---------- key=value local files (net config, client ui settings) ---------- */
typedef struct { char key[128]; char val[512]; } KvEntry;
typedef struct { KvEntry e[256]; int n; char path[1024]; } KvStore;
static int kv_load(KvStore *kv, const char *path) {
    memset(kv, 0, sizeof *kv);
    if (path) snprintf(kv->path, sizeof kv->path, "%s", path);
    if (!path || !*path) return 0;
    FILE *f = fopen(path, "rb");
    if (!f) return 0; /* missing = empty */
    char line[768];
    while (fgets(line, sizeof line, f) && kv->n < 256) {
        char *eq = strchr(line, '=');
        if (!eq || eq == line) continue;
        *eq = 0;
        char *val = eq + 1;
        val[strcspn(val, "\r\n")] = 0;
        if (strlen(line) >= sizeof kv->e[0].key) continue;
        memcpy(kv->e[kv->n].key, line, strlen(line) + 1);
        snprintf(kv->e[kv->n].val, sizeof kv->e[0].val, "%s", val);
        kv->n++;
    }
    fclose(f);
    return 0;
}
static const char *kv_get(KvStore *kv, const char *key) {
    for (int i = 0; i < kv->n; i++)
        if (!strcmp(kv->e[i].key, key)) return kv->e[i].val;
    return NULL;
}
static int kv_save(KvStore *kv) {
    if (!kv->path[0]) return 0;
    hl_plat_ensure_parents(kv->path);
    char tmp[1088];
    snprintf(tmp, sizeof tmp, "%s.tmp", kv->path);
    FILE *f = fopen(tmp, "wb");
    if (!f) return -1;
    for (int i = 0; i < kv->n; i++)
        fprintf(f, "%s=%s\n", kv->e[i].key, kv->e[i].val);
    if (fclose(f) != 0) { remove(tmp); return -1; }
    hl_plat_chmod_private(tmp);
    if (hl_plat_rename_replace(tmp, kv->path) != 0) { remove(tmp); return -1; }
    hl_plat_chmod_private(kv->path);
    return 0;
}
static int kv_set(KvStore *kv, const char *key, const char *val) {
    if (!key || strchr(key, '=') || strchr(key, '\n')) return -1;
    if (val && (strchr(val, '\n') || strchr(val, '\r'))) return -1;
    for (int i = 0; i < kv->n; i++) {
        if (!strcmp(kv->e[i].key, key)) {
            snprintf(kv->e[i].val, sizeof kv->e[i].val, "%s", val ? val : "");
            return kv_save(kv);
        }
    }
    if (kv->n >= 256) return -1;
    snprintf(kv->e[kv->n].key, sizeof kv->e[0].key, "%s", key);
    snprintf(kv->e[kv->n].val, sizeof kv->e[0].val, "%s", val ? val : "");
    kv->n++;
    return kv_save(kv);
}

void hl_net_config_defaults(hl_net_config *cfg) {
    memset(cfg, 0, sizeof *cfg);
    cfg->mode = 0;
    cfg->host_port = HL_NET_DEFAULT_PORT;
    cfg->host_autostart = 1;
    cfg->client_port = HL_NET_DEFAULT_PORT;
}
int hl_net_config_load(const char *path, hl_net_config *cfg) {
    hl_net_config_defaults(cfg);
    KvStore kv;
    kv_load(&kv, path);
    const char *v;
    if ((v = kv_get(&kv, "mode"))) cfg->mode = atoi(v) ? 1 : 0;
    if ((v = kv_get(&kv, "host_enabled"))) cfg->host_enabled = atoi(v) != 0;
    if ((v = kv_get(&kv, "host_port")) && atoi(v) > 0) cfg->host_port = atoi(v);
    if ((v = kv_get(&kv, "host_autostart"))) cfg->host_autostart = atoi(v) != 0;
    if ((v = kv_get(&kv, "client_host")))
        snprintf(cfg->client_host, sizeof cfg->client_host, "%s", v);
    if ((v = kv_get(&kv, "client_port")) && atoi(v) > 0)
        cfg->client_port = atoi(v);
    if ((v = kv_get(&kv, "client_username")))
        snprintf(cfg->client_username, sizeof cfg->client_username, "%s", v);
    if ((v = kv_get(&kv, "pinned_fingerprint")))
        snprintf(cfg->pinned_fingerprint, sizeof cfg->pinned_fingerprint, "%s", v);
    if ((v = kv_get(&kv, "device_name")))
        snprintf(cfg->device_name, sizeof cfg->device_name, "%s", v);
    return HL_OK;
}
int hl_net_config_save(const char *path, const hl_net_config *cfg) {
    KvStore kv;
    kv_load(&kv, path);
    char num[32];
    snprintf(num, sizeof num, "%d", cfg->mode ? 1 : 0);
    if (kv_set(&kv, "mode", num)) return HL_ERR;
    snprintf(num, sizeof num, "%d", cfg->host_enabled ? 1 : 0);
    if (kv_set(&kv, "host_enabled", num)) return HL_ERR;
    snprintf(num, sizeof num, "%d", cfg->host_port);
    if (kv_set(&kv, "host_port", num)) return HL_ERR;
    snprintf(num, sizeof num, "%d", cfg->host_autostart ? 1 : 0);
    if (kv_set(&kv, "host_autostart", num)) return HL_ERR;
    if (kv_set(&kv, "client_host", cfg->client_host)) return HL_ERR;
    snprintf(num, sizeof num, "%d", cfg->client_port);
    if (kv_set(&kv, "client_port", num)) return HL_ERR;
    if (kv_set(&kv, "client_username", cfg->client_username)) return HL_ERR;
    if (kv_set(&kv, "pinned_fingerprint", cfg->pinned_fingerprint))
        return HL_ERR;
    if (kv_set(&kv, "device_name", cfg->device_name)) return HL_ERR;
    return HL_OK;
}

#ifndef HELIUM_HAVE_OPENSSL
/* ---- networking unavailable: clear stubs, no plaintext fallback ---- */
int hl_net_available(void) { return 0; }
static int net_unavail(char *err, size_t cap) {
    if (err && cap)
        snprintf(err, cap, "networking not built: OpenSSL not found");
    return HL_ERR;
}
int hl_net_probe(const char *host, int port, int timeout_ms,
                 hl_net_host_info *out, char *err, size_t err_cap) {
    (void)host; (void)port; (void)timeout_ms; (void)out;
    return net_unavail(err, err_cap);
}
int hl_net_connect(const hl_net_connect_opts *opts, hl_db **out,
                   char *err, size_t err_cap) {
    (void)opts; if (out) *out = NULL;
    return net_unavail(err, err_cap);
}
int hl_db_is_remote(hl_db *db) { (void)db; return 0; }
int hl_net_client_info_get(hl_db *db, hl_net_client_info *out) {
    (void)db; (void)out; return HL_ERR;
}
void hl_remote_free(struct hl_remote *remote) { (void)remote; }
int hl_net_license_status(hl_db *db, hl_license_status *out) {
    (void)db;
    if (out) { memset(out, 0, sizeof *out); out->state = HL_LIC_UNAVAILABLE; }
    return HL_OK;
}
int hl_net_license_notifications(hl_db *db, hl_server_notification *out,
                                 int cap, int *count, int *unread) {
    (void)db; (void)out; (void)cap;
    if (count) *count = 0;
    if (unread) *unread = 0;
    return HL_OK;
}
int hl_net_server_start(const hl_net_server_opts *opts,
                        hl_net_server **out, char *err, size_t err_cap) {
    (void)opts; if (out) *out = NULL;
    return net_unavail(err, err_cap);
}
void hl_net_server_stop(hl_net_server *server) { (void)server; }
int hl_net_server_port(hl_net_server *server) { (void)server; return 0; }
int hl_net_server_fingerprint(hl_net_server *server, char *buf, size_t cap) {
    (void)server; if (buf && cap) buf[0] = 0; return HL_ERR;
}
int hl_net_host_fingerprint(const char *cert_dir, char *buf, size_t cap,
                            char *err, size_t err_cap) {
    (void)cert_dir; if (buf && cap) buf[0] = 0;
    return net_unavail(err, err_cap);
}
int hl_net_server_clients(hl_net_server *server, hl_net_client_entry *out,
                          int cap, int *count) {
    (void)server; (void)out; (void)cap; if (count) *count = 0; return HL_ERR;
}
int hl_net_server_disconnect(hl_net_server *server, int64_t client_id) {
    (void)server; (void)client_id; return HL_ERR;
}
int hl_net_lan_addresses(char out[][64], int cap, int *count) {
    (void)out; (void)cap; if (count) *count = 0; return HL_ERR;
}

struct hl_remote {
    char host[256]; int port;
    char username[128], role[32], business[128];
    KvStore local;
};
static int rpc_call(hl_db *db, const char *method, Buf *req, int cacheable,
                    Reader *resp_fields, Buf *resp_storage) {
    (void)method; (void)req; (void)cacheable;
    memset(resp_storage, 0, sizeof *resp_storage);
    memset(resp_fields, 0, sizeof *resp_fields);
    return hl_fail(db, HL_ERR, "networking not built: OpenSSL not found");
}
#else
#include <openssl/ssl.h>
#include <openssl/err.h>
#include <openssl/evp.h>
#include <openssl/x509.h>
#include <openssl/x509v3.h>
#include <openssl/pem.h>
#include <openssl/rand.h>
#if defined(_WIN32)
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
typedef SOCKET hl_sock;
#define HL_SOCK_INVALID INVALID_SOCKET
#else
#include <sys/socket.h>
#include <sys/types.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <ifaddrs.h>
#include <pthread.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <signal.h>
#include <errno.h>
typedef int hl_sock;
#define HL_SOCK_INVALID (-1)
#endif

int hl_net_available(void) { return 1; }

/* ---------- threads / mutexes / sockets ---------- */
typedef struct {
#if defined(_WIN32)
    CRITICAL_SECTION cs;
#else
    pthread_mutex_t m;
#endif
} HlMutex;
static void mutex_init(HlMutex *m) {
#if defined(_WIN32)
    InitializeCriticalSection(&m->cs);
#else
    pthread_mutex_init(&m->m, NULL);
#endif
}
static void mutex_lock(HlMutex *m) {
#if defined(_WIN32)
    EnterCriticalSection(&m->cs);
#else
    pthread_mutex_lock(&m->m);
#endif
}
static void mutex_unlock(HlMutex *m) {
#if defined(_WIN32)
    LeaveCriticalSection(&m->cs);
#else
    pthread_mutex_unlock(&m->m);
#endif
}
static void mutex_destroy(HlMutex *m) {
#if defined(_WIN32)
    DeleteCriticalSection(&m->cs);
#else
    pthread_mutex_destroy(&m->m);
#endif
}
#if defined(_WIN32)
typedef HANDLE HlThread;
typedef DWORD (WINAPI *HlThreadFn)(void *);
static int thread_start(HlThread *t, HlThreadFn fn, void *arg) {
    *t = CreateThread(NULL, 0, fn, arg, 0, NULL);
    return *t ? 0 : -1;
}
static void thread_join(HlThread t) {
    if (t) { WaitForSingleObject(t, INFINITE); CloseHandle(t); }
}
#else
typedef pthread_t HlThread;
typedef void *(*HlThreadFn)(void *);
static int thread_start(HlThread *t, HlThreadFn fn, void *arg) {
    return pthread_create(t, NULL, fn, arg) == 0 ? 0 : -1;
}
static void thread_join(HlThread t) { pthread_join(t, NULL); }
#endif
static int sock_init_once(void) {
#if defined(_WIN32)
    static volatile LONG done = 0;
    if (InterlockedCompareExchange(&done, 1, 0) == 0) {
        WSADATA wsa;
        if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return -1;
    }
#else
    /* A disconnected peer must return EPIPE, never kill the host. */
    signal(SIGPIPE, SIG_IGN);
#endif
    return 0;
}
static void sock_close(hl_sock s) {
    if (s == HL_SOCK_INVALID) return;
#if defined(_WIN32)
    closesocket(s);
#else
    close(s);
#endif
}
static void sock_shutdown(hl_sock s) {
    if (s == HL_SOCK_INVALID) return;
#if defined(_WIN32)
    shutdown(s, SD_BOTH);
#else
    shutdown(s, SHUT_RDWR);
#endif
}
static void sock_timeout(hl_sock s, int ms) {
#if defined(_WIN32)
    DWORD v = (DWORD)ms;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&v, sizeof v);
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char *)&v, sizeof v);
#else
    struct timeval tv;
    tv.tv_sec = ms / 1000;
    tv.tv_usec = (ms % 1000) * 1000;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
#endif
    int one = 1;
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char *)&one, sizeof one);
}
static void sock_peer_ip(hl_sock s, char *out, size_t cap) {
    struct sockaddr_storage ss;
#if defined(_WIN32)
    int len = (int)sizeof ss;
#else
    socklen_t len = sizeof ss;
#endif
    snprintf(out, cap, "?");
    if (getpeername(s, (struct sockaddr *)&ss, &len) != 0) return;
    char buf[64];
    if (getnameinfo((struct sockaddr *)&ss, len, buf, sizeof buf, NULL, 0,
                    NI_NUMERICHOST) == 0) {
        /* Strip IPv4-mapped prefix for readability. */
        const char *p = buf;
        if (!strncmp(p, "::ffff:", 7)) p += 7;
        snprintf(out, cap, "%s", p);
    }
}

/* ---------- TLS certificate (self-signed, pinned by fingerprint) ---------- */
static void cert_paths(const char *dir, char *cert, size_t ccap,
                       char *key, size_t kcap) {
    snprintf(cert, ccap, "%s/host-cert.pem", dir);
    snprintf(key, kcap, "%s/host-key.pem", dir);
}
static int file_exists(const char *path) {
    FILE *f = fopen(path, "rb");
    if (f) { fclose(f); return 1; }
    return 0;
}
static void fingerprint_of(X509 *x, char *buf, size_t cap) {
    unsigned char md[EVP_MAX_MD_SIZE];
    unsigned int n = 0;
    buf[0] = 0;
    if (!X509_digest(x, EVP_sha256(), md, &n)) return;
    size_t o = 0;
    for (unsigned int i = 0; i < n && o + 4 <= cap; i++)
        o += (size_t)snprintf(buf + o, cap - o, "%s%02X", i ? ":" : "", md[i]);
}
static int generate_cert(const char *cert_path, const char *key_path,
                         char *err, size_t err_cap) {
    EVP_PKEY *pkey = NULL;
    EVP_PKEY_CTX *kctx = EVP_PKEY_CTX_new_id(EVP_PKEY_RSA, NULL);
    X509 *x = NULL;
    int ok = 0;
    if (!kctx) goto done;
    if (EVP_PKEY_keygen_init(kctx) <= 0) goto done;
    if (EVP_PKEY_CTX_set_rsa_keygen_bits(kctx, 2048) <= 0) goto done;
    if (EVP_PKEY_keygen(kctx, &pkey) <= 0) goto done;
    x = X509_new();
    if (!x) goto done;
    {
        unsigned char serial[8];
        if (RAND_bytes(serial, sizeof serial) != 1) goto done;
        serial[0] &= 0x7f;
        BIGNUM *bn = BN_bin2bn(serial, sizeof serial, NULL);
        if (!bn) goto done;
        ASN1_INTEGER *ai = BN_to_ASN1_INTEGER(bn, NULL);
        BN_free(bn);
        if (!ai) goto done;
        X509_set_serialNumber(x, ai);
        ASN1_INTEGER_free(ai);
    }
    X509_gmtime_adj(X509_get_notBefore(x), -86400L);
    X509_gmtime_adj(X509_get_notAfter(x), 10L * 365L * 86400L);
    X509_set_pubkey(x, pkey);
    {
        X509_NAME *name = X509_get_subject_name(x);
        X509_NAME_add_entry_by_txt(name, "CN", MBSTRING_ASC,
                                   (const unsigned char *)"Helium Host",
                                   -1, -1, 0);
        X509_NAME_add_entry_by_txt(name, "O", MBSTRING_ASC,
                                   (const unsigned char *)"Helium",
                                   -1, -1, 0);
        X509_set_issuer_name(x, name);
    }
    {
        struct { int nid; const char *val; } exts[] = {
            {NID_basic_constraints, "critical,CA:FALSE"},
            {NID_key_usage, "critical,digitalSignature,keyEncipherment"},
            {NID_ext_key_usage, "serverAuth"},
            {NID_subject_alt_name, "DNS:helium-host,IP:127.0.0.1"},
        };
        for (size_t i = 0; i < sizeof exts / sizeof exts[0]; i++) {
            X509_EXTENSION *ex = X509V3_EXT_conf_nid(NULL, NULL, exts[i].nid,
                                                     exts[i].val);
            if (ex) { X509_add_ext(x, ex, -1); X509_EXTENSION_free(ex); }
        }
    }
    if (!X509_sign(x, pkey, EVP_sha256())) goto done;
    {
        char tmp[1200];
        snprintf(tmp, sizeof tmp, "%s.tmp", key_path);
        FILE *f = fopen(tmp, "wb");
        if (!f) goto done;
        int wok = PEM_write_PrivateKey(f, pkey, NULL, NULL, 0, NULL, NULL);
        if (fclose(f) != 0) wok = 0;
        if (!wok) { remove(tmp); goto done; }
        hl_plat_chmod_private(tmp);
        if (hl_plat_rename_replace(tmp, key_path) != 0) { remove(tmp); goto done; }
        hl_plat_chmod_private(key_path);
        snprintf(tmp, sizeof tmp, "%s.tmp", cert_path);
        f = fopen(tmp, "wb");
        if (!f) goto done;
        wok = PEM_write_X509(f, x);
        if (fclose(f) != 0) wok = 0;
        if (!wok) { remove(tmp); goto done; }
        if (hl_plat_rename_replace(tmp, cert_path) != 0) { remove(tmp); goto done; }
    }
    ok = 1;
done:
    if (!ok && err && err_cap)
        snprintf(err, err_cap, "cannot create host certificate");
    EVP_PKEY_CTX_free(kctx);
    EVP_PKEY_free(pkey);
    X509_free(x);
    return ok ? 0 : -1;
}
/* Ensure cert+key exist in dir; return fingerprint. Existing corrupt
 * or mismatched material is an error, never silently replaced
 * (clients pinned the old fingerprint). */
static int ensure_cert(const char *dir, char *fp, size_t fp_cap,
                       char *err, size_t err_cap) {
    if (!dir || !*dir) {
        if (err && err_cap) snprintf(err, err_cap, "certificate directory required");
        return -1;
    }
    char cert[1024], key[1024];
    cert_paths(dir, cert, sizeof cert, key, sizeof key);
    hl_plat_ensure_parents(cert);
    hl_plat_mkdir(dir);
    int have_cert = file_exists(cert), have_key = file_exists(key);
    if (!have_cert && !have_key) {
        if (generate_cert(cert, key, err, err_cap) != 0) return -1;
    } else if (!have_cert || !have_key) {
        if (err && err_cap)
            snprintf(err, err_cap, "host certificate incomplete");
        return -1;
    }
    FILE *f = fopen(cert, "rb");
    if (!f) {
        if (err && err_cap) snprintf(err, err_cap, "cannot read host certificate");
        return -1;
    }
    X509 *x = PEM_read_X509(f, NULL, NULL, NULL);
    fclose(f);
    f = fopen(key, "rb");
    EVP_PKEY *pkey = f ? PEM_read_PrivateKey(f, NULL, NULL, NULL) : NULL;
    if (f) fclose(f);
    int ok = x && pkey && X509_check_private_key(x, pkey) == 1;
    if (ok && fp) fingerprint_of(x, fp, fp_cap);
    X509_free(x);
    EVP_PKEY_free(pkey);
    if (!ok) {
        if (err && err_cap)
            snprintf(err, err_cap, "host certificate corrupt or mismatched");
        return -1;
    }
    hl_plat_chmod_private(key);
    return 0;
}
int hl_net_host_fingerprint(const char *cert_dir, char *buf, size_t cap,
                            char *err, size_t err_cap) {
    return ensure_cert(cert_dir, buf, cap, err, err_cap) == 0 ? HL_OK : HL_ERR;
}
static SSL_CTX *server_ctx(const char *cert_dir, char *err, size_t err_cap) {
    char cert[1024], key[1024];
    cert_paths(cert_dir, cert, sizeof cert, key, sizeof key);
    SSL_CTX *ctx = SSL_CTX_new(TLS_server_method());
    if (!ctx) goto fail;
    SSL_CTX_set_min_proto_version(ctx, TLS1_2_VERSION);
    SSL_CTX_set_cipher_list(ctx, "HIGH:!aNULL:!MD5:!RC4:!3DES");
    SSL_CTX_set_options(ctx, SSL_OP_NO_COMPRESSION | SSL_OP_CIPHER_SERVER_PREFERENCE);
    if (SSL_CTX_use_certificate_file(ctx, cert, SSL_FILETYPE_PEM) != 1) goto fail;
    if (SSL_CTX_use_PrivateKey_file(ctx, key, SSL_FILETYPE_PEM) != 1) goto fail;
    if (SSL_CTX_check_private_key(ctx) != 1) goto fail;
    return ctx;
fail:
    if (err && err_cap) snprintf(err, err_cap, "cannot load host certificate");
    SSL_CTX_free(ctx);
    return NULL;
}
static SSL_CTX *client_ctx(void) {
    SSL_CTX *ctx = SSL_CTX_new(TLS_client_method());
    if (!ctx) return NULL;
    SSL_CTX_set_min_proto_version(ctx, TLS1_2_VERSION);
    SSL_CTX_set_cipher_list(ctx, "HIGH:!aNULL:!MD5:!RC4:!3DES");
    SSL_CTX_set_options(ctx, SSL_OP_NO_COMPRESSION);
    /* Authentication is fingerprint pinning, checked by the caller
     * against the peer certificate before any password is sent. */
    SSL_CTX_set_verify(ctx, SSL_VERIFY_NONE, NULL);
    return ctx;
}

/* ---------- framing ---------- */
enum { FT_HELLO = 1, FT_LOGIN = 2, FT_LOGIN_RESP = 3,
       FT_RPC = 4, FT_RPC_RESP = 5 };
static int ssl_write_all(SSL *ssl, const unsigned char *p, size_t n) {
    while (n) {
        int w = SSL_write(ssl, p, (int)(n > 65536 ? 65536 : n));
        if (w <= 0) return -1;
        p += w;
        n -= (size_t)w;
    }
    return 0;
}
static int ssl_read_all(SSL *ssl, unsigned char *p, size_t n) {
    while (n) {
        int r = SSL_read(ssl, p, (int)(n > 65536 ? 65536 : n));
        if (r <= 0) return -1;
        p += r;
        n -= (size_t)r;
    }
    return 0;
}
static int send_frame(SSL *ssl, int type, const unsigned char *payload,
                      size_t len) {
    uint32_t total = (uint32_t)(len + 2);
    unsigned char hdr[6] = {(unsigned char)(total >> 24),
                            (unsigned char)(total >> 16),
                            (unsigned char)(total >> 8),
                            (unsigned char)total,
                            HL_NET_PROTOCOL, (unsigned char)type};
    if (ssl_write_all(ssl, hdr, sizeof hdr) != 0) return -1;
    if (len && ssl_write_all(ssl, payload, len) != 0) return -1;
    return 0;
}
/* 0 ok, -1 closed/error, -2 malformed/oversized. */
static int recv_frame(SSL *ssl, int *type, unsigned char **payload,
                      size_t *len, size_t max_len) {
    unsigned char hdr[6];
    *payload = NULL;
    *len = 0;
    if (ssl_read_all(ssl, hdr, 4) != 0) return -1;
    uint32_t total = ((uint32_t)hdr[0] << 24) | ((uint32_t)hdr[1] << 16) |
                     ((uint32_t)hdr[2] << 8) | hdr[3];
    if (total < 2 || total - 2 > max_len) return -2;
    if (ssl_read_all(ssl, hdr + 4, 2) != 0) return -1;
    if (hdr[4] != HL_NET_PROTOCOL) return -2;
    *type = hdr[5];
    *len = total - 2;
    *payload = malloc(*len ? *len : 1);
    if (!*payload) return -1;
    if (*len && ssl_read_all(ssl, *payload, *len) != 0) {
        free(*payload);
        *payload = NULL;
        return -1;
    }
    return 0;
}

int hl_net_lan_addresses(char out[][64], int cap, int *count) {
    int n = 0;
    if (count) *count = 0;
    if (!out || cap <= 0) return HL_ERR_VALIDATION;
    if (sock_init_once() != 0) return HL_ERR;
#if defined(_WIN32)
    ULONG size = 16384;
    IP_ADAPTER_ADDRESSES *addrs = malloc(size);
    if (!addrs) return HL_ERR;
    if (GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_ANYCAST |
                             GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER,
                             NULL, addrs, &size) == ERROR_BUFFER_OVERFLOW) {
        free(addrs);
        addrs = malloc(size);
        if (!addrs) return HL_ERR;
    }
    if (GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_ANYCAST |
                             GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER,
                             NULL, addrs, &size) == NO_ERROR) {
        for (IP_ADAPTER_ADDRESSES *a = addrs; a && n < cap; a = a->Next) {
            if (a->OperStatus != IfOperStatusUp) continue;
            for (IP_ADAPTER_UNICAST_ADDRESS *u = a->FirstUnicastAddress;
                 u && n < cap; u = u->Next) {
                struct sockaddr_in *sin =
                    (struct sockaddr_in *)u->Address.lpSockaddr;
                char buf[64];
                if (sin->sin_family != AF_INET) continue;
                if (!inet_ntop(AF_INET, &sin->sin_addr, buf, sizeof buf))
                    continue;
                if (!strncmp(buf, "127.", 4) || !strncmp(buf, "169.254.", 8))
                    continue;
                snprintf(out[n++], 64, "%s", buf);
            }
        }
    }
    free(addrs);
#else
    struct ifaddrs *ifs = NULL;
    if (getifaddrs(&ifs) != 0) return HL_ERR;
    for (struct ifaddrs *i = ifs; i && n < cap; i = i->ifa_next) {
        if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET) continue;
        struct sockaddr_in *sin = (struct sockaddr_in *)i->ifa_addr;
        char buf[64];
        if (!inet_ntop(AF_INET, &sin->sin_addr, buf, sizeof buf)) continue;
        if (!strncmp(buf, "127.", 4) || !strncmp(buf, "169.254.", 8))
            continue;
        int dup = 0;
        for (int k = 0; k < n; k++) if (!strcmp(out[k], buf)) dup = 1;
        if (!dup) snprintf(out[n++], 64, "%s", buf);
    }
    freeifaddrs(ifs);
#endif
    if (count) *count = n;
    return HL_OK;
}

/* ---------- client proxy ---------- */
typedef struct {
    unsigned char *key; size_t key_len;
    unsigned char *resp; size_t resp_len; /* fields after rc/err/version */
    int64_t expiry;
} CacheEntry;
struct hl_remote {
    SSL *ssl;
    SSL_CTX *ctx;
    hl_sock sock;
    HlMutex lock;
    int dead;
    char host[256];
    int port;
    char username[128], role[32], business[128];
    int lic_state, lic_can_write, lic_days_left;
    int64_t lic_expires;
    char lic_plan[64], lic_kind[16];
    KvStore local; /* client-local ui.* settings */
    CacheEntry cache[64];
    int cache_next;
    int64_t version;
};
void hl_remote_free(struct hl_remote *r) {
    if (!r) return;
    if (r->ssl) {
        SSL_shutdown(r->ssl);
        SSL_free(r->ssl);
    }
    sock_close(r->sock);
    SSL_CTX_free(r->ctx);
    for (int i = 0; i < 64; i++) {
        free(r->cache[i].key);
        free(r->cache[i].resp);
    }
    mutex_destroy(&r->lock);
    free(r);
}
int hl_db_is_remote(hl_db *db) { return db && db->remote ? 1 : 0; }
int hl_net_client_info_get(hl_db *db, hl_net_client_info *out) {
    if (!db || !db->remote || !out) return HL_ERR;
    memset(out, 0, sizeof *out);
    snprintf(out->username, sizeof out->username, "%s", db->remote->username);
    snprintf(out->role, sizeof out->role, "%s", db->remote->role);
    snprintf(out->business_name, sizeof out->business_name, "%s",
             db->remote->business);
    snprintf(out->host, sizeof out->host, "%s", db->remote->host);
    out->port = db->remote->port;
    return HL_OK;
}
static void cache_clear(struct hl_remote *r) {
    for (int i = 0; i < 64; i++) {
        free(r->cache[i].key);
        free(r->cache[i].resp);
        memset(&r->cache[i], 0, sizeof r->cache[i]);
    }
}
/* One RPC round trip. req = method fields; on HL_OK (or a domain
 * error rc) resp_fields holds the response fields (caller frees
 * resp_storage). cacheable reads may be served from the short-TTL
 * cache; mutations invalidate it. */
static int rpc_call(hl_db *db, const char *method, Buf *req, int cacheable,
                    Reader *resp_fields, Buf *resp_storage) {
    struct hl_remote *r = db->remote;
    memset(resp_storage, 0, sizeof *resp_storage);
    memset(resp_fields, 0, sizeof *resp_fields);
    Buf frame = {0};
    buf_str(&frame, method);
    if (req && req->len) buf_put(&frame, req->p, req->len);
    if (frame.oom) { buf_free(&frame); return hl_fail(db, HL_ERR, "out of memory"); }
    mutex_lock(&r->lock);
    int64_t now = now_ms();
    if (cacheable && !r->dead) {
        for (int i = 0; i < 64; i++) {
            CacheEntry *e = &r->cache[i];
            if (e->key && e->expiry > now && e->key_len == frame.len &&
                !memcmp(e->key, frame.p, frame.len)) {
                buf_put(resp_storage, e->resp, e->resp_len);
                resp_fields->p = resp_storage->p;
                resp_fields->len = resp_storage->len;
                buf_free(&frame);
                mutex_unlock(&r->lock);
                return HL_OK;
            }
        }
    }
    if (r->dead) {
        buf_free(&frame);
        mutex_unlock(&r->lock);
        return hl_fail(db, HL_ERR, "connection to host lost");
    }
    int sent = send_frame(r->ssl, FT_RPC, frame.p, frame.len) == 0;
    unsigned char *payload = NULL;
    size_t plen = 0;
    int type = 0;
    int frc = sent ? recv_frame(r->ssl, &type, &payload, &plen,
                                HL_NET_FRAME_MAX)
                   : -1;
    if (frc != 0 || type != FT_RPC_RESP) {
        free(payload);
        r->dead = 1;
        cache_clear(r);
        buf_free(&frame);
        mutex_unlock(&r->lock);
        return hl_fail(db, HL_ERR, cacheable
            ? "connection to host lost"
            : "host connection lost; outcome unknown");
    }
    Reader rd = {payload, plen, 0, 0};
    int rc = (int)rd_i64(&rd);
    char *err = rd_str(&rd);
    int64_t version = rd_i64(&rd);
    if (rd.err) {
        free(err);
        free(payload);
        r->dead = 1;
        cache_clear(r);
        buf_free(&frame);
        mutex_unlock(&r->lock);
        return hl_fail(db, HL_ERR, "malformed host response");
    }
    if (version != r->version) {
        /* Another client (or the host) changed data. */
        r->version = version;
        cache_clear(r);
    }
    size_t fields_len = plen - rd.pos;
    buf_put(resp_storage, payload + rd.pos, fields_len);
    resp_fields->p = resp_storage->p;
    resp_fields->len = resp_storage->len;
    if (rc != HL_OK && rc != HL_OK_DUPLICATE)
        snprintf(db->err, sizeof db->err, "%s", err ? err : "host error");
    if (cacheable && rc == HL_OK) {
        CacheEntry *e = &r->cache[r->cache_next++ % 64];
        free(e->key);
        free(e->resp);
        e->key = frame.p;
        e->key_len = frame.len;
        frame.p = NULL;
        e->resp = malloc(fields_len ? fields_len : 1);
        if (e->resp) memcpy(e->resp, payload + rd.pos, fields_len);
        e->resp_len = fields_len;
        e->expiry = now_ms() + HL_NET_CACHE_TTL_MS;
    } else if (!cacheable) {
        cache_clear(r);
    }
    free(err);
    free(payload);
    buf_free(&frame);
    mutex_unlock(&r->lock);
    return rc;
}

/* Connect TCP+TLS and read the hello. Returns socket/ssl/ctx and the
 * peer fingerprint; caller owns them. No password is sent here. */
static int tls_connect(const char *host, int port, int timeout_ms,
                       hl_sock *sock_out, SSL **ssl_out, SSL_CTX **ctx_out,
                       hl_net_host_info *info, char *err, size_t err_cap) {
    *sock_out = HL_SOCK_INVALID;
    *ssl_out = NULL;
    *ctx_out = NULL;
    memset(info, 0, sizeof *info);
    if (!host || !*host || port <= 0 || port > 65535) {
        if (err && err_cap) snprintf(err, err_cap, "host address required");
        return HL_ERR_VALIDATION;
    }
    if (timeout_ms <= 0) timeout_ms = 8000;
    if (sock_init_once() != 0) {
        if (err && err_cap) snprintf(err, err_cap, "host unreachable");
        return HL_ERR;
    }
    char port_str[16];
    snprintf(port_str, sizeof port_str, "%d", port);
    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host, port_str, &hints, &res) != 0 || !res) {
        if (err && err_cap) snprintf(err, err_cap, "host unreachable");
        if (res) freeaddrinfo(res);
        return HL_ERR;
    }
    hl_sock sock = HL_SOCK_INVALID;
    for (struct addrinfo *ai = res; ai; ai = ai->ai_next) {
        sock = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (sock == HL_SOCK_INVALID) continue;
        sock_timeout(sock, timeout_ms);
#if defined(_WIN32)
        u_long nb = 1;
        ioctlsocket(sock, FIONBIO, &nb);
        int crc = connect(sock, ai->ai_addr, (int)ai->ai_addrlen);
        if (crc != 0 && WSAGetLastError() == WSAEWOULDBLOCK) {
            fd_set wf;
            FD_ZERO(&wf);
            FD_SET(sock, &wf);
            struct timeval tv = {timeout_ms / 1000,
                                 (timeout_ms % 1000) * 1000};
            crc = select(0, NULL, &wf, NULL, &tv) > 0 ? 0 : -1;
            if (crc == 0) {
                int soerr = 0, slen = (int)sizeof soerr;
                getsockopt(sock, SOL_SOCKET, SO_ERROR, (char *)&soerr, &slen);
                if (soerr) crc = -1;
            }
        }
        nb = 0;
        ioctlsocket(sock, FIONBIO, &nb);
#else
        /* Blocking connect with the socket timeouts set above is not
         * bounded on Linux; use a short nonblocking connect. */
        int flags = fcntl(sock, F_GETFL, 0);
        fcntl(sock, F_SETFL, flags | O_NONBLOCK);
        int crc = connect(sock, ai->ai_addr, ai->ai_addrlen);
        if (crc != 0 && errno == EINPROGRESS) {
            fd_set wf;
            FD_ZERO(&wf);
            FD_SET(sock, &wf);
            struct timeval tv = {timeout_ms / 1000,
                                 (timeout_ms % 1000) * 1000};
            crc = select(sock + 1, NULL, &wf, NULL, &tv) > 0 ? 0 : -1;
            if (crc == 0) {
                int soerr = 0;
                socklen_t slen = sizeof soerr;
                getsockopt(sock, SOL_SOCKET, SO_ERROR, &soerr, &slen);
                if (soerr) crc = -1;
            }
        }
        fcntl(sock, F_SETFL, flags);
#endif
        if (crc == 0) break;
        sock_close(sock);
        sock = HL_SOCK_INVALID;
    }
    freeaddrinfo(res);
    if (sock == HL_SOCK_INVALID) {
        if (err && err_cap) snprintf(err, err_cap, "host unreachable");
        return HL_ERR;
    }
    sock_timeout(sock, timeout_ms);
    SSL_CTX *ctx = client_ctx();
    SSL *ssl = ctx ? SSL_new(ctx) : NULL;
    if (!ssl) {
        sock_close(sock);
        SSL_CTX_free(ctx);
        if (err && err_cap) snprintf(err, err_cap, "host unreachable");
        return HL_ERR;
    }
    SSL_set_fd(ssl, (int)sock);
    if (SSL_connect(ssl) != 1) {
        SSL_free(ssl);
        sock_close(sock);
        SSL_CTX_free(ctx);
        if (err && err_cap) snprintf(err, err_cap, "host unreachable");
        return HL_ERR;
    }
    X509 *peer = SSL_get_peer_certificate(ssl);
    if (!peer) {
        SSL_free(ssl);
        sock_close(sock);
        SSL_CTX_free(ctx);
        if (err && err_cap) snprintf(err, err_cap, "host unreachable");
        return HL_ERR;
    }
    fingerprint_of(peer, info->fingerprint, sizeof info->fingerprint);
    X509_free(peer);
    int type = 0;
    unsigned char *payload = NULL;
    size_t plen = 0;
    if (recv_frame(ssl, &type, &payload, &plen, HL_NET_REQ_MAX) != 0 ||
        type != FT_HELLO) {
        free(payload);
        SSL_free(ssl);
        sock_close(sock);
        SSL_CTX_free(ctx);
        if (err && err_cap) snprintf(err, err_cap, "host unreachable");
        return HL_ERR;
    }
    Reader rd = {payload, plen, 0, 0};
    info->protocol = (int)rd_i64(&rd);
    rd_str_into(&rd, info->business_name, sizeof info->business_name);
    free(payload);
    if (rd.err || info->protocol != HL_NET_PROTOCOL) {
        SSL_free(ssl);
        sock_close(sock);
        SSL_CTX_free(ctx);
        if (err && err_cap) snprintf(err, err_cap, "host unreachable");
        return HL_ERR;
    }
    *sock_out = sock;
    *ssl_out = ssl;
    *ctx_out = ctx;
    return HL_OK;
}
int hl_net_probe(const char *host, int port, int timeout_ms,
                 hl_net_host_info *out, char *err, size_t err_cap) {
    hl_sock sock;
    SSL *ssl;
    SSL_CTX *ctx;
    hl_net_host_info info;
    int rc = tls_connect(host, port, timeout_ms, &sock, &ssl, &ctx, &info,
                         err, err_cap);
    if (rc != HL_OK) return rc;
    if (out) *out = info;
    SSL_shutdown(ssl);
    SSL_free(ssl);
    sock_close(sock);
    SSL_CTX_free(ctx);
    return HL_OK;
}
static int fingerprint_equal(const char *a, const char *b) {
    /* Compare ignoring separators/case. */
    while (*a && *b) {
        while (*a == ':' || *a == ' ' || *a == '-') a++;
        while (*b == ':' || *b == ' ' || *b == '-') b++;
        if (!*a || !*b) break;
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b))
            return 0;
        a++; b++;
    }
    while (*a == ':' || *a == ' ' || *a == '-') a++;
    while (*b == ':' || *b == ' ' || *b == '-') b++;
    return *a == 0 && *b == 0;
}
int hl_net_connect(const hl_net_connect_opts *opts, hl_db **out,
                   char *err, size_t err_cap) {
    if (out) *out = NULL;
    if (!opts || !out || !opts->username || !*opts->username ||
        !opts->password || !*opts->password) {
        if (err && err_cap) snprintf(err, err_cap, "invalid credentials");
        return HL_ERR_VALIDATION;
    }
    if (!opts->expected_fingerprint || !*opts->expected_fingerprint) {
        if (err && err_cap) snprintf(err, err_cap, "fingerprint mismatch");
        return HL_ERR_VALIDATION;
    }
    hl_sock sock;
    SSL *ssl;
    SSL_CTX *ctx;
    hl_net_host_info info;
    int timeout = opts->timeout_ms > 0 ? opts->timeout_ms : 8000;
    int rc = tls_connect(opts->host, opts->port, timeout, &sock, &ssl, &ctx,
                         &info, err, err_cap);
    if (rc != HL_OK) return rc;
    /* Pinning check happens before the password leaves this machine. */
    if (!fingerprint_equal(info.fingerprint, opts->expected_fingerprint)) {
        SSL_shutdown(ssl);
        SSL_free(ssl);
        sock_close(sock);
        SSL_CTX_free(ctx);
        if (err && err_cap) snprintf(err, err_cap, "fingerprint mismatch");
        return HL_ERR_VALIDATION;
    }
    Buf login = {0};
    buf_str(&login, opts->username);
    buf_str(&login, opts->password);
    buf_str(&login, opts->device_name ? opts->device_name : "");
    int sent = !login.oom &&
               send_frame(ssl, FT_LOGIN, login.p, login.len) == 0;
    if (login.p) wipe_mem(login.p, login.len);
    buf_free(&login);
    int type = 0;
    unsigned char *payload = NULL;
    size_t plen = 0;
    if (!sent || recv_frame(ssl, &type, &payload, &plen, HL_NET_REQ_MAX) != 0 ||
        type != FT_LOGIN_RESP) {
        free(payload);
        SSL_free(ssl);
        sock_close(sock);
        SSL_CTX_free(ctx);
        if (err && err_cap) snprintf(err, err_cap, "host unreachable");
        return HL_ERR;
    }
    Reader rd = {payload, plen, 0, 0};
    int lrc = (int)rd_i64(&rd);
    char *lerr = rd_str(&rd);
    char username[128] = "", role[32] = "", business[128] = "";
    rd_str_into(&rd, username, sizeof username);
    rd_str_into(&rd, role, sizeof role);
    rd_str_into(&rd, business, sizeof business);
    int lic_state = 0, lic_can_write = 0, lic_days = 0;
    int64_t lic_expires = 0;
    char lic_plan[64] = "", lic_kind[16] = "";
    if (!rd.err && rd.pos < rd.len) {
        lic_state = (int)rd_i64(&rd);
        lic_can_write = (int)rd_i64(&rd);
        lic_days = (int)rd_i64(&rd);
        lic_expires = rd_i64(&rd);
        rd_str_into(&rd, lic_plan, sizeof lic_plan);
        rd_str_into(&rd, lic_kind, sizeof lic_kind);
        if (rd.err) { lic_state = 0; lic_can_write = 0; rd.err = 0; }
    }
    if (rd.err || lrc != HL_OK) {
        if (err && err_cap)
            snprintf(err, err_cap, "%s",
                     lerr && *lerr ? lerr : "invalid credentials");
        free(lerr);
        free(payload);
        SSL_shutdown(ssl);
        SSL_free(ssl);
        sock_close(sock);
        SSL_CTX_free(ctx);
        return lrc != HL_OK ? lrc : HL_ERR;
    }
    free(lerr);
    free(payload);
    /* Steady-state timeout: generous for PDF generation on host. */
    sock_timeout(sock, 60000);
    hl_db *db = calloc(1, sizeof *db);
    struct hl_remote *r = calloc(1, sizeof *r);
    if (!db || !r) {
        free(db); free(r);
        SSL_free(ssl); sock_close(sock); SSL_CTX_free(ctx);
        if (err && err_cap) snprintf(err, err_cap, "out of memory");
        return HL_ERR;
    }
    r->ssl = ssl;
    r->ctx = ctx;
    r->sock = sock;
    mutex_init(&r->lock);
    snprintf(r->host, sizeof r->host, "%s", opts->host);
    r->port = opts->port;
    snprintf(r->username, sizeof r->username, "%s", username);
    snprintf(r->role, sizeof r->role, "%s", role);
    snprintf(r->business, sizeof r->business, "%s",
             business[0] ? business : info.business_name);
    r->lic_state = lic_state;
    r->lic_can_write = lic_can_write;
    r->lic_days_left = lic_days;
    r->lic_expires = lic_expires;
    snprintf(r->lic_plan, sizeof r->lic_plan, "%s", lic_plan);
    snprintf(r->lic_kind, sizeof r->lic_kind, "%s", lic_kind);
    kv_load(&r->local, opts->local_settings_path);
    db->remote = r;
    *out = db;
    return HL_OK;
}

/* ---------- host server ---------- */
/* Only unauthenticated handshakes are bounded, as a DoS guard.
 * Authenticated clients have no artificial product limit. */
#define HL_NET_MAX_PENDING 128
typedef struct {
    int finished;
    int64_t id;
    hl_sock sock;
    int authenticated;
    int kicked;
    char username[128], device[128], ip[64], since[32];
    char pw_hash[256]; /* verifier snapshot; change => disconnect */
    HlThread thread;
    int thread_started;
    int thread_ready; /* handle stored; safe to join/prune */
} ClientSlot;
struct hl_net_server {
    hl_sock listen_sock;
    SSL_CTX *ctx;
    char db_path[1024];
    char fingerprint[96];
    int port;
    volatile int stopping;
    HlThread accept_thread;
    HlMutex lock;       /* client slots */
    HlMutex write_lock; /* serialize mutations */
    ClientSlot **slots; /* dynamic: authenticated clients unlimited */
    int slot_count;
    int slot_cap;
    int64_t next_id;
    int64_t version;
};
typedef struct {
    hl_net_server *server;
    ClientSlot *slot;
} ClientArg;
static int dispatch_rpc(hl_net_server *server, hl_db *db,
                        const char *username, const char *role,
                        const unsigned char *payload, size_t plen,
                        Buf *resp_fields, int *is_mutation);

static void audit_net(hl_db *db, const char *actor, const char *action,
                      const char *detail) {
    char saved[256], actor_copy[256];
    strncpy(saved, db->actor, sizeof saved - 1);
    saved[sizeof saved - 1] = 0;
    strncpy(actor_copy, actor, sizeof actor_copy - 1);
    actor_copy[sizeof actor_copy - 1] = 0;
    memcpy(db->actor, actor_copy, sizeof db->actor);
    hl_audit(db, action, 0, detail);
    snprintf(db->actor, sizeof db->actor, "%s", saved);
}
#if defined(_WIN32)
static DWORD WINAPI client_thread(void *argp)
#else
static void *client_thread(void *argp)
#endif
{
    ClientArg *arg = argp;
    hl_net_server *server = arg->server;
    ClientSlot *slot = arg->slot;
    free(arg);
    mutex_lock(&server->lock);
    hl_sock sock = slot->sock;
    char ip[64];
    snprintf(ip, sizeof ip, "%s", slot->ip);
    mutex_unlock(&server->lock);

    char err[256] = "";
    hl_db *db = hl_open(server->db_path, err, sizeof err);
    SSL *ssl = SSL_new(server->ctx);
    if (!db || !ssl) goto done;
    SSL_set_fd(ssl, (int)sock);
    sock_timeout(sock, 20000);
    if (SSL_accept(ssl) != 1) goto done;
    {
        /* Hello: protocol + business name (no data, no secrets). */
        char business[128] = "";
        hl_local_get_setting(db, "business_name", business, sizeof business);
        Buf hello = {0};
        buf_i64(&hello, HL_NET_PROTOCOL);
        buf_str(&hello, business);
        int ok = !hello.oom &&
                 send_frame(ssl, FT_HELLO, hello.p, hello.len) == 0;
        buf_free(&hello);
        if (!ok) goto done;
    }
    int type = 0;
    unsigned char *payload = NULL;
    size_t plen = 0;
    if (recv_frame(ssl, &type, &payload, &plen, HL_NET_REQ_MAX) != 0 ||
        type != FT_LOGIN) {
        free(payload);
        goto done;
    }
    char username[128] = "", role[32] = "", device[128] = "";
    {
        Reader rd = {payload, plen, 0, 0};
        char *u = rd_str(&rd);
        char *p = rd_str(&rd);
        char *d = rd_str(&rd);
        if (payload) wipe_mem(payload, plen);
        free(payload);
        payload = NULL;
        int wait = 0;
        int lrc = HL_ERR_VALIDATION;
        if (!rd.err && u && p) {
            /* Serialize auth so throttling counters stay consistent. */
            mutex_lock(&server->write_lock);
            lrc = hl_net_authenticate(db, u, p, role, sizeof role,
                                      username, sizeof username, &wait);
            mutex_unlock(&server->write_lock);
        }
        if (d) snprintf(device, sizeof device, "%s", d);
        /* Device name is display-only; strip controls, cap length. */
        for (char *c = device; *c; c++)
            if ((unsigned char)*c < 0x20) *c = ' ';
        device[63] = 0;
        if (lrc == HL_OK) {
            /* No artificial authenticated-client limit. */
            mutex_lock(&server->lock);
            {
                slot->authenticated = 1;
                snprintf(slot->username, sizeof slot->username, "%s", username);
                snprintf(slot->device, sizeof slot->device, "%s",
                         device[0] ? device : "—");
                time_t t = time(NULL);
                struct tm tmv;
                hl_plat_localtime(&t, &tmv);
                strftime(slot->since, sizeof slot->since, "%H:%M:%S", &tmv);
                /* Snapshot password verifier to detect changes. */
                sqlite3_stmt *st = hl_prep(db,
                    "SELECT password_hash FROM users WHERE username=?1");
                if (st) {
                    sqlite3_bind_text(st, 1, username, -1, SQLITE_TRANSIENT);
                    if (sqlite3_step(st) == SQLITE_ROW) {
                        const unsigned char *h = sqlite3_column_text(st, 0);
                        snprintf(slot->pw_hash, sizeof slot->pw_hash, "%s",
                                 h ? (const char *)h : "");
                    }
                    sqlite3_finalize(st);
                }
            }
            mutex_unlock(&server->lock);
        }
        char business[128] = "";
        hl_local_get_setting(db, "business_name", business, sizeof business);
        Buf resp = {0};
        buf_i64(&resp, lrc);
        buf_str(&resp, lrc == HL_OK ? "" :
                (db->err[0] ? db->err : "invalid credentials"));
        buf_str(&resp, username);
        buf_str(&resp, role);
        buf_str(&resp, business);
        {
            hl_license_status ls;
            hl_license_status_get(db, &ls);
            buf_i64(&resp, ls.state);
            buf_i64(&resp, ls.can_write);
            buf_i64(&resp, ls.days_left);
            buf_i64(&resp, ls.expires_at);
            buf_str(&resp, ls.plan);
            buf_str(&resp, ls.kind);
        }
        int ok = !resp.oom &&
                 send_frame(ssl, FT_LOGIN_RESP, resp.p, resp.len) == 0;
        buf_free(&resp);
        if (p) { wipe_mem(p, strlen(p)); }
        if (lrc != HL_OK || !ok) {
            char actor[256], detail[256];
            snprintf(actor, sizeof actor, "network@%s", ip);
            snprintf(detail, sizeof detail, "user=%s", u ? u : "?");
            audit_net(db, actor, "ورود شبکه‌ای ناموفق", detail);
            free(u); free(p); free(d);
            goto done;
        }
        free(u); free(p); free(d);
    }
    snprintf(db->actor, sizeof db->actor, "%.100s@%.60s (%.60s)", username,
             device[0] ? device : "—", ip);
    audit_net(db, db->actor, "ورود شبکه‌ای", role);
    sock_timeout(sock, 120000);
    int malformed = 0;
    for (;;) {
        mutex_lock(&server->lock);
        int kicked = slot->kicked || server->stopping;
        mutex_unlock(&server->lock);
        if (kicked) break;
        payload = NULL;
        plen = 0;
        int frc = recv_frame(ssl, &type, &payload, &plen, HL_NET_REQ_MAX);
        if (frc == -2) {
            /* Oversized/malformed frame: drop the connection. */
            free(payload);
            break;
        }
        if (frc != 0) { free(payload); break; }
        if (type != FT_RPC) {
            free(payload);
            if (++malformed > 10) break;
            continue;
        }
        /* Re-check account state/role/verifier on every call so
         * deactivation, role change, or password change takes
         * effect immediately. */
        char cur_role[32] = "", cur_hash[256] = "";
        int active = 0;
        {
            sqlite3_stmt *st = hl_prep(db,
                "SELECT role,active,password_hash FROM users WHERE username=?1");
            if (st) {
                sqlite3_bind_text(st, 1, username, -1, SQLITE_TRANSIENT);
                if (sqlite3_step(st) == SQLITE_ROW) {
                    const unsigned char *a = sqlite3_column_text(st, 0);
                    const unsigned char *h = sqlite3_column_text(st, 2);
                    snprintf(cur_role, sizeof cur_role, "%s",
                             a ? (const char *)a : "");
                    active = sqlite3_column_int(st, 1);
                    snprintf(cur_hash, sizeof cur_hash, "%s",
                             h ? (const char *)h : "");
                }
                sqlite3_finalize(st);
            }
        }
        mutex_lock(&server->lock);
        int hash_changed = strcmp(cur_hash, slot->pw_hash) != 0;
        mutex_unlock(&server->lock);
        if (!active || !cur_hash[0] || hash_changed) {
            free(payload);
            break;
        }
        snprintf(role, sizeof role, "%s", cur_role[0] ? cur_role : "viewer");
        Buf fields = {0};
        int is_mutation = 0;
        int rc = dispatch_rpc(server, db, username, role, payload, plen,
                              &fields, &is_mutation);
        free(payload);
        mutex_lock(&server->lock);
        int64_t version = server->version;
        mutex_unlock(&server->lock);
        Buf resp = {0};
        buf_i64(&resp, rc);
        buf_str(&resp, rc == HL_OK || rc == HL_OK_DUPLICATE ? "" : db->err);
        buf_i64(&resp, version);
        if (fields.len) buf_put(&resp, fields.p, fields.len);
        buf_free(&fields);
        int ok = !resp.oom && !fields.oom &&
                 send_frame(ssl, FT_RPC_RESP, resp.p, resp.len) == 0;
        buf_free(&resp);
        if (!ok) break;
    }
    audit_net(db, db->actor, "قطع اتصال شبکه‌ای", role);
done:
    if (ssl) {
        SSL_shutdown(ssl);
        SSL_free(ssl);
    }
    if (db) hl_close(db);
    mutex_lock(&server->lock);
    slot->finished = 1;
    slot->authenticated = 0;
    slot->kicked = 0;
    slot->sock = HL_SOCK_INVALID;
    slot->username[0] = 0;
    mutex_unlock(&server->lock);
    sock_close(sock);
#if defined(_WIN32)
    return 0;
#else
    return NULL;
#endif
}
/* Remove finished client slots (joining their threads) so a long-
 * running host does not accumulate them. Authenticated clients are
 * never capped; this only reclaims completed connections. */
static void prune_finished_clients(hl_net_server *server) {
    for (;;) {
        ClientSlot *dead = NULL;
        mutex_lock(&server->lock);
        for (int i = 0; i < server->slot_count; i++) {
            if (server->slots[i]->finished &&
                server->slots[i]->thread_ready) {
                dead = server->slots[i];
                memmove(&server->slots[i], &server->slots[i + 1],
                        (size_t)(server->slot_count - i - 1) *
                            sizeof *server->slots);
                server->slot_count--;
                break;
            }
        }
        mutex_unlock(&server->lock);
        if (!dead) return;
        if (dead->thread_started) thread_join(dead->thread);
        free(dead);
    }
}
#if defined(_WIN32)
static DWORD WINAPI accept_thread(void *argp)
#else
static void *accept_thread(void *argp)
#endif
{
    hl_net_server *server = argp;
    while (!server->stopping) {
        struct sockaddr_storage ss;
#if defined(_WIN32)
        int len = (int)sizeof ss;
#else
        socklen_t len = sizeof ss;
#endif
        hl_sock sock = accept(server->listen_sock,
                              (struct sockaddr *)&ss, &len);
        if (sock == HL_SOCK_INVALID) {
            if (server->stopping) break;
            continue;
        }
        prune_finished_clients(server);
        ClientSlot *slot = calloc(1, sizeof *slot);
        ClientArg *arg = malloc(sizeof *arg);
        if (!slot || !arg) {
            free(slot);
            free(arg);
            sock_close(sock);
            continue;
        }
        slot->sock = sock;
        sock_peer_ip(sock, slot->ip, sizeof slot->ip);
        mutex_lock(&server->lock);
        int pending = 0;
        for (int i = 0; i < server->slot_count; i++)
            if (!server->slots[i]->finished &&
                !server->slots[i]->authenticated)
                pending++;
        int admit = pending < HL_NET_MAX_PENDING;
        if (admit && server->slot_count == server->slot_cap) {
            int cap = server->slot_cap ? server->slot_cap * 2 : 16;
            ClientSlot **grown =
                realloc(server->slots, (size_t)cap * sizeof *grown);
            if (grown) {
                server->slots = grown;
                server->slot_cap = cap;
            } else {
                admit = 0; /* out of memory: host resource bound */
            }
        }
        if (admit) {
            slot->id = ++server->next_id;
            server->slots[server->slot_count++] = slot;
        }
        mutex_unlock(&server->lock);
        if (!admit) {
            /* Too many unauthenticated handshakes (DoS guard), or OOM.
             * Authenticated clients are not limited. */
            free(slot);
            free(arg);
            sock_close(sock);
            continue;
        }
        arg->server = server;
        arg->slot = slot;
        HlThread th;
        if (thread_start(&th, client_thread, arg) != 0) {
            free(arg);
            mutex_lock(&server->lock);
            slot->finished = 1;
            slot->thread_ready = 1;
            mutex_unlock(&server->lock);
            sock_close(sock);
            continue;
        }
        mutex_lock(&server->lock);
        slot->thread = th;
        slot->thread_started = 1;
        slot->thread_ready = 1;
        mutex_unlock(&server->lock);
    }
#if defined(_WIN32)
    return 0;
#else
    return NULL;
#endif
}
int hl_net_server_start(const hl_net_server_opts *opts,
                        hl_net_server **out, char *err, size_t err_cap) {
    if (out) *out = NULL;
    if (!opts || !out || !opts->db_path || !opts->cert_dir) {
        if (err && err_cap) snprintf(err, err_cap, "host settings required");
        return HL_ERR_VALIDATION;
    }
    int port = opts->port > 0 ? opts->port : HL_NET_DEFAULT_PORT;
    if (port > 65535) {
        if (err && err_cap) snprintf(err, err_cap, "invalid port");
        return HL_ERR_VALIDATION;
    }
    if (sock_init_once() != 0) {
        if (err && err_cap) snprintf(err, err_cap, "host unreachable");
        return HL_ERR;
    }
    hl_net_server *server = calloc(1, sizeof *server);
    if (!server) return HL_ERR;
    server->listen_sock = HL_SOCK_INVALID;
    mutex_init(&server->lock);
    mutex_init(&server->write_lock);
    snprintf(server->db_path, sizeof server->db_path, "%s", opts->db_path);
    server->port = port;
    if (ensure_cert(opts->cert_dir, server->fingerprint,
                    sizeof server->fingerprint, err, err_cap) != 0) {
        mutex_destroy(&server->lock);
        mutex_destroy(&server->write_lock);
        free(server);
        return HL_ERR;
    }
    server->ctx = server_ctx(opts->cert_dir, err, err_cap);
    if (!server->ctx) {
        mutex_destroy(&server->lock);
        mutex_destroy(&server->write_lock);
        free(server);
        return HL_ERR;
    }
    /* Dual-stack listen (IPv6 + IPv4-mapped), IPv4 fallback. */
    hl_sock ls = socket(AF_INET6, SOCK_STREAM, 0);
    int bound = 0;
    if (ls != HL_SOCK_INVALID) {
        int one = 1, zero = 0;
        setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, (const char *)&one, sizeof one);
        setsockopt(ls, IPPROTO_IPV6, IPV6_V6ONLY, (const char *)&zero, sizeof zero);
        struct sockaddr_in6 addr;
        memset(&addr, 0, sizeof addr);
        addr.sin6_family = AF_INET6;
        addr.sin6_addr = in6addr_any;
        addr.sin6_port = htons((unsigned short)port);
        bound = bind(ls, (struct sockaddr *)&addr, sizeof addr) == 0 &&
                listen(ls, 128) == 0;
        if (!bound) { sock_close(ls); ls = HL_SOCK_INVALID; }
    }
    if (!bound) {
        ls = socket(AF_INET, SOCK_STREAM, 0);
        if (ls != HL_SOCK_INVALID) {
            int one = 1;
            setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, (const char *)&one,
                       sizeof one);
            struct sockaddr_in addr;
            memset(&addr, 0, sizeof addr);
            addr.sin_family = AF_INET;
            addr.sin_addr.s_addr = htonl(INADDR_ANY);
            addr.sin_port = htons((unsigned short)port);
            bound = bind(ls, (struct sockaddr *)&addr, sizeof addr) == 0 &&
                    listen(ls, 128) == 0;
            if (!bound) { sock_close(ls); ls = HL_SOCK_INVALID; }
        }
    }
    if (!bound) {
        if (err && err_cap)
            snprintf(err, err_cap, "host port in use or unavailable");
        SSL_CTX_free(server->ctx);
        mutex_destroy(&server->lock);
        mutex_destroy(&server->write_lock);
        free(server);
        return HL_ERR;
    }
    server->listen_sock = ls;
    if (thread_start(&server->accept_thread, accept_thread, server) != 0) {
        sock_close(ls);
        SSL_CTX_free(server->ctx);
        mutex_destroy(&server->lock);
        mutex_destroy(&server->write_lock);
        free(server);
        if (err && err_cap) snprintf(err, err_cap, "host unreachable");
        return HL_ERR;
    }
    *out = server;
    return HL_OK;
}
void hl_net_server_stop(hl_net_server *server) {
    if (!server) return;
    server->stopping = 1;
    sock_shutdown(server->listen_sock);
    sock_close(server->listen_sock);
    thread_join(server->accept_thread);
    /* Kick every client (no product limit) and join their threads. */
    mutex_lock(&server->lock);
    int count = server->slot_count;
    ClientSlot **slots = server->slots;
    server->slots = NULL;
    server->slot_count = 0;
    server->slot_cap = 0;
    for (int i = 0; i < count; i++) {
        if (!slots[i]->finished) {
            slots[i]->kicked = 1;
            sock_shutdown(slots[i]->sock);
        }
    }
    mutex_unlock(&server->lock);
    for (int i = 0; i < count; i++) {
        if (slots[i]->thread_started) thread_join(slots[i]->thread);
        free(slots[i]);
    }
    free(slots);
    SSL_CTX_free(server->ctx);
    mutex_destroy(&server->lock);
    mutex_destroy(&server->write_lock);
    free(server);
}
int hl_net_server_port(hl_net_server *server) {
    return server ? server->port : 0;
}
int hl_net_server_fingerprint(hl_net_server *server, char *buf, size_t cap) {
    if (!server || !buf || !cap) return HL_ERR;
    snprintf(buf, cap, "%s", server->fingerprint);
    return HL_OK;
}
int hl_net_server_clients(hl_net_server *server, hl_net_client_entry *out,
                          int cap, int *count) {
    int filled = 0, total = 0;
    if (count) *count = 0;
    if (!server || !out || cap <= 0) return HL_ERR_VALIDATION;
    mutex_lock(&server->lock);
    for (int i = 0; i < server->slot_count; i++) {
        ClientSlot *s = server->slots[i];
        if (s->finished || !s->authenticated) continue;
        total++;
        if (filled >= cap) continue;
        memset(&out[filled], 0, sizeof out[filled]);
        out[filled].id = s->id;
        snprintf(out[filled].username, sizeof out[filled].username, "%s",
                 s->username);
        snprintf(out[filled].device, sizeof out[filled].device, "%s",
                 s->device);
        snprintf(out[filled].ip, sizeof out[filled].ip, "%s", s->ip);
        snprintf(out[filled].since, sizeof out[filled].since, "%s", s->since);
        filled++;
    }
    mutex_unlock(&server->lock);
    if (count) *count = total;
    return HL_OK;
}
int hl_net_server_disconnect(hl_net_server *server, int64_t client_id) {
    if (!server) return HL_ERR;
    int found = 0;
    mutex_lock(&server->lock);
    for (int i = 0; i < server->slot_count; i++) {
        ClientSlot *s = server->slots[i];
        if (!s->finished && s->id == client_id) {
            s->kicked = 1;
            sock_shutdown(s->sock);
            found = 1;
        }
    }
    mutex_unlock(&server->lock);
    return found ? HL_OK : HL_ERR_NOT_FOUND;
}

int hl_net_license_status(hl_db *db, hl_license_status *out) {
    if (!db || !db->remote || !out) return HL_ERR;
    memset(out, 0, sizeof *out);
    out->state = db->remote->lic_state;
    out->can_write = db->remote->lic_can_write;
    out->days_left = db->remote->lic_days_left;
    out->expires_at = db->remote->lic_expires;
    snprintf(out->plan, sizeof out->plan, "%s", db->remote->lic_plan);
    snprintf(out->kind, sizeof out->kind, "%s", db->remote->lic_kind);
    snprintf(out->endpoint, sizeof out->endpoint, "%s",
             HL_LICENSE_DEFAULT_ENDPOINT);
    snprintf(out->detail, sizeof out->detail,
             out->can_write ? "host license active"
                            : "host license expired or not activated: "
                              "read-only; buy Helium and activate on host");
    if (out->can_write && out->expires_at > 0 &&
        (int64_t)time(NULL) >= out->expires_at) {
        out->can_write = 0;
        out->days_left = 0;
        out->state = HL_LIC_EXPIRED;
    }
    return HL_OK;
}
int hl_net_license_notifications(hl_db *db, hl_server_notification *out,
                                 int cap, int *count, int *unread) {
    if (!db || !db->remote) return HL_ERR;
    Buf req = {0};
    Reader resp;
    Buf storage;
    int rc = rpc_call(db, "license_notifications", &req, 1, &resp,
                      &storage);
    buf_free(&req);
    if (rc != HL_OK) { buf_free(&storage); return rc; }
    int n = (int)rd_i64(&resp);
    int un = (int)rd_i64(&resp);
    if (resp.err || n < 0 || n > 64) { buf_free(&storage); return HL_ERR; }
    int fill = n < cap ? n : cap;
    for (int i = 0; i < n; i++) {
        hl_server_notification note;
        memset(&note, 0, sizeof note);
        rd_str_into(&resp, note.id, sizeof note.id);
        rd_str_into(&resp, note.title, sizeof note.title);
        rd_str_into(&resp, note.body, sizeof note.body);
        rd_str_into(&resp, note.url, sizeof note.url);
        note.created_at = rd_i64(&resp);
        note.read = (int)rd_i64(&resp);
        if (i < fill && out) out[i] = note;
    }
    if (count) *count = fill;
    if (unread) *unread = un;
    buf_free(&storage);
    return resp.err ? HL_ERR : HL_OK;
}

/* ---------- RPC dispatch (host side) ---------- */
enum { PERM_READ = 0, PERM_WRITE = 1, PERM_ADMIN = 2, PERM_SELF = 3 };
static const struct { const char *name; int perm; } METHODS[] = {
    {"is_configured", PERM_READ}, {"session_get", PERM_READ},
    {"get_setting", PERM_READ}, {"first_id", PERM_READ},
    {"contact_balance", PERM_READ}, {"stock", PERM_READ},
    {"net_sales", PERM_READ}, {"cogs", PERM_READ},
    {"journals_balanced", PERM_READ}, {"dashboard", PERM_READ},
    {"chart", PERM_READ}, {"dashboard_home", PERM_READ}, {"route_table", PERM_READ},
    {"report_table", PERM_READ}, {"latest_invoice", PERM_READ},
    {"list_products", PERM_READ}, {"list_contacts", PERM_READ},
    {"list_warehouses", PERM_READ}, {"list_cash", PERM_READ},
    {"find_contact_code", PERM_READ}, {"find_product_sku", PERM_READ},
    {"product_by_barcode", PERM_READ},
    {"find_document_number", PERM_READ}, {"find_cheque_number", PERM_READ},
    {"find_cash_name", PERM_READ}, {"find_warehouse_code", PERM_READ},
    {"find_account_code", PERM_READ}, {"find_product_name", PERM_READ},
    {"find_journal_number", PERM_READ},
    {"contact_documents", PERM_READ}, {"journal_lines", PERM_READ},
    {"stock_ledger", PERM_READ}, {"contact_ledger", PERM_READ},
    {"document_lines", PERM_READ}, {"document_info", PERM_READ},
    {"document_line_discount", PERM_READ},
    {"search", PERM_READ}, {"notifications", PERM_READ},
    {"user_role", PERM_READ}, {"user_has_password", PERM_READ},
    {"user_protection", PERM_READ}, {"list_users", PERM_READ},
    {"list_assignable_users", PERM_READ}, {"current_user", PERM_READ},
    {"user_profile", PERM_READ}, {"list_user_profiles", PERM_READ},
    {"user_timeline", PERM_READ}, {"buyer_profile", PERM_READ},
    {"buyer_timeline", PERM_READ}, {"contact_details", PERM_READ},
    {"document_payments", PERM_READ},
    {"attachment_list", PERM_READ}, {"attachment_get", PERM_READ},
    {"startup_state", PERM_READ}, {"license_notifications", PERM_READ},
    {"export_invoice_pdf", PERM_READ}, {"export_report_pdf", PERM_READ},
    {"create_contact", PERM_WRITE}, {"create_product", PERM_WRITE},
    {"create_warehouse", PERM_WRITE}, {"create_cash", PERM_WRITE},
    {"set_setting", PERM_WRITE}, {"post_invoice", PERM_WRITE},
    {"create_draft", PERM_WRITE}, {"post_payment", PERM_WRITE},
    {"post_expense", PERM_WRITE}, {"cash_transfer", PERM_WRITE},
    {"stock_adjust", PERM_WRITE}, {"opening_stock", PERM_WRITE},
    {"stock_transfer", PERM_WRITE}, {"create_cheque", PERM_WRITE},
    {"settle_cheque", PERM_WRITE}, {"manual_journal", PERM_WRITE},
    {"void_document", PERM_WRITE}, {"set_contact_archived", PERM_WRITE},
    {"set_product_active", PERM_WRITE}, {"update_contact", PERM_WRITE},
    {"update_product", PERM_WRITE}, {"set_product_barcode", PERM_WRITE},
    {"duplicate_document", PERM_WRITE},
    {"delete_draft", PERM_WRITE}, {"create_account", PERM_WRITE},
    {"contact_details_update", PERM_WRITE},
    {"attachment_add", PERM_WRITE}, {"attachment_delete", PERM_WRITE},
    {"opening_balance", PERM_ADMIN}, {"close_fiscal", PERM_ADMIN},
    {"create_user", PERM_ADMIN}, {"set_user_password", PERM_ADMIN},
    {"credential_commit", PERM_ADMIN},
    {"authenticate", PERM_SELF}, {"verify_password", PERM_SELF},
    {"password_change", PERM_SELF}, {"auth_grant", PERM_SELF},
    {"password_remove", PERM_SELF}, {"recovery_replace", PERM_SELF},
    {"auth_throttle_wait", PERM_SELF},
    {NULL, 0}
};
static void enc_table(Buf *b, const hl_table *t) {
    buf_i64(b, t->cols);
    buf_i64(b, t->rows);
    for (int i = 0; i < t->cols * t->rows; i++)
        buf_str(b, t->cells[i]);
}
static void enc_named(Buf *b, const hl_named *items, int n) {
    buf_i64(b, n);
    for (int i = 0; i < n; i++) {
        buf_i64(b, items[i].id);
        buf_str(b, items[i].name);
        buf_str(b, items[i].sub);
        buf_i64(b, items[i].balance);
        buf_i64(b, items[i].archived);
    }
}

static void enc_profile(Buf *b, const hl_user_profile *p) {
    buf_i64(b, p->id);
    buf_str(b, p->username);
    buf_str(b, p->display_name);
    buf_str(b, p->role);
    buf_i64(b, p->active);
    buf_i64(b, p->protected_account);
    buf_i64(b, p->invoice_count);
    buf_i64(b, p->receipt_count);
    buf_i64(b, p->payment_count);
    buf_i64(b, p->return_count);
    buf_i64(b, p->standalone_count);
    buf_i64(b, p->invoice_total);
    buf_i64(b, p->receipt_total);
    buf_i64(b, p->payment_total);
    buf_i64(b, p->open_amount);
}
static void enc_profile_event(Buf *b, const hl_profile_event *e) {
    buf_i64(b, e->type);
    buf_i64(b, e->document_id);
    buf_i64(b, e->related_document_id);
    buf_i64(b, e->kind);
    buf_i64(b, e->is_receipt);
    buf_str(b, e->number);
    buf_str(b, e->contact);
    buf_str(b, e->cash_account);
    buf_str(b, e->status);
    buf_i64(b, e->created_by_user_id);
    buf_i64(b, e->assigned_user_id);
    buf_str(b, e->created_by);
    buf_str(b, e->assigned_to);
    buf_i64(b, e->total);
    buf_i64(b, e->amount);
    buf_i64(b, e->remaining);
    buf_i64(b, e->paid);
    buf_str(b, e->created_at);
    buf_str(b, e->created_at_jalali);
    buf_i64(b, e->item_count);
    buf_i64(b, e->payment_count);
    buf_i64(b, e->attachment_count);
    buf_i64(b, e->first_attachment_id);
}
static void enc_buyer_profile(Buf *b, const hl_buyer_profile *p) {
    buf_i64(b, p->id);
    buf_str(b, p->code); buf_str(b, p->name); buf_str(b, p->company);
    buf_str(b, p->kind); buf_str(b, p->phone); buf_str(b, p->mobile);
    buf_str(b, p->national_id); buf_str(b, p->tax_id);
    buf_str(b, p->address);
    buf_i64(b, p->archived); buf_i64(b, p->balance);
    buf_i64(b, p->invoice_count); buf_i64(b, p->payment_count);
    buf_i64(b, p->return_count); buf_i64(b, p->standalone_count);
    buf_i64(b, p->attachment_count);
    buf_i64(b, p->invoiced_total); buf_i64(b, p->paid_total);
    buf_i64(b, p->standalone_total); buf_i64(b, p->returns_total);
    buf_i64(b, p->open_amount);
}
static void enc_attachment_info(Buf *b, const hl_attachment_info *a) {
    buf_i64(b, a->id); buf_i64(b, a->document_id);
    buf_i64(b, a->payment_id); buf_i64(b, a->payment_document_id);
    buf_i64(b, a->contact_id);
    buf_str(b, a->filename); buf_str(b, a->mime); buf_i64(b, a->size);
    buf_str(b, a->sha256); buf_str(b, a->note);
    buf_i64(b, a->created_by_user_id); buf_i64(b, a->assigned_user_id);
    buf_str(b, a->created_by); buf_str(b, a->assigned_to);
    buf_str(b, a->created_at); buf_str(b, a->created_at_jalali);
}
static int setting_key_admin(const char *key) {
    static const char *admin_keys[] = {
        "business_name", "currency", "language", "fiscal_year",
        "owner_username", "backup_path", "backup_auto", "last_backup_path",
        "last_backup_date", NULL};
    for (int i = 0; admin_keys[i]; i++)
        if (!strcmp(key, admin_keys[i])) return 1;
    return 0;
}
static int setting_key_blocked(const char *key) {
    return !strncmp(key, "ui.", 3) || !strncmp(key, "session.", 8) ||
           !strncmp(key, "auth.", 5) || !strncmp(key, "net.", 4);
}
static int self_or_owner(const char *role, const char *session_user,
                         const char *target) {
    return !strcmp(role, "owner") ||
           (target && !strcmp(target, session_user));
}
static int read_file_bytes(const char *path, unsigned char **out,
                           size_t *len) {
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n < 0 || n > (long)HL_NET_FRAME_MAX - 65536) { fclose(f); return -1; }
    *out = malloc(n ? (size_t)n : 1);
    if (!*out) { fclose(f); return -1; }
    if (n && fread(*out, 1, (size_t)n, f) != (size_t)n) {
        free(*out);
        fclose(f);
        return -1;
    }
    fclose(f);
    *len = (size_t)n;
    return 0;
}

static int dispatch_rpc(hl_net_server *server, hl_db *db,
                        const char *username, const char *role,
                        const unsigned char *payload, size_t plen,
                        Buf *resp, int *is_mutation) {
    Reader rd = {payload, plen, 0, 0};
    char *method = rd_str(&rd);
    *is_mutation = 0;
    if (rd.err || !method)
        return hl_fail(db, HL_ERR_VALIDATION, "malformed request");
    int perm = -1;
    for (int i = 0; METHODS[i].name; i++)
        if (!strcmp(method, METHODS[i].name)) perm = METHODS[i].perm;
    if (perm < 0) {
        free(method);
        return hl_fail(db, HL_ERR_VALIDATION, "unknown method");
    }
    int is_owner = !strcmp(role, "owner");
    int can_write = is_owner || !strcmp(role, "accountant");
    if ((perm == PERM_WRITE && !can_write) ||
        (perm == PERM_ADMIN && !is_owner)) {
        free(method);
        return hl_fail(db, HL_ERR_VALIDATION, "permission denied");
    }
    if ((perm == PERM_WRITE || perm == PERM_ADMIN) &&
        !hl_license_can_write_db(db)) {
        free(method);
        return hl_fail(db, HL_ERR_LICENSE,
                       "license expired or not activated: read-only mode; "
                       "buy Helium and activate a license on the host");
    }
    /* Creator/profile identity comes from the authenticated
     * connection, never from client-supplied fields. */
    snprintf(db->current_username, sizeof db->current_username, "%s",
             username);
    db->current_user_id = 0;
    {
        sqlite3_stmt *st = hl_prep(db,
            "SELECT id FROM users WHERE username=?1 AND active=1");
        if (st) {
            sqlite3_bind_text(st, 1, username, -1, SQLITE_TRANSIENT);
            if (sqlite3_step(st) == SQLITE_ROW)
                db->current_user_id = sqlite3_column_int64(st, 0);
            sqlite3_finalize(st);
        }
    }
    *is_mutation = perm != PERM_READ;
    if (*is_mutation) mutex_lock(&server->write_lock);
    int rc = HL_ERR;
    /* Shorthand readers; strings must be freed by each branch. */
#define RS() rd_str(&rd)
#define RI() rd_i64(&rd)
    if (!strcmp(method, "license_notifications")) {
        hl_server_notification notes[64];
        int n = 0, unread = 0;
        rc = hl_license_notifications(db, notes, 64, &n, &unread);
        if (rc == HL_OK) {
            buf_i64(resp, n);
            buf_i64(resp, unread);
            for (int i = 0; i < n; i++) {
                buf_str(resp, notes[i].id);
                buf_str(resp, notes[i].title);
                buf_str(resp, notes[i].body);
                buf_str(resp, notes[i].url);
                buf_i64(resp, notes[i].created_at);
                buf_i64(resp, notes[i].read);
            }
        }
    } else if (!strcmp(method, "is_configured")) {
        buf_i64(resp, hl_local_is_configured(db));
        rc = HL_OK;
    } else if (!strcmp(method, "session_get")) {
        hl_session s;
        rc = hl_local_session_get(db, &s);
        if (rc == HL_OK) {
            buf_i64(resp, s.state);
            buf_i64(resp, s.user_id);
            buf_str(resp, s.username);
            buf_str(resp, s.business_name);
            buf_str(resp, s.login_at);
            buf_str(resp, s.updated_at);
        }
    } else if (!strcmp(method, "get_setting")) {
        char *key = RS();
        if (!key || setting_key_blocked(key)) {
            rc = hl_fail(db, HL_ERR_NOT_FOUND, "setting not found");
        } else {
            char val[512] = "";
            rc = hl_local_get_setting(db, key, val, sizeof val);
            if (rc == HL_OK) buf_str(resp, val);
        }
        free(key);
    } else if (!strcmp(method, "set_setting")) {
        char *key = RS(), *val = RS();
        if (!key || !val || setting_key_blocked(key)) {
            rc = hl_fail(db, HL_ERR_VALIDATION, "permission denied");
        } else if (!is_owner && setting_key_admin(key)) {
            rc = hl_fail(db, HL_ERR_VALIDATION, "permission denied");
        } else if (!is_owner && strcmp(key, "latest_sale_id")) {
            /* Unknown keys are business-admin by default. */
            rc = hl_fail(db, HL_ERR_VALIDATION, "permission denied");
        } else {
            rc = hl_local_set_setting(db, key, val);
        }
        free(key); free(val);
    } else if (!strcmp(method, "first_id")) {
        char *table = RS();
        static const char *allowed[] = {"contacts", "products", "warehouses",
            "cash_accounts", "documents", "users", "accounts", "cheques",
            NULL};
        int ok = 0;
        for (int i = 0; table && allowed[i]; i++)
            if (!strcmp(table, allowed[i])) ok = 1;
        if (!ok) {
            rc = hl_fail(db, HL_ERR_VALIDATION, "permission denied");
        } else {
            int64_t id = 0;
            rc = hl_local_first_id(db, table, &id);
            if (rc == HL_OK) buf_i64(resp, id);
        }
        free(table);
    } else if (!strcmp(method, "create_contact")) {
        char *code = RS(), *name = RS(), *kind = RS(), *phone = RS();
        hl_money credit = RI();
        int64_t id = 0;
        rc = rd.err ? HL_ERR_VALIDATION
                    : hl_local_create_contact(db, code, name, kind, phone,
                                              credit, &id);
        if (rc == HL_OK) buf_i64(resp, id);
        free(code); free(name); free(kind); free(phone);
    } else if (!strcmp(method, "create_product")) {
        char *sku = RS(), *name = RS(), *unit = RS();
        int is_service = (int)RI();
        hl_money buy = RI(), sell = RI();
        hl_qty low = RI();
        int64_t id = 0;
        rc = rd.err ? HL_ERR_VALIDATION
                    : hl_local_create_product(db, sku, name, unit, is_service,
                                              buy, sell, low, &id);
        if (rc == HL_OK) buf_i64(resp, id);
        free(sku); free(name); free(unit);
    } else if (!strcmp(method, "create_warehouse")) {
        char *code = RS(), *name = RS();
        int64_t id = 0;
        rc = rd.err ? HL_ERR_VALIDATION
                    : hl_local_create_warehouse(db, code, name, &id);
        if (rc == HL_OK) buf_i64(resp, id);
        free(code); free(name);
    } else if (!strcmp(method, "create_cash")) {
        char *name = RS(), *kind = RS();
        int64_t id = 0;
        rc = rd.err ? HL_ERR_VALIDATION
                    : hl_local_create_cash_account(db, name, kind, &id);
        if (rc == HL_OK) buf_i64(resp, id);
        free(name); free(kind);
    } else if (!strcmp(method, "post_invoice") ||
               !strcmp(method, "create_draft")) {
        int draft = !strcmp(method, "create_draft");
        hl_invoice inv;
        memset(&inv, 0, sizeof inv);
        inv.kind = (int)RI();
        inv.contact_id = RI();
        inv.warehouse_id = RI();
        char *date = RS(), *due = RS();
        inv.discount_bps = (int)RI();
        inv.tax_bps = (int)RI();
        inv.paid_amount = RI();
        inv.cash_account_id = RI();
        inv.original_document_id = RI();
        inv.assigned_user_id = RI();
        char *idem = RS(), *note = RS();
        int nlines = (int)RI();
        hl_line lines[64];
        if (nlines < 0 || nlines > 64) rd.err = 1;
        for (int i = 0; i < nlines && i < 64; i++) {
            lines[i].product_id = RI();
            lines[i].qty_milli = RI();
            lines[i].unit_price = RI();
            lines[i].discount_bps = (int)RI();
        }
        inv.date = date;
        inv.due_date = due;
        inv.idempotency_key = idem;
        inv.note = note;
        inv.lines = lines;
        inv.line_count = nlines;
        int64_t id = 0;
        rc = rd.err ? HL_ERR_VALIDATION
             : draft ? hl_local_create_draft(db, &inv, &id)
                     : hl_local_post_invoice(db, &inv, &id);
        if (rc == HL_OK || rc == HL_OK_DUPLICATE) buf_i64(resp, id);
        free(date); free(due); free(idem); free(note);
    } else if (!strcmp(method, "post_payment")) {
        int is_receipt = (int)RI();
        int64_t contact = RI(), cash = RI();
        hl_money amount = RI();
        char *date = RS();
        int64_t alloc = RI();
        int64_t assigned = RI();
        char *idem = RS();
        int64_t id = 0;
        rc = rd.err ? HL_ERR_VALIDATION
                    : hl_local_post_payment_assigned(
                          db, is_receipt, contact, cash, amount, date,
                          alloc, assigned, idem, &id);
        if (rc == HL_OK || rc == HL_OK_DUPLICATE) buf_i64(resp, id);
        free(date); free(idem);
    } else if (!strcmp(method, "post_expense")) {
        int is_income = (int)RI();
        char *category = RS();
        int64_t cash = RI();
        hl_money amount = RI();
        char *date = RS();
        int64_t contact = RI(), id = 0;
        rc = rd.err ? HL_ERR_VALIDATION
                    : hl_local_post_expense(db, is_income, category, cash,
                                            amount, date, contact, &id);
        if (rc == HL_OK) buf_i64(resp, id);
        free(category); free(date);
    } else if (!strcmp(method, "cash_transfer")) {
        int64_t from = RI(), to = RI();
        hl_money amount = RI();
        char *date = RS();
        int64_t id = 0;
        rc = rd.err ? HL_ERR_VALIDATION
                    : hl_local_cash_transfer(db, from, to, amount, date, &id);
        if (rc == HL_OK) buf_i64(resp, id);
        free(date);
    } else if (!strcmp(method, "stock_adjust") ||
               !strcmp(method, "opening_stock")) {
        int opening = !strcmp(method, "opening_stock");
        int64_t product = RI(), wh = RI();
        hl_qty delta = RI();
        hl_money cost = RI();
        char *date = RS(), *reason = RS();
        int64_t id = 0;
        rc = rd.err ? HL_ERR_VALIDATION
             : opening ? hl_local_opening_stock(db, product, wh, delta, cost,
                                                date, &id)
                       : hl_local_stock_adjust(db, product, wh, delta, cost,
                                               date, reason, &id);
        if (rc == HL_OK) buf_i64(resp, id);
        free(date); free(reason);
    } else if (!strcmp(method, "stock_transfer")) {
        int64_t product = RI(), from = RI(), to = RI();
        hl_qty qty = RI();
        char *date = RS();
        int64_t id = 0;
        rc = rd.err ? HL_ERR_VALIDATION
                    : hl_local_stock_transfer(db, product, from, to, qty,
                                              date, &id);
        if (rc == HL_OK) buf_i64(resp, id);
        free(date);
    } else if (!strcmp(method, "create_cheque")) {
        int received = (int)RI();
        int64_t contact = RI();
        char *number = RS(), *bank = RS();
        hl_money amount = RI();
        char *due = RS();
        int64_t id = 0;
        rc = rd.err ? HL_ERR_VALIDATION
                    : hl_local_create_cheque(db, received, contact, number,
                                             bank, amount, due, &id);
        if (rc == HL_OK) buf_i64(resp, id);
        free(number); free(bank); free(due);
    } else if (!strcmp(method, "settle_cheque")) {
        int64_t cheque = RI(), cash = RI();
        char *date = RS();
        rc = rd.err ? HL_ERR_VALIDATION
                    : hl_local_settle_cheque(db, cheque, cash, date);
        free(date);
    } else if (!strcmp(method, "manual_journal")) {
        char *debit = RS(), *credit = RS();
        hl_money amount = RI();
        char *date = RS(), *note = RS();
        int64_t id = 0;
        rc = rd.err ? HL_ERR_VALIDATION
                    : hl_local_manual_journal(db, debit, credit, amount, date,
                                              note, &id);
        if (rc == HL_OK) buf_i64(resp, id);
        free(debit); free(credit); free(date); free(note);
    } else if (!strcmp(method, "void_document")) {
        int64_t doc = RI();
        char *reason = RS();
        rc = rd.err ? HL_ERR_VALIDATION
                    : hl_local_void_document(db, doc, reason);
        free(reason);
    } else if (!strcmp(method, "opening_balance")) {
        int64_t contact = RI();
        hl_money amount = RI();
        char *date = RS();
        int64_t id = 0;
        rc = rd.err ? HL_ERR_VALIDATION
                    : hl_local_opening_balance(db, contact, amount, date, &id);
        if (rc == HL_OK) buf_i64(resp, id);
        free(date);
    } else if (!strcmp(method, "close_fiscal")) {
        char *name = RS(), *start = RS(), *end = RS();
        rc = rd.err ? HL_ERR_VALIDATION
                    : hl_local_close_fiscal_period(db, name, start, end);
        free(name); free(start); free(end);
    } else if (!strcmp(method, "contact_balance")) {
        int64_t contact = RI();
        hl_money bal = 0;
        rc = rd.err ? HL_ERR_VALIDATION
                    : hl_local_contact_balance(db, contact, &bal);
        if (rc == HL_OK) buf_i64(resp, bal);
    } else if (!strcmp(method, "stock")) {
        int64_t product = RI(), wh = RI();
        hl_qty qty = 0;
        hl_money value = 0;
        rc = rd.err ? HL_ERR_VALIDATION
                    : hl_local_stock(db, product, wh, &qty, &value);
        if (rc == HL_OK) { buf_i64(resp, qty); buf_i64(resp, value); }
    } else if (!strcmp(method, "net_sales") || !strcmp(method, "cogs")) {
        hl_money v = 0;
        rc = !strcmp(method, "net_sales") ? hl_local_net_sales(db, &v)
                                          : hl_local_cogs(db, &v);
        if (rc == HL_OK) buf_i64(resp, v);
    } else if (!strcmp(method, "journals_balanced")) {
        int balanced = 0;
        rc = hl_local_journals_balanced(db, &balanced);
        if (rc == HL_OK) buf_i64(resp, balanced);
    } else if (!strcmp(method, "dashboard")) {
        hl_dashboard d;
        rc = hl_local_dashboard_data(db, &d);
        if (rc == HL_OK) {
            buf_i64(resp, d.net_sales);
            buf_i64(resp, d.receivable);
            buf_i64(resp, d.payable);
            buf_i64(resp, d.inventory_value);
            buf_i64(resp, d.low_stock_count);
            buf_i64(resp, d.overdue_count);
        }
    } else if (!strcmp(method, "chart")) {
        hl_chart c;
        rc = hl_local_chart_data(db, &c);
        if (rc == HL_OK) {
            for (int i = 0; i < 6; i++) {
                buf_i64(resp, c.sales[i]);
                buf_i64(resp, c.purchases[i]);
                buf_str(resp, c.labels[i]);
            }
        }
    } else if (!strcmp(method, "dashboard_home")) {
        int range_mode = (int)RI();
        hl_dashboard_home h;
        rc = rd.err ? HL_ERR_VALIDATION
                    : hl_local_dashboard_home_data(db, range_mode, &h);
        if (rc == HL_OK) {
            buf_str(resp, h.range_from); buf_str(resp, h.range_to);
            buf_i64(resp, h.sales_today); buf_i64(resp, h.sales_yesterday);
            buf_i64(resp, h.cash_in_today); buf_i64(resp, h.cash_in_yesterday);
            buf_i64(resp, h.cash_out_today); buf_i64(resp, h.cash_out_yesterday);
            for (int i = 0; i < 14; i++) {
                buf_i64(resp, h.spark_sales[i]);
                buf_i64(resp, h.spark_in[i]);
                buf_i64(resp, h.spark_out[i]);
            }
            for (int i = 0; i < 7; i++) {
                buf_i64(resp, h.month_sales[i]);
                buf_i64(resp, h.month_profit[i]);
                buf_str(resp, h.month_labels[i]);
            }
            buf_i64(resp, h.expense_count); buf_i64(resp, h.expense_total);
            for (int i = 0; i < 8; i++) {
                buf_str(resp, h.expense_labels[i]);
                buf_i64(resp, h.expense_amounts[i]);
            }
            buf_i64(resp, h.account_count);
            for (int i = 0; i < 6; i++) {
                buf_str(resp, h.account_names[i]);
                buf_str(resp, h.account_kinds[i]);
                buf_i64(resp, h.account_balances[i]);
            }
            buf_i64(resp, h.txn_count);
            for (int i = 0; i < 8; i++) {
                buf_i64(resp, h.txn_doc_ids[i]);
                buf_str(resp, h.txn_dates[i]);
                buf_str(resp, h.txn_descs[i]);
                buf_i64(resp, h.txn_dirs[i]);
                buf_i64(resp, h.txn_amounts[i]);
            }
            buf_i64(resp, h.activity_count);
            for (int i = 0; i < 6; i++) {
                buf_i64(resp, h.activity_doc_ids[i]);
                buf_str(resp, h.activity_descs[i]);
                buf_str(resp, h.activity_times[i]);
            }
        }
    } else if (!strcmp(method, "route_table") ||
               !strcmp(method, "report_table")) {
        char *route = RS(), *from = RS(), *to = RS();
        hl_table t;
        rc = rd.err || !route ? HL_ERR_VALIDATION
             : !strcmp(method, "route_table")
                   ? hl_local_route_table(db, route, &t)
                   : hl_local_report_table(db, route, from, to, &t);
        if (rc == HL_OK) {
            enc_table(resp, &t);
            hl_table_free(&t);
        }
        free(route); free(from); free(to);
    } else if (!strcmp(method, "latest_invoice")) {
        int64_t id = 0;
        rc = hl_local_latest_invoice_id(db, &id);
        if (rc == HL_OK) buf_i64(resp, id);
    } else if (!strcmp(method, "list_products")) {
        int cap = (int)RI();
        if (cap < 0 || cap > 4096) cap = 4096;
        hl_product_info *items = malloc(sizeof *items * (size_t)(cap ? cap : 1));
        int n = 0;
        rc = items ? hl_local_list_products(db, items, cap, &n) : HL_ERR;
        if (rc == HL_OK) {
            buf_i64(resp, n);
            for (int i = 0; i < n; i++) {
                buf_i64(resp, items[i].id);
                buf_str(resp, items[i].name);
                buf_str(resp, items[i].sku);
                buf_str(resp, items[i].barcode);
                buf_i64(resp, items[i].sale_price);
                buf_i64(resp, items[i].purchase_price);
                buf_i64(resp, items[i].stock_milli);
            }
        }
        free(items);
    } else if (!strcmp(method, "list_contacts") ||
               !strcmp(method, "list_warehouses") ||
               !strcmp(method, "list_cash") ||
               !strcmp(method, "list_users") ||
               !strcmp(method, "list_assignable_users")) {
        int cap = (int)RI();
        if (cap < 0 || cap > 4096) cap = 4096;
        hl_named *items = malloc(sizeof *items * (size_t)(cap ? cap : 1));
        int n = 0;
        if (!items) rc = HL_ERR;
        else if (!strcmp(method, "list_contacts"))
            rc = hl_local_list_contacts(db, items, cap, &n);
        else if (!strcmp(method, "list_warehouses"))
            rc = hl_local_list_warehouses(db, items, cap, &n);
        else if (!strcmp(method, "list_cash"))
            rc = hl_local_list_cash_accounts(db, items, cap, &n);
        else if (!strcmp(method, "list_assignable_users"))
            rc = hl_local_list_assignable_users(db, items, cap, &n);
        else
            rc = hl_local_list_local_users(db, items, cap, &n);
        if (rc == HL_OK) enc_named(resp, items, n);
        free(items);
    } else if (!strncmp(method, "find_", 5)) {
        char *arg = RS();
        int64_t id = 0;
        int kind = 0;
        if (rd.err || !arg) rc = HL_ERR_VALIDATION;
        else if (!strcmp(method, "find_contact_code"))
            rc = hl_local_find_contact_by_code(db, arg, &id);
        else if (!strcmp(method, "find_product_sku"))
            rc = hl_local_find_product_by_sku(db, arg, &id);
        else if (!strcmp(method, "find_document_number"))
            rc = hl_local_find_document_by_number(db, arg, &id, &kind);
        else if (!strcmp(method, "find_cheque_number"))
            rc = hl_local_find_cheque_by_number(db, arg, &id);
        else if (!strcmp(method, "find_cash_name"))
            rc = hl_local_find_cash_by_name(db, arg, &id);
        else if (!strcmp(method, "find_warehouse_code"))
            rc = hl_local_find_warehouse_by_code(db, arg, &id);
        else if (!strcmp(method, "find_account_code"))
            rc = hl_local_find_account_by_code(db, arg, &id);
        else if (!strcmp(method, "find_product_name"))
            rc = hl_local_find_product_by_name(db, arg, &id);
        else
            rc = hl_local_find_journal_by_number(db, arg, &id);
        if (rc == HL_OK) { buf_i64(resp, id); buf_i64(resp, kind); }
        free(arg);
    } else if (!strcmp(method, "set_contact_archived") ||
               !strcmp(method, "set_product_active")) {
        int64_t id = RI();
        int flag = (int)RI();
        rc = rd.err ? HL_ERR_VALIDATION
             : !strcmp(method, "set_contact_archived")
                   ? hl_local_set_contact_archived(db, id, flag)
                   : hl_local_set_product_active(db, id, flag);
    } else if (!strcmp(method, "update_contact")) {
        int64_t id = RI();
        char *name = RS(), *kind = RS(), *phone = RS();
        hl_money credit = RI();
        rc = rd.err ? HL_ERR_VALIDATION
                    : hl_local_update_contact(db, id, name, kind, phone,
                                              credit);
        free(name); free(kind); free(phone);
    } else if (!strcmp(method, "update_product")) {
        int64_t id = RI();
        char *name = RS(), *unit = RS();
        hl_money buy = RI(), sell = RI();
        hl_qty low = RI();
        rc = rd.err ? HL_ERR_VALIDATION
                    : hl_local_update_product(db, id, name, unit, buy, sell,
                                              low);
        free(name); free(unit);
    } else if (!strcmp(method, "product_by_barcode")) {
        char *code = RS();
        hl_product_info info;
        rc = rd.err || !code ? HL_ERR_VALIDATION
             : hl_local_product_by_barcode(db, code, &info);
        if (rc == HL_OK) {
            buf_i64(resp, info.id);
            buf_str(resp, info.name);
            buf_str(resp, info.sku);
            buf_str(resp, info.barcode);
            buf_i64(resp, info.sale_price);
            buf_i64(resp, info.purchase_price);
            buf_i64(resp, info.stock_milli);
        }
        free(code);
    } else if (!strcmp(method, "set_product_barcode")) {
        int64_t id = RI();
        char *barcode = RS();
        rc = rd.err ? HL_ERR_VALIDATION
             : hl_local_set_product_barcode(db, id, barcode);
        free(barcode);
    } else if (!strcmp(method, "contact_documents") ||
               !strcmp(method, "journal_lines") ||
               !strcmp(method, "stock_ledger") ||
               !strcmp(method, "contact_ledger") ||
               !strcmp(method, "document_lines")) {
        int64_t id = RI();
        int tab = (int)RI();
        hl_table t;
        if (rd.err) rc = HL_ERR_VALIDATION;
        else if (!strcmp(method, "contact_documents"))
            rc = hl_local_contact_documents_table(db, id, tab, &t);
        else if (!strcmp(method, "journal_lines"))
            rc = hl_local_journal_lines_table(db, id, &t);
        else if (!strcmp(method, "stock_ledger"))
            rc = hl_local_stock_ledger_table(db, id, &t);
        else if (!strcmp(method, "contact_ledger"))
            rc = hl_local_contact_ledger_table(db, id, &t);
        else
            rc = hl_local_document_lines_table(db, id, &t);
        if (rc == HL_OK) {
            enc_table(resp, &t);
            hl_table_free(&t);
        }
    } else if (!strcmp(method, "document_info")) {
        int64_t id = RI();
        hl_document_info info;
        rc = rd.err ? HL_ERR_VALIDATION
                    : hl_local_document_info_get(db, id, &info);
        if (rc == HL_OK) {
            buf_i64(resp, info.id);
            buf_i64(resp, info.kind);
            buf_str(resp, info.number);
            buf_str(resp, info.status);
            buf_str(resp, info.date);
            buf_str(resp, info.due_date);
            buf_str(resp, info.contact);
            buf_str(resp, info.warehouse);
            buf_i64(resp, info.contact_id);
            buf_i64(resp, info.warehouse_id);
            buf_i64(resp, info.original_document_id);
            buf_i64(resp, info.total);
            buf_i64(resp, info.discount);
            buf_i64(resp, info.item_discount);
            buf_i64(resp, info.tax);
            buf_i64(resp, info.paid);
            buf_i64(resp, info.remaining);
            buf_i64(resp, info.discount_bps);
            buf_str(resp, info.note);
            buf_i64(resp, info.immediate_paid);
            buf_i64(resp, info.created_by_user_id);
            buf_i64(resp, info.assigned_user_id);
            buf_str(resp, info.created_by);
            buf_str(resp, info.assigned_to);
            buf_str(resp, info.created_at);
            buf_str(resp, info.created_at_jalali);
        }
    } else if (!strcmp(method, "document_line_discount")) {
        int64_t doc_id = RI(), product_id = RI();
        int bps = 0;
        rc = rd.err ? HL_ERR_VALIDATION
                    : hl_local_document_line_discount_bps(db, doc_id,
                                                          product_id, &bps);
        if (rc == HL_OK) buf_i64(resp, bps);
    } else if (!strcmp(method, "duplicate_document") ||
               !strcmp(method, "delete_draft")) {
        int64_t id = RI(), out = 0;
        rc = rd.err ? HL_ERR_VALIDATION
             : !strcmp(method, "duplicate_document")
                   ? hl_local_duplicate_document(db, id, &out)
                   : hl_local_delete_draft(db, id);
        if (rc == HL_OK) buf_i64(resp, out);
    } else if (!strcmp(method, "current_user")) {
        int64_t id = 0;
        rc = hl_local_current_user_id(db, &id);
        if (rc == HL_OK) buf_i64(resp, id);
    } else if (!strcmp(method, "user_profile")) {
        int64_t id = RI();
        hl_user_profile prof;
        rc = rd.err ? HL_ERR_VALIDATION
                    : hl_local_user_profile_get(db, id, &prof);
        if (rc == HL_OK) enc_profile(resp, &prof);
    } else if (!strcmp(method, "list_user_profiles")) {
        int cap = (int)RI();
        if (cap < 0 || cap > 512) cap = 512;
        hl_user_profile *items =
            malloc(sizeof *items * (size_t)(cap ? cap : 1));
        int n = 0;
        rc = items ? hl_local_list_user_profiles(db, items, cap, &n) : HL_ERR;
        if (rc == HL_OK) {
            buf_i64(resp, n);
            for (int i = 0; i < n; i++) enc_profile(resp, &items[i]);
        }
        free(items);
    } else if (!strcmp(method, "user_timeline")) {
        int64_t id = RI();
        int filter = (int)RI();
        int descending = (int)RI();
        int cap = (int)RI();
        if (cap < 0 || cap > 2048) cap = 2048;
        hl_profile_event *items =
            malloc(sizeof *items * (size_t)(cap ? cap : 1));
        int n = 0;
        rc = rd.err || !items ? HL_ERR_VALIDATION
                              : hl_local_user_profile_timeline(
                                    db, id, filter, descending, items, cap, &n);
        if (rc == HL_OK) {
            buf_i64(resp, n);
            for (int i = 0; i < n; i++) enc_profile_event(resp, &items[i]);
        }
        free(items);
    } else if (!strcmp(method, "buyer_profile")) {
        int64_t id = RI();
        hl_buyer_profile prof;
        rc = rd.err ? HL_ERR_VALIDATION
                    : hl_local_buyer_profile_get(db, id, &prof);
        if (rc == HL_OK) enc_buyer_profile(resp, &prof);
    } else if (!strcmp(method, "buyer_timeline")) {
        int64_t id = RI();
        int filter = (int)RI();
        int descending = (int)RI();
        int cap = (int)RI();
        if (cap < 0 || cap > 2048) cap = 2048;
        hl_profile_event *items =
            malloc(sizeof *items * (size_t)(cap ? cap : 1));
        int n = 0;
        rc = rd.err || !items ? HL_ERR_VALIDATION
                              : hl_local_buyer_profile_timeline(
                                    db, id, filter, descending, items, cap, &n);
        if (rc == HL_OK) {
            buf_i64(resp, n);
            for (int i = 0; i < n; i++) enc_profile_event(resp, &items[i]);
        }
        free(items);
    } else if (!strcmp(method, "document_payments")) {
        int64_t id = RI();
        int cap = (int)RI();
        if (cap < 0 || cap > 2048) cap = 2048;
        hl_profile_event *items =
            malloc(sizeof *items * (size_t)(cap ? cap : 1));
        int n = 0;
        rc = rd.err || !items ? HL_ERR_VALIDATION
                              : hl_local_document_payments(db, id, items,
                                                           cap, &n);
        if (rc == HL_OK) {
            buf_i64(resp, n);
            for (int i = 0; i < n; i++) enc_profile_event(resp, &items[i]);
        }
        free(items);
    } else if (!strcmp(method, "contact_details")) {
        int64_t id = RI();
        hl_contact_details det;
        rc = rd.err ? HL_ERR_VALIDATION
                    : hl_local_contact_details_get(db, id, &det);
        if (rc == HL_OK) {
            buf_str(resp, det.company); buf_str(resp, det.phone);
            buf_str(resp, det.mobile); buf_str(resp, det.national_id);
            buf_str(resp, det.tax_id); buf_str(resp, det.address);
        }
    } else if (!strcmp(method, "contact_details_update")) {
        int64_t id = RI();
        char *company = RS(), *phone = RS(), *mobile = RS();
        char *national = RS(), *tax = RS(), *address = RS();
        hl_contact_details det;
        memset(&det, 0, sizeof det);
        snprintf(det.company, sizeof det.company, "%s", company ? company : "");
        snprintf(det.phone, sizeof det.phone, "%s", phone ? phone : "");
        snprintf(det.mobile, sizeof det.mobile, "%s", mobile ? mobile : "");
        snprintf(det.national_id, sizeof det.national_id, "%s",
                 national ? national : "");
        snprintf(det.tax_id, sizeof det.tax_id, "%s", tax ? tax : "");
        snprintf(det.address, sizeof det.address, "%s",
                 address ? address : "");
        rc = rd.err ? HL_ERR_VALIDATION
                    : hl_local_contact_details_update(db, id, &det);
        free(company); free(phone); free(mobile);
        free(national); free(tax); free(address);
    } else if (!strcmp(method, "attachment_add")) {
        int64_t doc_id = RI(), payment_doc = RI();
        char *filename = RS();
        size_t bytes_len = 0;
        unsigned char *bytes = rd_blob(&rd, &bytes_len);
        char *note = RS();
        int64_t assigned = RI(), out = 0;
        if (rd.err || bytes_len > (size_t)HL_ATTACHMENT_MAX_BYTES)
            rc = hl_fail(db, HL_ERR_VALIDATION,
                         "حجم اسکرین‌شات پرداخت بیش از ۱۰ مگابایت است.");
        else
            rc = hl_local_attachment_add(db, doc_id, payment_doc, filename,
                                         bytes, bytes_len, note, assigned,
                                         &out);
        if (rc == HL_OK) buf_i64(resp, out);
        free(filename); free(bytes); free(note);
    } else if (!strcmp(method, "attachment_list")) {
        int64_t doc_id = RI();
        int cap = (int)RI();
        if (cap < 0 || cap > 512) cap = 512;
        hl_attachment_info *items =
            malloc(sizeof *items * (size_t)(cap ? cap : 1));
        int n = 0;
        rc = rd.err || !items ? HL_ERR_VALIDATION
                              : hl_local_attachment_list(db, doc_id, items,
                                                         cap, &n);
        if (rc == HL_OK) {
            buf_i64(resp, n);
            for (int i = 0; i < n; i++) enc_attachment_info(resp, &items[i]);
        }
        free(items);
    } else if (!strcmp(method, "attachment_get")) {
        int64_t id = RI();
        hl_attachment_info info;
        unsigned char *bytes = NULL;
        size_t bytes_len = 0;
        rc = rd.err ? HL_ERR_VALIDATION
                    : hl_local_attachment_get(db, id, &info, &bytes,
                                              &bytes_len);
        if (rc == HL_OK) {
            enc_attachment_info(resp, &info);
            buf_bytes(resp, bytes, bytes_len);
        }
        free(bytes);
    } else if (!strcmp(method, "attachment_delete")) {
        int64_t id = RI();
        rc = rd.err ? HL_ERR_VALIDATION
                    : hl_local_attachment_delete(db, id);
    } else if (!strcmp(method, "search")) {
        char *query = RS();
        int cap = (int)RI();
        if (cap < 0 || cap > 256) cap = 256;
        hl_search_result *items =
            malloc(sizeof *items * (size_t)(cap ? cap : 1));
        int n = 0;
        rc = rd.err || !items ? HL_ERR_VALIDATION
                              : hl_local_search_global(db, query, items, cap,
                                                       &n);
        if (rc == HL_OK) {
            buf_i64(resp, n);
            for (int i = 0; i < n; i++) {
                buf_i64(resp, items[i].kind);
                buf_i64(resp, items[i].id);
                buf_str(resp, items[i].title);
                buf_str(resp, items[i].sub);
            }
        }
        free(items);
        free(query);
    } else if (!strcmp(method, "notifications")) {
        int cap = (int)RI();
        if (cap < 0 || cap > 256) cap = 256;
        hl_notification *items =
            malloc(sizeof *items * (size_t)(cap ? cap : 1));
        int n = 0;
        rc = items ? hl_local_notifications(db, items, cap, &n) : HL_ERR;
        if (rc == HL_OK) {
            buf_i64(resp, n);
            for (int i = 0; i < n; i++) {
                buf_str(resp, items[i].title);
                buf_str(resp, items[i].detail);
                buf_str(resp, items[i].route);
            }
        }
        free(items);
    } else if (!strcmp(method, "create_account")) {
        char *code = RS(), *name = RS(), *grp = RS(), *nature = RS();
        int64_t id = 0;
        rc = rd.err ? HL_ERR_VALIDATION
                    : hl_local_create_account(db, code, name, grp, nature,
                                              &id);
        if (rc == HL_OK) buf_i64(resp, id);
        free(code); free(name); free(grp); free(nature);
    } else if (!strcmp(method, "create_user")) {
        char *user = RS(), *urole = RS();
        int64_t id = 0;
        rc = rd.err ? HL_ERR_VALIDATION
                    : hl_local_create_user(db, user, urole, &id);
        if (rc == HL_OK) buf_i64(resp, id);
        free(user); free(urole);
    } else if (!strcmp(method, "export_invoice_pdf") ||
               !strcmp(method, "export_report_pdf")) {
        /* Generate on the host to a temp file; return bytes. The
         * client writes them locally. No client path reaches here. */
        char tmp[1024];
        FILE *tf = hl_plat_temp_file("helium-pdf", tmp, sizeof tmp);
        if (!tf) {
            rc = hl_fail(db, HL_ERR, "cannot create PDF file");
        } else {
            fclose(tf);
            if (!strcmp(method, "export_invoice_pdf")) {
                int64_t doc = RI();
                int page = (int)RI();
                rc = rd.err ? HL_ERR_VALIDATION
                            : hl_local_export_invoice_pdf(db, doc, tmp, page);
            } else {
                char *route = RS(), *title = RS();
                int nh = (int)RI();
                char *headers[16];
                const char *hptrs[16];
                if (nh < 0 || nh > 16) { nh = 0; rd.err = 1; }
                for (int i = 0; i < nh; i++) {
                    headers[i] = RS();
                    hptrs[i] = headers[i];
                }
                char *from = RS(), *to = RS();
                rc = rd.err ? HL_ERR_VALIDATION
                            : hl_local_export_report_pdf(db, route, title,
                                                         hptrs, nh, from, to,
                                                         tmp);
                for (int i = 0; i < nh; i++) free(headers[i]);
                free(route); free(title); free(from); free(to);
            }
            if (rc == HL_OK) {
                unsigned char *bytes = NULL;
                size_t blen = 0;
                if (read_file_bytes(tmp, &bytes, &blen) != 0) {
                    rc = hl_fail(db, HL_ERR, "cannot create PDF file");
                } else {
                    buf_bytes(resp, bytes, blen);
                    free(bytes);
                }
            }
            hl_plat_remove(tmp);
        }
    } else if (!strcmp(method, "user_role") ||
               !strcmp(method, "user_has_password") ||
               !strcmp(method, "user_protection")) {
        char *user = RS();
        if (rd.err || !user) rc = HL_ERR_VALIDATION;
        else if (!strcmp(method, "user_role")) {
            char val[64] = "";
            rc = hl_local_user_role(db, user, val, sizeof val);
            if (rc == HL_OK) buf_str(resp, val);
        } else if (!strcmp(method, "user_has_password")) {
            buf_i64(resp, hl_local_user_has_password(db, user));
            rc = HL_OK;
        } else {
            buf_i64(resp, hl_local_user_protection(db, user));
            rc = HL_OK;
        }
        free(user);
    } else if (!strcmp(method, "startup_state")) {
        hl_workspace_info info;
        rc = hl_local_startup_state(db, &info);
        if (rc == HL_OK) {
            buf_i64(resp, info.state);
            buf_i64(resp, info.configured);
            buf_i64(resp, info.user_count);
            buf_i64(resp, info.protected_count);
            buf_str(resp, info.business_name);
            buf_str(resp, info.username);
            buf_str(resp, info.detail);
        }
    } else if (!strcmp(method, "set_user_password")) {
        char *user = RS(), *pw = RS();
        rc = rd.err ? HL_ERR_VALIDATION
                    : hl_local_set_user_password(db, user, pw);
        if (pw) wipe_mem(pw, strlen(pw));
        free(user); free(pw);
    } else if (!strcmp(method, "credential_commit") ||
               !strcmp(method, "recovery_replace")) {
        char *user = RS(), *token = RS();
        hl_credential cred;
        memset(&cred, 0, sizeof cred);
        rd_str_into(&rd, cred.password_verifier,
                    sizeof cred.password_verifier);
        rd_str_into(&rd, cred.password_salt, sizeof cred.password_salt);
        rd_str_into(&rd, cred.recovery_verifier,
                    sizeof cred.recovery_verifier);
        rd_str_into(&rd, cred.recovery_salt, sizeof cred.recovery_salt);
        if (rd.err || !user ||
            !self_or_owner(role, username, user))
            rc = hl_fail(db, HL_ERR_VALIDATION, "permission denied");
        else if (!strcmp(method, "credential_commit")) {
            if (!is_owner)
                rc = hl_fail(db, HL_ERR_VALIDATION, "permission denied");
            else
                rc = hl_local_credential_commit(db, user, &cred);
        } else {
            rc = hl_local_recovery_replace_granted(db, user, token, &cred);
        }
        free(user); free(token);
    } else if (!strcmp(method, "authenticate")) {
        char *user = RS(), *pw = RS();
        int remember = (int)RI();
        (void)remember;
        if (rd.err || !user || !self_or_owner(role, username, user)) {
            rc = hl_fail(db, HL_ERR_VALIDATION, "invalid credentials");
            buf_i64(resp, 0);
        } else {
            /* Re-authentication check only; never touches the host
             * local session record. */
            char r2[32] = "", u2[128] = "";
            int wait = 0;
            rc = hl_net_authenticate(db, user, pw ? pw : "", r2, sizeof r2,
                                     u2, sizeof u2, &wait);
            buf_i64(resp, wait);
        }
        if (pw) wipe_mem(pw, strlen(pw));
        free(user); free(pw);
    } else if (!strcmp(method, "verify_password")) {
        char *user = RS(), *pw = RS();
        if (rd.err || !user || !self_or_owner(role, username, user))
            rc = hl_fail(db, HL_ERR_VALIDATION, "permission denied");
        else
            rc = hl_local_verify_user_password(db, user, pw ? pw : "");
        if (pw) wipe_mem(pw, strlen(pw));
        free(user); free(pw);
    } else if (!strcmp(method, "auth_throttle_wait")) {
        char *user = RS();
        int wait = 0;
        if (rd.err || !user || !self_or_owner(role, username, user))
            rc = hl_fail(db, HL_ERR_VALIDATION, "permission denied");
        else {
            rc = hl_local_auth_throttle_wait(db, user, &wait);
            if (rc == HL_OK) buf_i64(resp, wait);
        }
        free(user);
    } else if (!strcmp(method, "password_change")) {
        char *user = RS(), *cur = RS(), *next = RS();
        if (rd.err || !user || !self_or_owner(role, username, user))
            rc = hl_fail(db, HL_ERR_VALIDATION, "permission denied");
        else
            rc = hl_local_password_change(db, user, cur ? cur : "",
                                          next ? next : "");
        if (cur) wipe_mem(cur, strlen(cur));
        if (next) wipe_mem(next, strlen(next));
        free(user); free(cur); free(next);
    } else if (!strcmp(method, "auth_grant")) {
        char *user = RS(), *op = RS();
        int method_i = (int)RI();
        char *secret = RS();
        char token[64] = "";
        if (rd.err || !user || !self_or_owner(role, username, user))
            rc = hl_fail(db, HL_ERR_VALIDATION, "permission denied");
        else {
            rc = hl_local_auth_grant(db, user, op, method_i,
                                     secret ? secret : "", token,
                                     sizeof token);
            if (rc == HL_OK) buf_str(resp, token);
        }
        if (secret) wipe_mem(secret, strlen(secret));
        free(user); free(op); free(secret);
    } else if (!strcmp(method, "password_remove")) {
        char *user = RS(), *token = RS();
        if (rd.err || !user || !self_or_owner(role, username, user))
            rc = hl_fail(db, HL_ERR_VALIDATION, "permission denied");
        else
            rc = hl_local_password_remove(db, user, token ? token : "");
        free(user); free(token);
    } else {
        rc = hl_fail(db, HL_ERR_VALIDATION, "unknown method");
    }
#undef RS
#undef RI
    if (rd.err && rc == HL_OK)
        rc = hl_fail(db, HL_ERR_VALIDATION, "malformed request");
    if (*is_mutation) {
        if (rc == HL_OK || rc == HL_OK_DUPLICATE) {
            mutex_lock(&server->lock);
            server->version++;
            mutex_unlock(&server->lock);
        }
        mutex_unlock(&server->write_lock);
    }
    free(method);
    return rc;
}

#endif /* HELIUM_HAVE_OPENSSL */

/* ---------- public wrappers: local vs remote dispatch ---------- */
static int rpc_id(hl_db *db, const char *method, Buf *req, int cacheable,
                  int64_t *out_id) {
    Reader resp;
    Buf storage;
    int rc = rpc_call(db, method, req, cacheable, &resp, &storage);
    if ((rc == HL_OK || rc == HL_OK_DUPLICATE) && out_id)
        *out_id = rd_i64(&resp);
    buf_free(&storage);
    return rc;
}
static int dec_table(Reader *rd, hl_table *out) {
    memset(out, 0, sizeof *out);
    int cols = (int)rd_i64(rd);
    int rows = (int)rd_i64(rd);
    if (rd->err || cols < 0 || cols > 32 || rows < 0 || rows > 100000)
        return HL_ERR;
    out->cols = cols;
    out->rows = rows;
    out->cells = calloc((size_t)(cols * rows > 0 ? cols * rows : 1),
                        sizeof(char *));
    if (!out->cells) return HL_ERR;
    for (int i = 0; i < cols * rows; i++) {
        out->cells[i] = rd_str(rd);
        if (!out->cells[i]) out->cells[i] = xstrndup("", 0);
        if (!out->cells[i]) { hl_table_free(out); return HL_ERR; }
    }
    if (rd->err) { hl_table_free(out); return HL_ERR; }
    return HL_OK;
}
static int dec_named(Reader *rd, hl_named *out, int cap, int *count) {
    int n = (int)rd_i64(rd);
    if (rd->err || n < 0 || n > 100000) return HL_ERR;
    int fill = n < cap ? n : cap;
    for (int i = 0; i < n; i++) {
        int64_t id = rd_i64(rd);
        char name[160], sub[176];
        rd_str_into(rd, name, sizeof name);
        rd_str_into(rd, sub, sizeof sub);
        int64_t balance = rd_i64(rd);
        int64_t archived = rd_i64(rd);
        if (i < fill) {
            memset(&out[i], 0, sizeof out[i]);
            out[i].id = id;
            snprintf(out[i].name, sizeof out[i].name, "%s", name);
            snprintf(out[i].sub, sizeof out[i].sub, "%s", sub);
            out[i].balance = balance;
            out[i].archived = (int)archived;
        }
    }
    if (count) *count = fill;
    return rd->err ? HL_ERR : HL_OK;
}
#define REMOTE(db) ((db) && (db)->remote)
#define REQ_BEGIN Buf req = {0}
#define REQ_END(method, cacheable, out_id) \
    do { int _rc = rpc_id(db, method, &req, cacheable, out_id); \
         buf_free(&req); return _rc; } while (0)

int hl_backup(hl_db *db, const char *dest_path) {
    if (REMOTE(db))
        return hl_fail(db, HL_ERR, "backup/restore is host-local only");
    return hl_local_backup(db, dest_path);
}
int hl_restore(hl_db *db, const char *src_path) {
    if (!REMOTE(db) && hl_license_guard(db)) return HL_ERR_LICENSE;
    if (REMOTE(db))
        return hl_fail(db, HL_ERR, "backup/restore is host-local only");
    return hl_local_restore(db, src_path);
}
int hl_is_configured(hl_db *db) {
    if (REMOTE(db)) return 1;
    return hl_local_is_configured(db);
}
int hl_setup_business(hl_db *db, const hl_setup *setup) {
    if (REMOTE(db))
        return hl_fail(db, HL_ERR, "setup is host-local only");
    return hl_local_setup_business(db, setup);
}
int hl_session_get(hl_db *db, hl_session *out) {
    if (!REMOTE(db)) return hl_local_session_get(db, out);
    if (!out) return hl_fail(db, HL_ERR_VALIDATION, "session out required");
    memset(out, 0, sizeof *out);
    out->state = HL_SESSION_ACTIVE;
    snprintf(out->username, sizeof out->username, "%s", db->remote->username);
    snprintf(out->business_name, sizeof out->business_name, "%s",
             db->remote->business);
    return HL_OK;
}
int hl_session_start(hl_db *db, const char *username) {
    if (!REMOTE(db)) return hl_local_session_start(db, username);
    if (username && !strcmp(username, db->remote->username)) return HL_OK;
    return hl_fail(db, HL_ERR_VALIDATION, "permission denied");
}
int hl_session_lock(hl_db *db) {
    if (REMOTE(db)) return HL_OK; /* GUI disconnects in client mode */
    return hl_local_session_lock(db);
}
int hl_session_logout(hl_db *db) {
    if (REMOTE(db)) return HL_OK;
    return hl_local_session_logout(db);
}
static int local_setting_key(const char *key) {
    return key && (!strncmp(key, "ui.", 3) || !strncmp(key, "net.", 4));
}
int hl_set_setting(hl_db *db, const char *key, const char *value) {
    if (!REMOTE(db)) {
        int allowed = key && (!strncmp(key, "ui.", 3) ||
                              !strncmp(key, "session.", 8) ||
                              !strncmp(key, "auth.", 5) ||
                              !strncmp(key, "net.", 4) ||
                              !strcmp(key, "last_backup_path") ||
                              !strcmp(key, "last_backup_date"));
        if (!allowed && hl_license_guard(db)) return HL_ERR_LICENSE;
        return hl_local_set_setting(db, key, value);
    }
    if (local_setting_key(key))
        return kv_set(&db->remote->local, key, value ? value : "") == 0
                   ? HL_OK
                   : hl_fail(db, HL_ERR, "cannot save local settings");
    if (key && !strncmp(key, "session.", 8)) return HL_OK;
    REQ_BEGIN;
    buf_str(&req, key);
    buf_str(&req, value);
    REQ_END("set_setting", 0, NULL);
}
int hl_get_setting(hl_db *db, const char *key, char *out, size_t cap) {
    if (!REMOTE(db)) return hl_local_get_setting(db, key, out, cap);
    if (local_setting_key(key)) {
        const char *v = kv_get(&db->remote->local, key);
        if (!v) return hl_fail(db, HL_ERR_NOT_FOUND, "setting not found");
        if (out && cap) snprintf(out, cap, "%s", v);
        return HL_OK;
    }
    if (key && !strncmp(key, "session.", 8)) {
        const char *v = !strcmp(key, "session.username")
                            ? db->remote->username
                        : !strcmp(key, "session.business_name")
                            ? db->remote->business
                        : !strcmp(key, "session.state") ? "active" : "";
        if (out && cap) snprintf(out, cap, "%s", v);
        return HL_OK;
    }
    REQ_BEGIN;
    buf_str(&req, key);
    Reader resp;
    Buf storage;
    int rc = rpc_call(db, "get_setting", &req, 1, &resp, &storage);
    buf_free(&req);
    if (rc == HL_OK && out && cap) rd_str_into(&resp, out, cap);
    buf_free(&storage);
    return rc;
}
int hl_first_id(hl_db *db, const char *table, int64_t *out_id) {
    if (!REMOTE(db)) return hl_local_first_id(db, table, out_id);
    REQ_BEGIN;
    buf_str(&req, table);
    REQ_END("first_id", 1, out_id);
}
int hl_create_contact(hl_db *db, const char *code, const char *name,
                      const char *kind, const char *phone,
                      hl_money credit_limit, int64_t *out_id) {
    if (!REMOTE(db) && hl_license_guard(db)) return HL_ERR_LICENSE;
    if (!REMOTE(db))
        return hl_local_create_contact(db, code, name, kind, phone,
                                       credit_limit, out_id);
    REQ_BEGIN;
    buf_str(&req, code); buf_str(&req, name); buf_str(&req, kind);
    buf_str(&req, phone); buf_i64(&req, credit_limit);
    REQ_END("create_contact", 0, out_id);
}
int hl_create_product(hl_db *db, const char *sku, const char *name,
                      const char *unit, int is_service,
                      hl_money purchase_price, hl_money sale_price,
                      hl_qty low_stock_milli, int64_t *out_id) {
    if (!REMOTE(db) && hl_license_guard(db)) return HL_ERR_LICENSE;
    if (!REMOTE(db))
        return hl_local_create_product(db, sku, name, unit, is_service,
                                       purchase_price, sale_price,
                                       low_stock_milli, out_id);
    REQ_BEGIN;
    buf_str(&req, sku); buf_str(&req, name); buf_str(&req, unit);
    buf_i64(&req, is_service); buf_i64(&req, purchase_price);
    buf_i64(&req, sale_price); buf_i64(&req, low_stock_milli);
    REQ_END("create_product", 0, out_id);
}
int hl_create_warehouse(hl_db *db, const char *code, const char *name,
                        int64_t *out_id) {
    if (!REMOTE(db) && hl_license_guard(db)) return HL_ERR_LICENSE;
    if (!REMOTE(db)) return hl_local_create_warehouse(db, code, name, out_id);
    REQ_BEGIN;
    buf_str(&req, code); buf_str(&req, name);
    REQ_END("create_warehouse", 0, out_id);
}
int hl_create_cash_account(hl_db *db, const char *name, const char *kind,
                           int64_t *out_id) {
    if (!REMOTE(db) && hl_license_guard(db)) return HL_ERR_LICENSE;
    if (!REMOTE(db))
        return hl_local_create_cash_account(db, name, kind, out_id);
    REQ_BEGIN;
    buf_str(&req, name); buf_str(&req, kind);
    REQ_END("create_cash", 0, out_id);
}
static int remote_invoice(hl_db *db, const hl_invoice *inv, int draft,
                          int64_t *out_id) {
    /* Client-generated idempotency key when the caller has none, so
     * a duplicate submission of the same request cannot double-post. */
    char generated[96] = "";
    const char *idem = inv->idempotency_key;
    if (!idem || !*idem) {
        static volatile long counter = 0;
#if defined(_WIN32)
        long c = InterlockedIncrement(&counter);
#else
        long c = __sync_add_and_fetch(&counter, 1);
#endif
        snprintf(generated, sizeof generated, "net-%.40s-%lld-%ld",
                 db->remote->username, (long long)time(NULL), c);
        idem = generated;
    }
    REQ_BEGIN;
    buf_i64(&req, inv->kind);
    buf_i64(&req, inv->contact_id);
    buf_i64(&req, inv->warehouse_id);
    buf_str(&req, inv->date);
    buf_str(&req, inv->due_date);
    buf_i64(&req, inv->discount_bps);
    buf_i64(&req, inv->tax_bps);
    buf_i64(&req, inv->paid_amount);
    buf_i64(&req, inv->cash_account_id);
    buf_i64(&req, inv->original_document_id);
    buf_i64(&req, inv->assigned_user_id);
    buf_str(&req, idem);
    buf_str(&req, inv->note);
    buf_i64(&req, inv->line_count);
    for (int i = 0; i < inv->line_count; i++) {
        buf_i64(&req, inv->lines[i].product_id);
        buf_i64(&req, inv->lines[i].qty_milli);
        buf_i64(&req, inv->lines[i].unit_price);
        buf_i64(&req, inv->lines[i].discount_bps);
    }
    REQ_END(draft ? "create_draft" : "post_invoice", 0, out_id);
}
int hl_post_invoice(hl_db *db, const hl_invoice *inv, int64_t *out_id) {
    if (!REMOTE(db) && hl_license_guard(db)) return HL_ERR_LICENSE;
    if (!REMOTE(db)) return hl_local_post_invoice(db, inv, out_id);
    return remote_invoice(db, inv, 0, out_id);
}
int hl_create_draft(hl_db *db, const hl_invoice *inv, int64_t *out_id) {
    if (!REMOTE(db) && hl_license_guard(db)) return HL_ERR_LICENSE;
    if (!REMOTE(db)) return hl_local_create_draft(db, inv, out_id);
    return remote_invoice(db, inv, 1, out_id);
}
int hl_post_payment(hl_db *db, int is_receipt, int64_t contact_id,
                    int64_t cash_account_id, hl_money amount,
                    const char *date, int64_t alloc_document_id,
                    const char *idempotency_key, int64_t *out_id) {
    return hl_post_payment_assigned(db, is_receipt, contact_id,
                                    cash_account_id, amount, date,
                                    alloc_document_id, 0, idempotency_key,
                                    out_id);
}
int hl_post_payment_assigned(hl_db *db, int is_receipt, int64_t contact_id,
                             int64_t cash_account_id, hl_money amount,
                             const char *date, int64_t alloc_document_id,
                             int64_t assigned_user_id,
                             const char *idempotency_key, int64_t *out_id) {
    if (!REMOTE(db) && hl_license_guard(db)) return HL_ERR_LICENSE;
    if (!REMOTE(db))
        return hl_local_post_payment_assigned(
            db, is_receipt, contact_id, cash_account_id, amount, date,
            alloc_document_id, assigned_user_id, idempotency_key, out_id);
    char generated[96] = "";
    const char *idem = idempotency_key;
    if (!idem || !*idem) {
        static volatile long counter = 0;
#if defined(_WIN32)
        long c = InterlockedIncrement(&counter);
#else
        long c = __sync_add_and_fetch(&counter, 1);
#endif
        snprintf(generated, sizeof generated, "net-pay-%.40s-%lld-%ld",
                 db->remote->username, (long long)time(NULL), c);
        idem = generated;
    }
    REQ_BEGIN;
    buf_i64(&req, is_receipt);
    buf_i64(&req, contact_id);
    buf_i64(&req, cash_account_id);
    buf_i64(&req, amount);
    buf_str(&req, date);
    buf_i64(&req, alloc_document_id);
    buf_i64(&req, assigned_user_id);
    buf_str(&req, idem);
    REQ_END("post_payment", 0, out_id);
}
int hl_post_expense(hl_db *db, int is_income, const char *category,
                    int64_t cash_account_id, hl_money amount,
                    const char *date, int64_t contact_id, int64_t *out_id) {
    if (!REMOTE(db) && hl_license_guard(db)) return HL_ERR_LICENSE;
    if (!REMOTE(db))
        return hl_local_post_expense(db, is_income, category,
                                     cash_account_id, amount, date,
                                     contact_id, out_id);
    REQ_BEGIN;
    buf_i64(&req, is_income);
    buf_str(&req, category);
    buf_i64(&req, cash_account_id);
    buf_i64(&req, amount);
    buf_str(&req, date);
    buf_i64(&req, contact_id);
    REQ_END("post_expense", 0, out_id);
}
int hl_cash_transfer(hl_db *db, int64_t from_cash, int64_t to_cash,
                     hl_money amount, const char *date, int64_t *out_id) {
    if (!REMOTE(db) && hl_license_guard(db)) return HL_ERR_LICENSE;
    if (!REMOTE(db))
        return hl_local_cash_transfer(db, from_cash, to_cash, amount, date,
                                      out_id);
    REQ_BEGIN;
    buf_i64(&req, from_cash); buf_i64(&req, to_cash);
    buf_i64(&req, amount); buf_str(&req, date);
    REQ_END("cash_transfer", 0, out_id);
}
int hl_stock_adjust(hl_db *db, int64_t product_id, int64_t warehouse_id,
                    hl_qty delta_milli, hl_money unit_cost, const char *date,
                    const char *reason, int64_t *out_id) {
    if (!REMOTE(db) && hl_license_guard(db)) return HL_ERR_LICENSE;
    if (!REMOTE(db))
        return hl_local_stock_adjust(db, product_id, warehouse_id,
                                     delta_milli, unit_cost, date, reason,
                                     out_id);
    REQ_BEGIN;
    buf_i64(&req, product_id); buf_i64(&req, warehouse_id);
    buf_i64(&req, delta_milli); buf_i64(&req, unit_cost);
    buf_str(&req, date); buf_str(&req, reason);
    REQ_END("stock_adjust", 0, out_id);
}
int hl_opening_stock(hl_db *db, int64_t product_id, int64_t warehouse_id,
                     hl_qty qty_milli, hl_money unit_cost, const char *date,
                     int64_t *out_id) {
    if (!REMOTE(db) && hl_license_guard(db)) return HL_ERR_LICENSE;
    if (!REMOTE(db))
        return hl_local_opening_stock(db, product_id, warehouse_id, qty_milli,
                                      unit_cost, date, out_id);
    REQ_BEGIN;
    buf_i64(&req, product_id); buf_i64(&req, warehouse_id);
    buf_i64(&req, qty_milli); buf_i64(&req, unit_cost);
    buf_str(&req, date); buf_str(&req, "");
    REQ_END("opening_stock", 0, out_id);
}
int hl_stock_transfer(hl_db *db, int64_t product_id, int64_t from_wh,
                      int64_t to_wh, hl_qty qty_milli, const char *date,
                      int64_t *out_id) {
    if (!REMOTE(db) && hl_license_guard(db)) return HL_ERR_LICENSE;
    if (!REMOTE(db))
        return hl_local_stock_transfer(db, product_id, from_wh, to_wh,
                                       qty_milli, date, out_id);
    REQ_BEGIN;
    buf_i64(&req, product_id); buf_i64(&req, from_wh); buf_i64(&req, to_wh);
    buf_i64(&req, qty_milli); buf_str(&req, date);
    REQ_END("stock_transfer", 0, out_id);
}
int hl_create_cheque(hl_db *db, int is_received, int64_t contact_id,
                     const char *number, const char *bank, hl_money amount,
                     const char *due_date, int64_t *out_id) {
    if (!REMOTE(db) && hl_license_guard(db)) return HL_ERR_LICENSE;
    if (!REMOTE(db))
        return hl_local_create_cheque(db, is_received, contact_id, number,
                                      bank, amount, due_date, out_id);
    REQ_BEGIN;
    buf_i64(&req, is_received); buf_i64(&req, contact_id);
    buf_str(&req, number); buf_str(&req, bank);
    buf_i64(&req, amount); buf_str(&req, due_date);
    REQ_END("create_cheque", 0, out_id);
}
int hl_settle_cheque(hl_db *db, int64_t cheque_id, int64_t cash_account_id,
                     const char *date) {
    if (!REMOTE(db) && hl_license_guard(db)) return HL_ERR_LICENSE;
    if (!REMOTE(db))
        return hl_local_settle_cheque(db, cheque_id, cash_account_id, date);
    REQ_BEGIN;
    buf_i64(&req, cheque_id); buf_i64(&req, cash_account_id);
    buf_str(&req, date);
    REQ_END("settle_cheque", 0, NULL);
}
int hl_manual_journal(hl_db *db, const char *debit_code,
                      const char *credit_code, hl_money amount,
                      const char *date, const char *note, int64_t *out_id) {
    if (!REMOTE(db) && hl_license_guard(db)) return HL_ERR_LICENSE;
    if (!REMOTE(db))
        return hl_local_manual_journal(db, debit_code, credit_code, amount,
                                       date, note, out_id);
    REQ_BEGIN;
    buf_str(&req, debit_code); buf_str(&req, credit_code);
    buf_i64(&req, amount); buf_str(&req, date); buf_str(&req, note);
    REQ_END("manual_journal", 0, out_id);
}
int hl_void_document(hl_db *db, int64_t document_id, const char *reason) {
    if (!REMOTE(db) && hl_license_guard(db)) return HL_ERR_LICENSE;
    if (!REMOTE(db)) return hl_local_void_document(db, document_id, reason);
    REQ_BEGIN;
    buf_i64(&req, document_id); buf_str(&req, reason);
    REQ_END("void_document", 0, NULL);
}
int hl_opening_balance(hl_db *db, int64_t contact_id,
                       hl_money debit_minus_credit, const char *date,
                       int64_t *out_id) {
    if (!REMOTE(db) && hl_license_guard(db)) return HL_ERR_LICENSE;
    if (!REMOTE(db))
        return hl_local_opening_balance(db, contact_id, debit_minus_credit,
                                        date, out_id);
    REQ_BEGIN;
    buf_i64(&req, contact_id); buf_i64(&req, debit_minus_credit);
    buf_str(&req, date);
    REQ_END("opening_balance", 0, out_id);
}
int hl_close_fiscal_period(hl_db *db, const char *name, const char *start,
                           const char *end) {
    if (!REMOTE(db) && hl_license_guard(db)) return HL_ERR_LICENSE;
    if (!REMOTE(db)) return hl_local_close_fiscal_period(db, name, start, end);
    REQ_BEGIN;
    buf_str(&req, name); buf_str(&req, start); buf_str(&req, end);
    REQ_END("close_fiscal", 0, NULL);
}
int hl_contact_balance(hl_db *db, int64_t contact_id, hl_money *out) {
    if (!REMOTE(db)) return hl_local_contact_balance(db, contact_id, out);
    REQ_BEGIN;
    buf_i64(&req, contact_id);
    REQ_END("contact_balance", 1, out);
}
int hl_stock(hl_db *db, int64_t product_id, int64_t warehouse_id,
             hl_qty *qty_milli, hl_money *value) {
    if (!REMOTE(db))
        return hl_local_stock(db, product_id, warehouse_id, qty_milli, value);
    REQ_BEGIN;
    buf_i64(&req, product_id); buf_i64(&req, warehouse_id);
    Reader resp; Buf storage;
    int rc = rpc_call(db, "stock", &req, 1, &resp, &storage);
    buf_free(&req);
    if (rc == HL_OK) {
        if (qty_milli) *qty_milli = rd_i64(&resp);
        else rd_i64(&resp);
        if (value) *value = rd_i64(&resp);
    }
    buf_free(&storage);
    return rc;
}
int hl_net_sales(hl_db *db, hl_money *out) {
    if (!REMOTE(db)) return hl_local_net_sales(db, out);
    REQ_BEGIN;
    REQ_END("net_sales", 1, out);
}
int hl_cogs(hl_db *db, hl_money *out) {
    if (!REMOTE(db)) return hl_local_cogs(db, out);
    REQ_BEGIN;
    REQ_END("cogs", 1, out);
}
int hl_journals_balanced(hl_db *db, int *balanced) {
    if (!REMOTE(db)) return hl_local_journals_balanced(db, balanced);
    int64_t v = 0;
    REQ_BEGIN;
    int rc = rpc_id(db, "journals_balanced", &req, 1, &v);
    buf_free(&req);
    if (balanced) *balanced = (int)v;
    return rc;
}
int hl_dashboard_data(hl_db *db, hl_dashboard *out) {
    if (!REMOTE(db)) return hl_local_dashboard_data(db, out);
    REQ_BEGIN;
    Reader resp; Buf storage;
    int rc = rpc_call(db, "dashboard", &req, 1, &resp, &storage);
    buf_free(&req);
    if (rc == HL_OK && out) {
        out->net_sales = rd_i64(&resp);
        out->receivable = rd_i64(&resp);
        out->payable = rd_i64(&resp);
        out->inventory_value = rd_i64(&resp);
        out->low_stock_count = (int)rd_i64(&resp);
        out->overdue_count = (int)rd_i64(&resp);
    }
    buf_free(&storage);
    return rc;
}
int hl_chart_data(hl_db *db, hl_chart *out) {
    if (!REMOTE(db)) return hl_local_chart_data(db, out);
    REQ_BEGIN;
    Reader resp; Buf storage;
    int rc = rpc_call(db, "chart", &req, 1, &resp, &storage);
    buf_free(&req);
    if (rc == HL_OK && out) {
        memset(out, 0, sizeof *out);
        for (int i = 0; i < 6; i++) {
            out->sales[i] = rd_i64(&resp);
            out->purchases[i] = rd_i64(&resp);
            rd_str_into(&resp, out->labels[i], sizeof out->labels[i]);
        }
    }
    buf_free(&storage);
    return rc;
}
int hl_dashboard_home_data(hl_db *db, int range_mode, hl_dashboard_home *out) {
    if (!REMOTE(db)) return hl_local_dashboard_home_data(db, range_mode, out);
    REQ_BEGIN;
    buf_i64(&req, range_mode);
    Reader resp; Buf storage;
    int rc = rpc_call(db, "dashboard_home", &req, 1, &resp, &storage);
    buf_free(&req);
    if (rc == HL_OK && out) {
        memset(out, 0, sizeof *out);
        rd_str_into(&resp, out->range_from, sizeof out->range_from);
        rd_str_into(&resp, out->range_to, sizeof out->range_to);
        out->sales_today = rd_i64(&resp);
        out->sales_yesterday = rd_i64(&resp);
        out->cash_in_today = rd_i64(&resp);
        out->cash_in_yesterday = rd_i64(&resp);
        out->cash_out_today = rd_i64(&resp);
        out->cash_out_yesterday = rd_i64(&resp);
        for (int i = 0; i < 14; i++) {
            out->spark_sales[i] = rd_i64(&resp);
            out->spark_in[i] = rd_i64(&resp);
            out->spark_out[i] = rd_i64(&resp);
        }
        for (int i = 0; i < 7; i++) {
            out->month_sales[i] = rd_i64(&resp);
            out->month_profit[i] = rd_i64(&resp);
            rd_str_into(&resp, out->month_labels[i],
                        sizeof out->month_labels[i]);
        }
        out->expense_count = (int)rd_i64(&resp);
        out->expense_total = rd_i64(&resp);
        for (int i = 0; i < 8; i++) {
            rd_str_into(&resp, out->expense_labels[i],
                        sizeof out->expense_labels[i]);
            out->expense_amounts[i] = rd_i64(&resp);
        }
        out->account_count = (int)rd_i64(&resp);
        for (int i = 0; i < 6; i++) {
            rd_str_into(&resp, out->account_names[i],
                        sizeof out->account_names[i]);
            rd_str_into(&resp, out->account_kinds[i],
                        sizeof out->account_kinds[i]);
            out->account_balances[i] = rd_i64(&resp);
        }
        out->txn_count = (int)rd_i64(&resp);
        for (int i = 0; i < 8; i++) {
            out->txn_doc_ids[i] = rd_i64(&resp);
            rd_str_into(&resp, out->txn_dates[i], sizeof out->txn_dates[i]);
            rd_str_into(&resp, out->txn_descs[i], sizeof out->txn_descs[i]);
            out->txn_dirs[i] = (int)rd_i64(&resp);
            out->txn_amounts[i] = rd_i64(&resp);
        }
        out->activity_count = (int)rd_i64(&resp);
        for (int i = 0; i < 6; i++) {
            out->activity_doc_ids[i] = rd_i64(&resp);
            rd_str_into(&resp, out->activity_descs[i],
                        sizeof out->activity_descs[i]);
            rd_str_into(&resp, out->activity_times[i],
                        sizeof out->activity_times[i]);
        }
    }
    buf_free(&storage);
    return rc;
}
static int remote_table(hl_db *db, const char *method, const char *route,
                        const char *from, const char *to, hl_table *out) {
    REQ_BEGIN;
    buf_str(&req, route); buf_str(&req, from); buf_str(&req, to);
    Reader resp; Buf storage;
    int rc = rpc_call(db, method, &req, 1, &resp, &storage);
    buf_free(&req);
    if (rc == HL_OK) rc = dec_table(&resp, out);
    buf_free(&storage);
    return rc;
}
int hl_route_table(hl_db *db, const char *route_id, hl_table *out) {
    if (!REMOTE(db)) return hl_local_route_table(db, route_id, out);
    return remote_table(db, "route_table", route_id, NULL, NULL, out);
}
int hl_report_table(hl_db *db, const char *route_id, const char *from_iso,
                    const char *to_iso, hl_table *out) {
    if (!REMOTE(db))
        return hl_local_report_table(db, route_id, from_iso, to_iso, out);
    return remote_table(db, "report_table", route_id, from_iso, to_iso, out);
}
int hl_export_route_csv(hl_db *db, const char *route_id, const char *path) {
    if (!REMOTE(db)) return hl_local_export_route_csv(db, route_id, path);
    hl_table t;
    int rc = hl_route_table(db, route_id, &t);
    if (rc != HL_OK) return rc;
    FILE *f = fopen(path, "wb");
    if (!f) {
        hl_table_free(&t);
        return hl_fail(db, HL_ERR, "cannot open export file");
    }
    fputs("\xEF\xBB\xBF", f);
    for (int r = 0; r < t.rows; r++) {
        for (int c = 0; c < t.cols; c++) {
            if (c) fputc(',', f);
            fprintf(f, "\"%s\"", t.cells[r * t.cols + c]);
        }
        fputc('\n', f);
    }
    fclose(f);
    hl_table_free(&t);
    return HL_OK;
}
static int write_bytes_file(hl_db *db, const char *path,
                            const unsigned char *bytes, size_t len) {
    FILE *f = fopen(path, "wb");
    if (!f) return hl_fail(db, HL_ERR, "cannot create PDF file");
    int ok = len == 0 || fwrite(bytes, 1, len, f) == len;
    if (fclose(f) != 0) ok = 0;
    return ok ? HL_OK : hl_fail(db, HL_ERR, "cannot create PDF file");
}
int hl_export_invoice_pdf(hl_db *db, int64_t document_id, const char *path,
                          int page_size) {
    if (!REMOTE(db))
        return hl_local_export_invoice_pdf(db, document_id, path, page_size);
    REQ_BEGIN;
    buf_i64(&req, document_id); buf_i64(&req, page_size);
    Reader resp; Buf storage;
    int rc = rpc_call(db, "export_invoice_pdf", &req, 0, &resp, &storage);
    buf_free(&req);
    if (rc == HL_OK) {
        size_t len = 0;
        unsigned char *bytes = rd_blob(&resp, &len);
        if (resp.err || !bytes) rc = hl_fail(db, HL_ERR, "malformed host response");
        else rc = write_bytes_file(db, path, bytes, len);
        free(bytes);
    }
    buf_free(&storage);
    return rc;
}
int hl_export_report_pdf(hl_db *db, const char *route_id, const char *title,
                         const char *const *headers, int nheaders,
                         const char *from_iso, const char *to_iso,
                         const char *path) {
    if (!REMOTE(db))
        return hl_local_export_report_pdf(db, route_id, title, headers,
                                          nheaders, from_iso, to_iso, path);
    REQ_BEGIN;
    buf_str(&req, route_id); buf_str(&req, title);
    buf_i64(&req, nheaders);
    for (int i = 0; i < nheaders; i++) buf_str(&req, headers[i]);
    buf_str(&req, from_iso); buf_str(&req, to_iso);
    Reader resp; Buf storage;
    int rc = rpc_call(db, "export_report_pdf", &req, 0, &resp, &storage);
    buf_free(&req);
    if (rc == HL_OK) {
        size_t len = 0;
        unsigned char *bytes = rd_blob(&resp, &len);
        if (resp.err || !bytes) rc = hl_fail(db, HL_ERR, "malformed host response");
        else rc = write_bytes_file(db, path, bytes, len);
        free(bytes);
    }
    buf_free(&storage);
    return rc;
}
int hl_latest_invoice_id(hl_db *db, int64_t *out_id) {
    if (!REMOTE(db)) return hl_local_latest_invoice_id(db, out_id);
    REQ_BEGIN;
    REQ_END("latest_invoice", 1, out_id);
}
int hl_list_products(hl_db *db, hl_product_info *out, int cap, int *count) {
    if (!REMOTE(db)) return hl_local_list_products(db, out, cap, count);
    REQ_BEGIN;
    buf_i64(&req, cap);
    Reader resp; Buf storage;
    int rc = rpc_call(db, "list_products", &req, 1, &resp, &storage);
    buf_free(&req);
    if (rc == HL_OK) {
        int n = (int)rd_i64(&resp);
        int fill = n < cap ? n : cap;
        for (int i = 0; i < n; i++) {
            int64_t id = rd_i64(&resp);
            char name[128], sku[64], barcode[64];
            rd_str_into(&resp, name, sizeof name);
            rd_str_into(&resp, sku, sizeof sku);
            rd_str_into(&resp, barcode, sizeof barcode);
            int64_t sell = rd_i64(&resp), buy = rd_i64(&resp);
            int64_t stock = rd_i64(&resp);
            if (i < fill) {
                memset(&out[i], 0, sizeof out[i]);
                out[i].id = id;
                snprintf(out[i].name, sizeof out[i].name, "%s", name);
                snprintf(out[i].sku, sizeof out[i].sku, "%s", sku);
                snprintf(out[i].barcode, sizeof out[i].barcode, "%s", barcode);
                out[i].sale_price = sell;
                out[i].purchase_price = buy;
                out[i].stock_milli = stock;
            }
        }
        if (count) *count = fill;
        if (resp.err) rc = HL_ERR;
    }
    buf_free(&storage);
    return rc;
}
static int remote_named(hl_db *db, const char *method, hl_named *out,
                        int cap, int *count) {
    REQ_BEGIN;
    buf_i64(&req, cap);
    Reader resp; Buf storage;
    int rc = rpc_call(db, method, &req, 1, &resp, &storage);
    buf_free(&req);
    if (rc == HL_OK) rc = dec_named(&resp, out, cap, count);
    buf_free(&storage);
    return rc;
}
int hl_list_contacts(hl_db *db, hl_named *out, int cap, int *count) {
    if (!REMOTE(db)) return hl_local_list_contacts(db, out, cap, count);
    return remote_named(db, "list_contacts", out, cap, count);
}
int hl_list_warehouses(hl_db *db, hl_named *out, int cap, int *count) {
    if (!REMOTE(db)) return hl_local_list_warehouses(db, out, cap, count);
    return remote_named(db, "list_warehouses", out, cap, count);
}
int hl_list_cash_accounts(hl_db *db, hl_named *out, int cap, int *count) {
    if (!REMOTE(db)) return hl_local_list_cash_accounts(db, out, cap, count);
    return remote_named(db, "list_cash", out, cap, count);
}
int hl_list_local_users(hl_db *db, hl_named *out, int cap, int *count) {
    if (!REMOTE(db)) return hl_local_list_local_users(db, out, cap, count);
    return remote_named(db, "list_users", out, cap, count);
}
int hl_list_assignable_users(hl_db *db, hl_named *out, int cap, int *count) {
    if (!REMOTE(db)) return hl_local_list_assignable_users(db, out, cap, count);
    return remote_named(db, "list_assignable_users", out, cap, count);
}
int hl_current_user_id(hl_db *db, int64_t *out_id) {
    if (!REMOTE(db)) return hl_local_current_user_id(db, out_id);
    REQ_BEGIN;
    REQ_END("current_user", 1, out_id);
}
static void dec_profile(Reader *resp, hl_user_profile *p) {
    memset(p, 0, sizeof *p);
    p->id = rd_i64(resp);
    rd_str_into(resp, p->username, sizeof p->username);
    rd_str_into(resp, p->display_name, sizeof p->display_name);
    rd_str_into(resp, p->role, sizeof p->role);
    p->active = (int)rd_i64(resp);
    p->protected_account = (int)rd_i64(resp);
    p->invoice_count = (int)rd_i64(resp);
    p->receipt_count = (int)rd_i64(resp);
    p->payment_count = (int)rd_i64(resp);
    p->return_count = (int)rd_i64(resp);
    p->standalone_count = (int)rd_i64(resp);
    p->invoice_total = rd_i64(resp);
    p->receipt_total = rd_i64(resp);
    p->payment_total = rd_i64(resp);
    p->open_amount = rd_i64(resp);
}
int hl_user_profile_get(hl_db *db, int64_t user_id, hl_user_profile *out) {
    if (!REMOTE(db)) return hl_local_user_profile_get(db, user_id, out);
    REQ_BEGIN;
    buf_i64(&req, user_id);
    Reader resp; Buf storage;
    int rc = rpc_call(db, "user_profile", &req, 1, &resp, &storage);
    buf_free(&req);
    if (rc == HL_OK && out) {
        dec_profile(&resp, out);
        if (resp.err) rc = HL_ERR;
    }
    buf_free(&storage);
    return rc;
}
int hl_list_user_profiles(hl_db *db, hl_user_profile *out, int cap,
                          int *count) {
    if (!REMOTE(db)) return hl_local_list_user_profiles(db, out, cap, count);
    REQ_BEGIN;
    buf_i64(&req, cap);
    Reader resp; Buf storage;
    int rc = rpc_call(db, "list_user_profiles", &req, 1, &resp, &storage);
    buf_free(&req);
    if (rc == HL_OK) {
        int n = (int)rd_i64(&resp);
        int fill = n < cap ? n : cap;
        for (int i = 0; i < n; i++) {
            hl_user_profile prof;
            dec_profile(&resp, &prof);
            if (i < fill && out) out[i] = prof;
        }
        if (count) *count = fill;
        if (resp.err) rc = HL_ERR;
    }
    buf_free(&storage);
    return rc;
}
int hl_user_profile_timeline(hl_db *db, int64_t user_id, int filter,
                             int descending, hl_profile_event *out, int cap,
                             int *count) {
    if (!REMOTE(db))
        return hl_local_user_profile_timeline(db, user_id, filter,
                                              descending, out, cap, count);
    REQ_BEGIN;
    buf_i64(&req, user_id);
    buf_i64(&req, filter);
    buf_i64(&req, descending);
    buf_i64(&req, cap);
    Reader resp; Buf storage;
    int rc = rpc_call(db, "user_timeline", &req, 1, &resp, &storage);
    buf_free(&req);
    if (rc == HL_OK) {
        int n = (int)rd_i64(&resp);
        int fill = n < cap ? n : cap;
        for (int i = 0; i < n; i++) {
            hl_profile_event ev;
            memset(&ev, 0, sizeof ev);
            ev.type = (int)rd_i64(&resp);
            ev.document_id = rd_i64(&resp);
            ev.related_document_id = rd_i64(&resp);
            ev.kind = (int)rd_i64(&resp);
            ev.is_receipt = (int)rd_i64(&resp);
            rd_str_into(&resp, ev.number, sizeof ev.number);
            rd_str_into(&resp, ev.contact, sizeof ev.contact);
            rd_str_into(&resp, ev.cash_account, sizeof ev.cash_account);
            rd_str_into(&resp, ev.status, sizeof ev.status);
            ev.created_by_user_id = rd_i64(&resp);
            ev.assigned_user_id = rd_i64(&resp);
            rd_str_into(&resp, ev.created_by, sizeof ev.created_by);
            rd_str_into(&resp, ev.assigned_to, sizeof ev.assigned_to);
            ev.total = rd_i64(&resp);
            ev.amount = rd_i64(&resp);
            ev.remaining = rd_i64(&resp);
            ev.paid = rd_i64(&resp);
            rd_str_into(&resp, ev.created_at, sizeof ev.created_at);
            rd_str_into(&resp, ev.created_at_jalali,
                        sizeof ev.created_at_jalali);
            ev.item_count = (int)rd_i64(&resp);
            ev.payment_count = (int)rd_i64(&resp);
            ev.attachment_count = (int)rd_i64(&resp);
            ev.first_attachment_id = rd_i64(&resp);
            if (i < fill && out) out[i] = ev;
        }
        if (count) *count = fill;
        if (resp.err) rc = HL_ERR;
    }
    buf_free(&storage);
    return rc;
}
static void dec_buyer_profile(Reader *resp, hl_buyer_profile *p) {
    memset(p, 0, sizeof *p);
    p->id = rd_i64(resp);
    rd_str_into(resp, p->code, sizeof p->code);
    rd_str_into(resp, p->name, sizeof p->name);
    rd_str_into(resp, p->company, sizeof p->company);
    rd_str_into(resp, p->kind, sizeof p->kind);
    rd_str_into(resp, p->phone, sizeof p->phone);
    rd_str_into(resp, p->mobile, sizeof p->mobile);
    rd_str_into(resp, p->national_id, sizeof p->national_id);
    rd_str_into(resp, p->tax_id, sizeof p->tax_id);
    rd_str_into(resp, p->address, sizeof p->address);
    p->archived = (int)rd_i64(resp);
    p->balance = rd_i64(resp);
    p->invoice_count = (int)rd_i64(resp);
    p->payment_count = (int)rd_i64(resp);
    p->return_count = (int)rd_i64(resp);
    p->standalone_count = (int)rd_i64(resp);
    p->attachment_count = (int)rd_i64(resp);
    p->invoiced_total = rd_i64(resp);
    p->paid_total = rd_i64(resp);
    p->standalone_total = rd_i64(resp);
    p->returns_total = rd_i64(resp);
    p->open_amount = rd_i64(resp);
}
int hl_buyer_profile_get(hl_db *db, int64_t contact_id,
                         hl_buyer_profile *out) {
    if (!REMOTE(db)) return hl_local_buyer_profile_get(db, contact_id, out);
    REQ_BEGIN;
    buf_i64(&req, contact_id);
    Reader resp; Buf storage;
    int rc = rpc_call(db, "buyer_profile", &req, 1, &resp, &storage);
    buf_free(&req);
    if (rc == HL_OK && out) {
        dec_buyer_profile(&resp, out);
        if (resp.err) rc = HL_ERR;
    }
    buf_free(&storage);
    return rc;
}
int hl_buyer_profile_timeline(hl_db *db, int64_t contact_id, int filter,
                              int descending, hl_buyer_event *out,
                              int cap, int *count) {
    if (!REMOTE(db))
        return hl_local_buyer_profile_timeline(db, contact_id, filter,
                                               descending, out, cap, count);
    REQ_BEGIN;
    buf_i64(&req, contact_id);
    buf_i64(&req, filter);
    buf_i64(&req, descending);
    buf_i64(&req, cap);
    Reader resp; Buf storage;
    int rc = rpc_call(db, "buyer_timeline", &req, 1, &resp, &storage);
    buf_free(&req);
    if (rc == HL_OK) {
        int n = (int)rd_i64(&resp);
        int fill = n < cap ? n : cap;
        for (int i = 0; i < n; i++) {
            hl_profile_event ev;
            memset(&ev, 0, sizeof ev);
            ev.type = (int)rd_i64(&resp);
            ev.document_id = rd_i64(&resp);
            ev.related_document_id = rd_i64(&resp);
            ev.kind = (int)rd_i64(&resp);
            ev.is_receipt = (int)rd_i64(&resp);
            rd_str_into(&resp, ev.number, sizeof ev.number);
            rd_str_into(&resp, ev.contact, sizeof ev.contact);
            rd_str_into(&resp, ev.cash_account, sizeof ev.cash_account);
            rd_str_into(&resp, ev.status, sizeof ev.status);
            ev.created_by_user_id = rd_i64(&resp);
            ev.assigned_user_id = rd_i64(&resp);
            rd_str_into(&resp, ev.created_by, sizeof ev.created_by);
            rd_str_into(&resp, ev.assigned_to, sizeof ev.assigned_to);
            ev.total = rd_i64(&resp);
            ev.amount = rd_i64(&resp);
            ev.remaining = rd_i64(&resp);
            ev.paid = rd_i64(&resp);
            rd_str_into(&resp, ev.created_at, sizeof ev.created_at);
            rd_str_into(&resp, ev.created_at_jalali,
                        sizeof ev.created_at_jalali);
            ev.item_count = (int)rd_i64(&resp);
            ev.payment_count = (int)rd_i64(&resp);
            ev.attachment_count = (int)rd_i64(&resp);
            ev.first_attachment_id = rd_i64(&resp);
            if (i < fill && out) out[i] = ev;
        }
        if (count) *count = fill;
        if (resp.err) rc = HL_ERR;
    }
    buf_free(&storage);
    return rc;
}
int hl_document_payments(hl_db *db, int64_t document_id,
                         hl_profile_event *out, int cap, int *count) {
    if (!REMOTE(db))
        return hl_local_document_payments(db, document_id, out, cap, count);
    REQ_BEGIN;
    buf_i64(&req, document_id);
    buf_i64(&req, cap);
    Reader resp; Buf storage;
    int rc = rpc_call(db, "document_payments", &req, 1, &resp, &storage);
    buf_free(&req);
    if (rc == HL_OK) {
        int n = (int)rd_i64(&resp);
        int fill = n < cap ? n : cap;
        for (int i = 0; i < n; i++) {
            hl_profile_event ev;
            memset(&ev, 0, sizeof ev);
            ev.type = (int)rd_i64(&resp);
            ev.document_id = rd_i64(&resp);
            ev.related_document_id = rd_i64(&resp);
            ev.kind = (int)rd_i64(&resp);
            ev.is_receipt = (int)rd_i64(&resp);
            rd_str_into(&resp, ev.number, sizeof ev.number);
            rd_str_into(&resp, ev.contact, sizeof ev.contact);
            rd_str_into(&resp, ev.cash_account, sizeof ev.cash_account);
            rd_str_into(&resp, ev.status, sizeof ev.status);
            ev.created_by_user_id = rd_i64(&resp);
            ev.assigned_user_id = rd_i64(&resp);
            rd_str_into(&resp, ev.created_by, sizeof ev.created_by);
            rd_str_into(&resp, ev.assigned_to, sizeof ev.assigned_to);
            ev.total = rd_i64(&resp);
            ev.amount = rd_i64(&resp);
            ev.remaining = rd_i64(&resp);
            ev.paid = rd_i64(&resp);
            rd_str_into(&resp, ev.created_at, sizeof ev.created_at);
            rd_str_into(&resp, ev.created_at_jalali,
                        sizeof ev.created_at_jalali);
            ev.item_count = (int)rd_i64(&resp);
            ev.payment_count = (int)rd_i64(&resp);
            ev.attachment_count = (int)rd_i64(&resp);
            ev.first_attachment_id = rd_i64(&resp);
            if (i < fill && out) out[i] = ev;
        }
        if (count) *count = fill;
        if (resp.err) rc = HL_ERR;
    }
    buf_free(&storage);
    return rc;
}
int hl_contact_details_get(hl_db *db, int64_t contact_id,
                           hl_contact_details *out) {
    if (!REMOTE(db)) return hl_local_contact_details_get(db, contact_id, out);
    REQ_BEGIN;
    buf_i64(&req, contact_id);
    Reader resp; Buf storage;
    int rc = rpc_call(db, "contact_details", &req, 1, &resp, &storage);
    buf_free(&req);
    if (rc == HL_OK && out) {
        memset(out, 0, sizeof *out);
        rd_str_into(&resp, out->company, sizeof out->company);
        rd_str_into(&resp, out->phone, sizeof out->phone);
        rd_str_into(&resp, out->mobile, sizeof out->mobile);
        rd_str_into(&resp, out->national_id, sizeof out->national_id);
        rd_str_into(&resp, out->tax_id, sizeof out->tax_id);
        rd_str_into(&resp, out->address, sizeof out->address);
        if (resp.err) rc = HL_ERR;
    }
    buf_free(&storage);
    return rc;
}
int hl_contact_details_update(hl_db *db, int64_t contact_id,
                              const hl_contact_details *details) {
    if (!REMOTE(db) && hl_license_guard(db)) return HL_ERR_LICENSE;
    if (!REMOTE(db))
        return hl_local_contact_details_update(db, contact_id, details);
    REQ_BEGIN;
    buf_i64(&req, contact_id);
    buf_str(&req, details ? details->company : "");
    buf_str(&req, details ? details->phone : "");
    buf_str(&req, details ? details->mobile : "");
    buf_str(&req, details ? details->national_id : "");
    buf_str(&req, details ? details->tax_id : "");
    buf_str(&req, details ? details->address : "");
    REQ_END("contact_details_update", 0, NULL);
}
static void dec_attachment_info(Reader *resp, hl_attachment_info *a) {
    memset(a, 0, sizeof *a);
    a->id = rd_i64(resp);
    a->document_id = rd_i64(resp);
    a->payment_id = rd_i64(resp);
    a->payment_document_id = rd_i64(resp);
    a->contact_id = rd_i64(resp);
    rd_str_into(resp, a->filename, sizeof a->filename);
    rd_str_into(resp, a->mime, sizeof a->mime);
    a->size = rd_i64(resp);
    rd_str_into(resp, a->sha256, sizeof a->sha256);
    rd_str_into(resp, a->note, sizeof a->note);
    a->created_by_user_id = rd_i64(resp);
    a->assigned_user_id = rd_i64(resp);
    rd_str_into(resp, a->created_by, sizeof a->created_by);
    rd_str_into(resp, a->assigned_to, sizeof a->assigned_to);
    rd_str_into(resp, a->created_at, sizeof a->created_at);
    rd_str_into(resp, a->created_at_jalali, sizeof a->created_at_jalali);
}
int hl_attachment_add(hl_db *db, int64_t document_id,
                      int64_t payment_document_id, const char *filename,
                      const unsigned char *data, size_t size,
                      const char *note, int64_t assigned_user_id,
                      int64_t *out_id) {
    if (!REMOTE(db) && hl_license_guard(db)) return HL_ERR_LICENSE;
    if (!REMOTE(db))
        return hl_local_attachment_add(db, document_id, payment_document_id,
                                       filename, data, size, note,
                                       assigned_user_id, out_id);
    if (!data || size > (size_t)HL_ATTACHMENT_MAX_BYTES)
        return hl_fail(db, HL_ERR_VALIDATION,
                       "حجم اسکرین‌شات پرداخت بیش از ۱۰ مگابایت است.");
    REQ_BEGIN;
    buf_i64(&req, document_id);
    buf_i64(&req, payment_document_id);
    buf_str(&req, filename);
    buf_bytes(&req, data, size);
    buf_str(&req, note);
    buf_i64(&req, assigned_user_id);
    REQ_END("attachment_add", 0, out_id);
}
int hl_attachment_list(hl_db *db, int64_t document_id,
                       hl_attachment_info *out, int cap, int *count) {
    if (!REMOTE(db))
        return hl_local_attachment_list(db, document_id, out, cap, count);
    REQ_BEGIN;
    buf_i64(&req, document_id);
    buf_i64(&req, cap);
    Reader resp; Buf storage;
    int rc = rpc_call(db, "attachment_list", &req, 1, &resp, &storage);
    buf_free(&req);
    if (rc == HL_OK) {
        int n = (int)rd_i64(&resp);
        int fill = n < cap ? n : cap;
        for (int i = 0; i < n; i++) {
            hl_attachment_info info;
            dec_attachment_info(&resp, &info);
            if (i < fill && out) out[i] = info;
        }
        if (count) *count = fill;
        if (resp.err) rc = HL_ERR;
    }
    buf_free(&storage);
    return rc;
}
int hl_attachment_get(hl_db *db, int64_t attachment_id,
                      hl_attachment_info *info_out,
                      unsigned char **data_out, size_t *size_out) {
    if (data_out) *data_out = NULL;
    if (size_out) *size_out = 0;
    if (!REMOTE(db))
        return hl_local_attachment_get(db, attachment_id, info_out,
                                       data_out, size_out);
    REQ_BEGIN;
    buf_i64(&req, attachment_id);
    Reader resp; Buf storage;
    int rc = rpc_call(db, "attachment_get", &req, 0, &resp, &storage);
    buf_free(&req);
    if (rc == HL_OK) {
        hl_attachment_info info;
        dec_attachment_info(&resp, &info);
        size_t bytes_len = 0;
        unsigned char *bytes = rd_blob(&resp, &bytes_len);
        if (resp.err || bytes_len > (size_t)HL_ATTACHMENT_MAX_BYTES) {
            free(bytes);
            rc = HL_ERR;
        } else {
            if (info_out) *info_out = info;
            if (size_out) *size_out = bytes_len;
            if (data_out) *data_out = bytes;
            else free(bytes);
        }
    }
    buf_free(&storage);
    return rc;
}
int hl_attachment_delete(hl_db *db, int64_t attachment_id) {
    if (!REMOTE(db) && hl_license_guard(db)) return HL_ERR_LICENSE;
    if (!REMOTE(db)) return hl_local_attachment_delete(db, attachment_id);
    REQ_BEGIN;
    buf_i64(&req, attachment_id);
    REQ_END("attachment_delete", 0, NULL);
}
int hl_set_contact_archived(hl_db *db, int64_t contact_id, int archived) {
    if (!REMOTE(db) && hl_license_guard(db)) return HL_ERR_LICENSE;
    if (!REMOTE(db))
        return hl_local_set_contact_archived(db, contact_id, archived);
    REQ_BEGIN;
    buf_i64(&req, contact_id); buf_i64(&req, archived);
    REQ_END("set_contact_archived", 0, NULL);
}
int hl_set_product_active(hl_db *db, int64_t product_id, int active) {
    if (!REMOTE(db) && hl_license_guard(db)) return HL_ERR_LICENSE;
    if (!REMOTE(db)) return hl_local_set_product_active(db, product_id, active);
    REQ_BEGIN;
    buf_i64(&req, product_id); buf_i64(&req, active);
    REQ_END("set_product_active", 0, NULL);
}
int hl_update_contact(hl_db *db, int64_t id, const char *name,
                      const char *kind, const char *phone,
                      hl_money credit_limit) {
    if (!REMOTE(db) && hl_license_guard(db)) return HL_ERR_LICENSE;
    if (!REMOTE(db))
        return hl_local_update_contact(db, id, name, kind, phone, credit_limit);
    REQ_BEGIN;
    buf_i64(&req, id); buf_str(&req, name); buf_str(&req, kind);
    buf_str(&req, phone); buf_i64(&req, credit_limit);
    REQ_END("update_contact", 0, NULL);
}
int hl_update_product(hl_db *db, int64_t id, const char *name,
                      const char *unit, hl_money purchase_price,
                      hl_money sale_price, hl_qty low_stock_milli) {
    if (!REMOTE(db) && hl_license_guard(db)) return HL_ERR_LICENSE;
    if (!REMOTE(db))
        return hl_local_update_product(db, id, name, unit, purchase_price,
                                       sale_price, low_stock_milli);
    REQ_BEGIN;
    buf_i64(&req, id); buf_str(&req, name); buf_str(&req, unit);
    buf_i64(&req, purchase_price); buf_i64(&req, sale_price);
    buf_i64(&req, low_stock_milli);
    REQ_END("update_product", 0, NULL);
}
int hl_product_by_barcode(hl_db *db, const char *code, hl_product_info *out) {
    if (!REMOTE(db)) return hl_local_product_by_barcode(db, code, out);
    REQ_BEGIN;
    buf_str(&req, code);
    Reader resp; Buf storage;
    int rc = rpc_call(db, "product_by_barcode", &req, 1, &resp, &storage);
    buf_free(&req);
    if (rc == HL_OK && out) {
        memset(out, 0, sizeof *out);
        out->id = rd_i64(&resp);
        rd_str_into(&resp, out->name, sizeof out->name);
        rd_str_into(&resp, out->sku, sizeof out->sku);
        rd_str_into(&resp, out->barcode, sizeof out->barcode);
        out->sale_price = rd_i64(&resp);
        out->purchase_price = rd_i64(&resp);
        out->stock_milli = rd_i64(&resp);
        if (resp.err) rc = HL_ERR;
    }
    buf_free(&storage);
    return rc;
}
int hl_set_product_barcode(hl_db *db, int64_t product_id,
                           const char *barcode) {
    if (!REMOTE(db) && hl_license_guard(db)) return HL_ERR_LICENSE;
    if (!REMOTE(db)) return hl_local_set_product_barcode(db, product_id, barcode);
    REQ_BEGIN;
    buf_i64(&req, product_id); buf_str(&req, barcode);
    REQ_END("set_product_barcode", 0, NULL);
}
static int remote_find(hl_db *db, const char *method, const char *arg,
                       int64_t *out_id, int *out_kind) {
    REQ_BEGIN;
    buf_str(&req, arg);
    Reader resp; Buf storage;
    int rc = rpc_call(db, method, &req, 1, &resp, &storage);
    buf_free(&req);
    if (rc == HL_OK) {
        if (out_id) *out_id = rd_i64(&resp);
        else rd_i64(&resp);
        int64_t kind = rd_i64(&resp);
        if (out_kind) *out_kind = (int)kind;
    }
    buf_free(&storage);
    return rc;
}
int hl_find_contact_by_code(hl_db *db, const char *code, int64_t *out_id) {
    if (!REMOTE(db)) return hl_local_find_contact_by_code(db, code, out_id);
    return remote_find(db, "find_contact_code", code, out_id, NULL);
}
int hl_find_product_by_sku(hl_db *db, const char *sku, int64_t *out_id) {
    if (!REMOTE(db)) return hl_local_find_product_by_sku(db, sku, out_id);
    return remote_find(db, "find_product_sku", sku, out_id, NULL);
}
int hl_find_document_by_number(hl_db *db, const char *number, int64_t *out_id,
                               int *out_kind) {
    if (!REMOTE(db))
        return hl_local_find_document_by_number(db, number, out_id, out_kind);
    return remote_find(db, "find_document_number", number, out_id, out_kind);
}
int hl_find_cheque_by_number(hl_db *db, const char *number, int64_t *out_id) {
    if (!REMOTE(db)) return hl_local_find_cheque_by_number(db, number, out_id);
    return remote_find(db, "find_cheque_number", number, out_id, NULL);
}
int hl_find_cash_by_name(hl_db *db, const char *name, int64_t *out_id) {
    if (!REMOTE(db)) return hl_local_find_cash_by_name(db, name, out_id);
    return remote_find(db, "find_cash_name", name, out_id, NULL);
}
int hl_find_warehouse_by_code(hl_db *db, const char *code, int64_t *out_id) {
    if (!REMOTE(db))
        return hl_local_find_warehouse_by_code(db, code, out_id);
    return remote_find(db, "find_warehouse_code", code, out_id, NULL);
}
int hl_find_account_by_code(hl_db *db, const char *code, int64_t *out_id) {
    if (!REMOTE(db)) return hl_local_find_account_by_code(db, code, out_id);
    return remote_find(db, "find_account_code", code, out_id, NULL);
}
int hl_find_product_by_name(hl_db *db, const char *name, int64_t *out_id) {
    if (!REMOTE(db)) return hl_local_find_product_by_name(db, name, out_id);
    return remote_find(db, "find_product_name", name, out_id, NULL);
}
int hl_find_journal_by_number(hl_db *db, const char *number, int64_t *out_id) {
    if (!REMOTE(db)) return hl_local_find_journal_by_number(db, number, out_id);
    return remote_find(db, "find_journal_number", number, out_id, NULL);
}
int hl_create_account(hl_db *db, const char *code, const char *name,
                      const char *grp, const char *nature, int64_t *out_id) {
    if (!REMOTE(db) && hl_license_guard(db)) return HL_ERR_LICENSE;
    if (!REMOTE(db))
        return hl_local_create_account(db, code, name, grp, nature, out_id);
    REQ_BEGIN;
    buf_str(&req, code); buf_str(&req, name); buf_str(&req, grp);
    buf_str(&req, nature);
    REQ_END("create_account", 0, out_id);
}
int hl_create_user(hl_db *db, const char *username, const char *role,
                   int64_t *out_id) {
    if (!REMOTE(db) && hl_license_guard(db)) return HL_ERR_LICENSE;
    if (!REMOTE(db)) return hl_local_create_user(db, username, role, out_id);
    REQ_BEGIN;
    buf_str(&req, username); buf_str(&req, role);
    REQ_END("create_user", 0, out_id);
}
static int remote_scoped_table(hl_db *db, const char *method, int64_t id,
                               int tab, hl_table *out) {
    REQ_BEGIN;
    buf_i64(&req, id); buf_i64(&req, tab);
    Reader resp; Buf storage;
    int rc = rpc_call(db, method, &req, 1, &resp, &storage);
    buf_free(&req);
    if (rc == HL_OK) rc = dec_table(&resp, out);
    buf_free(&storage);
    return rc;
}
int hl_contact_documents_table(hl_db *db, int64_t contact_id, int tab,
                               hl_table *out) {
    if (!REMOTE(db))
        return hl_local_contact_documents_table(db, contact_id, tab, out);
    return remote_scoped_table(db, "contact_documents", contact_id, tab, out);
}
int hl_journal_lines_table(hl_db *db, int64_t journal_id, hl_table *out) {
    if (!REMOTE(db)) return hl_local_journal_lines_table(db, journal_id, out);
    return remote_scoped_table(db, "journal_lines", journal_id, 0, out);
}
int hl_stock_ledger_table(hl_db *db, int64_t product_id, hl_table *out) {
    if (!REMOTE(db)) return hl_local_stock_ledger_table(db, product_id, out);
    return remote_scoped_table(db, "stock_ledger", product_id, 0, out);
}
int hl_contact_ledger_table(hl_db *db, int64_t contact_id, hl_table *out) {
    if (!REMOTE(db))
        return hl_local_contact_ledger_table(db, contact_id, out);
    return remote_scoped_table(db, "contact_ledger", contact_id, 0, out);
}
int hl_document_lines_table(hl_db *db, int64_t document_id, hl_table *out) {
    if (!REMOTE(db))
        return hl_local_document_lines_table(db, document_id, out);
    return remote_scoped_table(db, "document_lines", document_id, 0, out);
}
int hl_document_info_get(hl_db *db, int64_t document_id,
                         hl_document_info *out) {
    if (!REMOTE(db)) return hl_local_document_info_get(db, document_id, out);
    REQ_BEGIN;
    buf_i64(&req, document_id);
    Reader resp; Buf storage;
    int rc = rpc_call(db, "document_info", &req, 1, &resp, &storage);
    buf_free(&req);
    if (rc == HL_OK && out) {
        memset(out, 0, sizeof *out);
        out->id = rd_i64(&resp);
        out->kind = (int)rd_i64(&resp);
        rd_str_into(&resp, out->number, sizeof out->number);
        rd_str_into(&resp, out->status, sizeof out->status);
        rd_str_into(&resp, out->date, sizeof out->date);
        rd_str_into(&resp, out->due_date, sizeof out->due_date);
        rd_str_into(&resp, out->contact, sizeof out->contact);
        rd_str_into(&resp, out->warehouse, sizeof out->warehouse);
        out->contact_id = rd_i64(&resp);
        out->warehouse_id = rd_i64(&resp);
        out->original_document_id = rd_i64(&resp);
        out->total = rd_i64(&resp);
        out->discount = rd_i64(&resp);
        out->item_discount = rd_i64(&resp);
        out->tax = rd_i64(&resp);
        out->paid = rd_i64(&resp);
        out->remaining = rd_i64(&resp);
        out->discount_bps = (int)rd_i64(&resp);
        rd_str_into(&resp, out->note, sizeof out->note);
        out->immediate_paid = rd_i64(&resp);
        out->created_by_user_id = rd_i64(&resp);
        out->assigned_user_id = rd_i64(&resp);
        rd_str_into(&resp, out->created_by, sizeof out->created_by);
        rd_str_into(&resp, out->assigned_to, sizeof out->assigned_to);
        rd_str_into(&resp, out->created_at, sizeof out->created_at);
        rd_str_into(&resp, out->created_at_jalali,
                    sizeof out->created_at_jalali);
        if (resp.err) rc = HL_ERR;
    }
    buf_free(&storage);
    return rc;
}
int hl_document_line_discount_bps(hl_db *db, int64_t document_id,
                                  int64_t product_id, int *out_bps) {
    if (!REMOTE(db))
        return hl_local_document_line_discount_bps(db, document_id,
                                                   product_id, out_bps);
    REQ_BEGIN;
    buf_i64(&req, document_id);
    buf_i64(&req, product_id);
    Reader resp; Buf storage;
    int rc = rpc_call(db, "document_line_discount", &req, 1, &resp,
                      &storage);
    buf_free(&req);
    if (rc == HL_OK && out_bps) {
        *out_bps = (int)rd_i64(&resp);
        if (resp.err) rc = HL_ERR;
    }
    buf_free(&storage);
    return rc;
}
int hl_duplicate_document(hl_db *db, int64_t document_id,
                          int64_t *out_draft_id) {
    if (!REMOTE(db) && hl_license_guard(db)) return HL_ERR_LICENSE;
    if (!REMOTE(db))
        return hl_local_duplicate_document(db, document_id, out_draft_id);
    REQ_BEGIN;
    buf_i64(&req, document_id);
    REQ_END("duplicate_document", 0, out_draft_id);
}
int hl_delete_draft(hl_db *db, int64_t document_id) {
    if (!REMOTE(db) && hl_license_guard(db)) return HL_ERR_LICENSE;
    if (!REMOTE(db)) return hl_local_delete_draft(db, document_id);
    REQ_BEGIN;
    buf_i64(&req, document_id);
    REQ_END("delete_draft", 0, NULL);
}
int hl_search_global(hl_db *db, const char *query, hl_search_result *out,
                     int cap, int *count) {
    if (!REMOTE(db)) return hl_local_search_global(db, query, out, cap, count);
    REQ_BEGIN;
    buf_str(&req, query); buf_i64(&req, cap);
    Reader resp; Buf storage;
    int rc = rpc_call(db, "search", &req, 1, &resp, &storage);
    buf_free(&req);
    if (rc == HL_OK) {
        int n = (int)rd_i64(&resp);
        int fill = n < cap ? n : cap;
        for (int i = 0; i < n; i++) {
            int64_t kind = rd_i64(&resp), id = rd_i64(&resp);
            char title[160], sub[160];
            rd_str_into(&resp, title, sizeof title);
            rd_str_into(&resp, sub, sizeof sub);
            if (i < fill) {
                memset(&out[i], 0, sizeof out[i]);
                out[i].kind = (int)kind;
                out[i].id = id;
                snprintf(out[i].title, sizeof out[i].title, "%s", title);
                snprintf(out[i].sub, sizeof out[i].sub, "%s", sub);
            }
        }
        if (count) *count = fill;
        if (resp.err) rc = HL_ERR;
    }
    buf_free(&storage);
    return rc;
}
int hl_notifications(hl_db *db, hl_notification *out, int cap, int *count) {
    if (!REMOTE(db)) return hl_local_notifications(db, out, cap, count);
    REQ_BEGIN;
    buf_i64(&req, cap);
    Reader resp; Buf storage;
    int rc = rpc_call(db, "notifications", &req, 1, &resp, &storage);
    buf_free(&req);
    if (rc == HL_OK) {
        int n = (int)rd_i64(&resp);
        int fill = n < cap ? n : cap;
        for (int i = 0; i < n; i++) {
            char title[160], detail[200], route[48];
            rd_str_into(&resp, title, sizeof title);
            rd_str_into(&resp, detail, sizeof detail);
            rd_str_into(&resp, route, sizeof route);
            if (i < fill) {
                memset(&out[i], 0, sizeof out[i]);
                snprintf(out[i].title, sizeof out[i].title, "%s", title);
                snprintf(out[i].detail, sizeof out[i].detail, "%s", detail);
                snprintf(out[i].route, sizeof out[i].route, "%s", route);
            }
        }
        if (count) *count = fill;
        if (resp.err) rc = HL_ERR;
    }
    buf_free(&storage);
    return rc;
}
/* Theme preferences are client-local: run the local implementation
 * against a throwaway in-memory DB seeded from the local store. */
static const char *THEME_KEYS_NET[] = {
    "ui.theme_mode", "ui.accent", "ui.accent_hex", "ui.font_size",
    "ui.table_font_size", "ui.icon_size", "ui.scale", "ui.zoom", "ui.density",
    "ui.radius", "ui.sidebar_width", "ui.sidebar_collapsed", "ui.zebra",
    "ui.grid", "ui.contrast", "ui.digits", "ui.language", "ui.direction",
    "ui.motion", NULL};
int hl_theme_export(hl_db *db, const char *path) {
    if (!REMOTE(db)) return hl_local_theme_export(db, path);
    char err[128] = "";
    hl_db *mem = hl_open(":memory:", err, sizeof err);
    if (!mem) return hl_fail(db, HL_ERR, "cannot open theme file for writing");
    for (int i = 0; THEME_KEYS_NET[i]; i++) {
        const char *v = kv_get(&db->remote->local, THEME_KEYS_NET[i]);
        if (v) hl_local_set_setting(mem, THEME_KEYS_NET[i], v);
    }
    int rc = hl_local_theme_export(mem, path);
    if (rc != HL_OK) { strncpy(db->err, mem->err, sizeof db->err - 1); db->err[sizeof db->err - 1] = 0; }
    hl_close(mem);
    return rc;
}
int hl_theme_import(hl_db *db, const char *path) {
    if (!REMOTE(db)) return hl_local_theme_import(db, path);
    char err[128] = "";
    hl_db *mem = hl_open(":memory:", err, sizeof err);
    if (!mem) return hl_fail(db, HL_ERR, "theme file not found");
    int rc = hl_local_theme_import(mem, path);
    if (rc == HL_OK) {
        for (int i = 0; THEME_KEYS_NET[i]; i++) {
            char v[128] = "";
            if (hl_local_get_setting(mem, THEME_KEYS_NET[i], v, sizeof v) ==
                HL_OK)
                kv_set(&db->remote->local, THEME_KEYS_NET[i], v);
        }
    } else {
        strncpy(db->err, mem->err, sizeof db->err - 1); db->err[sizeof db->err - 1] = 0;
    }
    hl_close(mem);
    return rc;
}
int hl_set_user_password(hl_db *db, const char *username,
                         const char *password) {
    if (!REMOTE(db)) return hl_local_set_user_password(db, username, password);
    REQ_BEGIN;
    buf_str(&req, username); buf_str(&req, password);
    REQ_END("set_user_password", 0, NULL);
}
int hl_verify_user_password(hl_db *db, const char *username,
                            const char *password) {
    if (!REMOTE(db))
        return hl_local_verify_user_password(db, username, password);
    REQ_BEGIN;
    buf_str(&req, username); buf_str(&req, password);
    REQ_END("verify_password", 0, NULL);
}
int hl_user_has_password(hl_db *db, const char *username) {
    if (!REMOTE(db)) return hl_local_user_has_password(db, username);
    int64_t v = 0;
    REQ_BEGIN;
    buf_str(&req, username);
    int rc = rpc_id(db, "user_has_password", &req, 1, &v);
    buf_free(&req);
    return rc == HL_OK ? (int)v : 0;
}
int hl_user_role(hl_db *db, const char *username, char *out, size_t cap) {
    if (!REMOTE(db)) return hl_local_user_role(db, username, out, cap);
    if (username && !strcmp(username, db->remote->username)) {
        if (out && cap) snprintf(out, cap, "%s", db->remote->role);
        return HL_OK;
    }
    REQ_BEGIN;
    buf_str(&req, username);
    Reader resp; Buf storage;
    int rc = rpc_call(db, "user_role", &req, 1, &resp, &storage);
    buf_free(&req);
    if (rc == HL_OK && out && cap) rd_str_into(&resp, out, cap);
    buf_free(&storage);
    return rc;
}
int hl_user_protection(hl_db *db, const char *username) {
    if (!REMOTE(db)) return hl_local_user_protection(db, username);
    if (username && !strcmp(username, db->remote->username)) return 1;
    int64_t v = -1;
    REQ_BEGIN;
    buf_str(&req, username);
    int rc = rpc_id(db, "user_protection", &req, 1, &v);
    buf_free(&req);
    return rc == HL_OK ? (int)v : -1;
}
int hl_startup_state(hl_db *db, hl_workspace_info *out) {
    if (!REMOTE(db)) return hl_local_startup_state(db, out);
    if (!out) return HL_ERR_VALIDATION;
    memset(out, 0, sizeof *out);
    out->state = HL_START_DASHBOARD;
    out->configured = 1;
    out->user_count = 1;
    out->protected_count = 1;
    snprintf(out->business_name, sizeof out->business_name, "%s",
             db->remote->business);
    snprintf(out->username, sizeof out->username, "%s", db->remote->username);
    return HL_OK;
}
static void buf_credential(Buf *req, const hl_credential *cred) {
    buf_str(req, cred ? cred->password_verifier : "");
    buf_str(req, cred ? cred->password_salt : "");
    buf_str(req, cred ? cred->recovery_verifier : "");
    buf_str(req, cred ? cred->recovery_salt : "");
}
int hl_credential_commit(hl_db *db, const char *username,
                         const hl_credential *cred) {
    if (!REMOTE(db)) return hl_local_credential_commit(db, username, cred);
    REQ_BEGIN;
    buf_str(&req, username); buf_str(&req, "");
    buf_credential(&req, cred);
    REQ_END("credential_commit", 0, NULL);
}
int hl_authenticate(hl_db *db, const char *username, const char *password,
                    int remember, int *wait_seconds) {
    if (!REMOTE(db))
        return hl_local_authenticate(db, username, password, remember,
                                     wait_seconds);
    REQ_BEGIN;
    buf_str(&req, username); buf_str(&req, password);
    buf_i64(&req, remember);
    int64_t wait = 0;
    int rc = rpc_id(db, "authenticate", &req, 0, &wait);
    buf_free(&req);
    if (wait_seconds) *wait_seconds = (int)wait;
    return rc;
}
int hl_auth_throttle_wait(hl_db *db, const char *username, int *wait_seconds) {
    if (!REMOTE(db))
        return hl_local_auth_throttle_wait(db, username, wait_seconds);
    REQ_BEGIN;
    buf_str(&req, username);
    int64_t wait = 0;
    int rc = rpc_id(db, "auth_throttle_wait", &req, 0, &wait);
    buf_free(&req);
    if (wait_seconds) *wait_seconds = (int)wait;
    return rc;
}
int hl_password_change(hl_db *db, const char *username,
                       const char *current_password,
                       const char *new_password) {
    if (!REMOTE(db))
        return hl_local_password_change(db, username, current_password,
                                        new_password);
    REQ_BEGIN;
    buf_str(&req, username); buf_str(&req, current_password);
    buf_str(&req, new_password);
    REQ_END("password_change", 0, NULL);
}
int hl_auth_grant(hl_db *db, const char *username, const char *op,
                  int method, const char *secret, char *token_out,
                  size_t token_cap) {
    if (!REMOTE(db))
        return hl_local_auth_grant(db, username, op, method, secret,
                                   token_out, token_cap);
    REQ_BEGIN;
    buf_str(&req, username); buf_str(&req, op);
    buf_i64(&req, method); buf_str(&req, secret);
    Reader resp; Buf storage;
    int rc = rpc_call(db, "auth_grant", &req, 0, &resp, &storage);
    buf_free(&req);
    if (rc == HL_OK && token_out && token_cap)
        rd_str_into(&resp, token_out, token_cap);
    buf_free(&storage);
    return rc;
}
int hl_password_remove(hl_db *db, const char *username, const char *token) {
    if (!REMOTE(db)) return hl_local_password_remove(db, username, token);
    REQ_BEGIN;
    buf_str(&req, username); buf_str(&req, token);
    REQ_END("password_remove", 0, NULL);
}
int hl_recovery_replace_granted(hl_db *db, const char *username,
                                const char *token, const hl_credential *cred) {
    if (!REMOTE(db))
        return hl_local_recovery_replace_granted(db, username, token, cred);
    REQ_BEGIN;
    buf_str(&req, username); buf_str(&req, token);
    buf_credential(&req, cred);
    REQ_END("recovery_replace", 0, NULL);
}
#undef REQ_BEGIN
#undef REQ_END
#undef REMOTE
