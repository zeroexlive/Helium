/* Networking tests: embedded TLS host, fingerprint pinning, role
 * enforcement server-side, 16 concurrent accountant clients (there
 * is no artificial product client limit), malformed frames, PDF
 * bytes, audit actor.
 * Uses only a temporary test workspace; no shipped sample data. */
#include "helium.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <direct.h>
#define mkdir_p(p) _mkdir(p)
typedef HANDLE test_thread;
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <pthread.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
#define mkdir_p(p) mkdir(p, 0700)
typedef pthread_t test_thread;
#endif

#define CHECK(cond) do { if (!(cond)) { \
    fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
    return 1; } } while (0)

static void rm_db(const char *path) {
    char buf[300];
    remove(path);
    snprintf(buf, sizeof buf, "%s-wal", path); remove(buf);
    snprintf(buf, sizeof buf, "%s-shm", path); remove(buf);
    snprintf(buf, sizeof buf, "%s-journal", path); remove(buf);
}
static int file_starts_with(const char *path, const char *prefix) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    char buf[16] = "";
    size_t n = fread(buf, 1, strlen(prefix), f);
    fclose(f);
    return n == strlen(prefix) && !memcmp(buf, prefix, n);
}
static int file_contains(const char *path, const char *needle) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    char buf[8192];
    size_t n;
    int found = 0;
    while ((n = fread(buf, 1, sizeof buf - 1, f)) > 0) {
        buf[n] = 0;
        if (strstr(buf, needle)) { found = 1; break; }
    }
    fclose(f);
    return found;
}

static int g_port;
static char g_fingerprint[96];
static int64_t g_product, g_warehouse, g_cash;

static hl_db *connect_as(const char *user, const char *pass,
                         const char *fingerprint, char *err, size_t cap) {
    hl_net_connect_opts opts;
    memset(&opts, 0, sizeof opts);
    opts.host = "127.0.0.1";
    opts.port = g_port;
    opts.username = user;
    opts.password = pass;
    opts.device_name = "test-device";
    opts.expected_fingerprint = fingerprint;
    opts.local_settings_path = "helium-net-client-settings.conf";
    opts.timeout_ms = 8000;
    hl_db *db = NULL;
    if (hl_net_connect(&opts, &db, err, cap) != HL_OK) return NULL;
    return db;
}

typedef struct {
    hl_db *db;
    int idx;
    int rc;
    int64_t invoice_id;
} worker;
#if defined(_WIN32)
static DWORD WINAPI worker_main(LPVOID arg)
#else
static void *worker_main(void *arg)
#endif
{
    worker *w = arg;
    char code[32], name[64];
    snprintf(code, sizeof code, "NET-C-%d", w->idx);
    snprintf(name, sizeof name, "مشتری شبکه %d", w->idx);
    int64_t contact = 0;
    w->rc = hl_create_contact(w->db, code, name, "customer", "", 0, &contact);
    if (w->rc == HL_OK) {
        hl_line line = {g_product, 2000, 1000, 0};
        hl_invoice inv;
        memset(&inv, 0, sizeof inv);
        inv.kind = HL_DOC_SALE;
        inv.contact_id = contact;
        inv.warehouse_id = g_warehouse;
        inv.date = "2026-12-07";
        inv.lines = &line;
        inv.line_count = 1;
        char idem[48];
        snprintf(idem, sizeof idem, "net-test-sale-%d", w->idx);
        inv.idempotency_key = idem;
        w->rc = hl_post_invoice(w->db, &inv, &w->invoice_id);
        /* Idempotent retry returns the same document, no double post. */
        if (w->rc == HL_OK) {
            int64_t again = 0;
            int rc2 = hl_post_invoice(w->db, &inv, &again);
            if (rc2 != HL_OK_DUPLICATE || again != w->invoice_id)
                w->rc = HL_ERR;
        }
    }
    if (w->rc == HL_OK) {
        int64_t pay = 0;
        w->rc = hl_post_payment(w->db, 1, contact, g_cash, 500,
                                "2026-12-07", w->invoice_id, NULL, &pay);
    }
#if defined(_WIN32)
    return 0;
#else
    return NULL;
#endif
}

int main(void) {
    char err[256] = "";
    if (!hl_net_available()) {
        printf("networking unavailable in this build; skipping\n");
        return 0;
    }
    const char *db_path = "helium-net-host.db";
    rm_db(db_path);
    remove("helium-net-client-settings.conf");
    mkdir_p("helium-net-cert");
    remove("helium-net-cert/host-cert.pem");
    remove("helium-net-cert/host-key.pem");

    /* Host workspace: owner + 16 accountants + viewer + unprotected. */
    hl_credential cred;
    char recovery[128] = "";
    CHECK(hl_credential_prepare("owner-pass-12345", &cred, recovery,
                                sizeof recovery) == HL_OK);
    hl_setup2 setup = {
        .business_name = "فروشگاه آزمون شبکه", .owner_name = "مالک",
        .tax_id = "", .phone = "", .address = "", .currency = "IRR",
        .currency_display = "تومان", .calendar = "jalali",
        .fiscal_name = "۱۴۰۵", .fiscal_start = "2026-03-21",
        .fiscal_end = "2027-03-20", .warehouse_name = "انبار اصلی",
        .cash_account_name = "صندوق", .admin_display_name = "مدیر",
        .admin_username = "admin", .protected_account = 1,
        .credential = &cred, .backup_path = "", .backup_auto = 0,
        .theme = "light", .language = "fa",
    };
    CHECK(hl_create_workspace(db_path, &setup) == HL_OK);
    hl_db *host = hl_open(db_path, err, sizeof err);
    CHECK(host != NULL);
    /* Host entitlement: offline trial (unreachable endpoint). */
    remove("helium-net-host.db.license");
    remove("helium-net-host.db.license.key");
    remove("helium-net-marker.dat");
#if defined(_WIN32)
    _putenv("HELIUM_LICENSE_MARKER=helium-net-marker.dat");
#else
    setenv("HELIUM_LICENSE_MARKER", "helium-net-marker.dat", 1);
#endif
    CHECK(hl_license_activate(host, "Helium", "http://127.0.0.1:9", 0)
          == HL_OK);
    for (int i = 1; i <= 16; i++) {
        char user[32];
        snprintf(user, sizeof user, "acc%d", i);
        int64_t id = 0;
        CHECK(hl_create_user(host, user, "accountant", &id) == HL_OK);
        CHECK(hl_set_user_password(host, user, "accountant-pass-1") == HL_OK);
    }
    int64_t uid = 0;
    CHECK(hl_create_user(host, "viewer1", "viewer", &uid) == HL_OK);
    CHECK(hl_set_user_password(host, "viewer1", "viewer-pass-123") == HL_OK);
    CHECK(hl_create_user(host, "open1", "accountant", &uid) == HL_OK);
    /* open1 deliberately has no password: network login must refuse. */
    CHECK(hl_create_product(host, "NET-P1", "کالای شبکه", "عدد", 0, 600, 1000,
                            0, &g_product) == HL_OK);
    CHECK(hl_set_product_barcode(host, g_product, "5901234123457") == HL_OK);
    CHECK(hl_first_id(host, "warehouses", &g_warehouse) == HL_OK);
    CHECK(hl_first_id(host, "cash_accounts", &g_cash) == HL_OK);
    int64_t stock_doc = 0;
    CHECK(hl_opening_stock(host, g_product, g_warehouse, 1000000, 600,
                           "2026-12-01", &stock_doc) == HL_OK);

    /* Start host server (retry ports to avoid collisions). */
    hl_net_server *server = NULL;
    for (int p = 47410; p < 47430 && !server; p++) {
        hl_net_server_opts sopts = {db_path, "helium-net-cert", p};
        if (hl_net_server_start(&sopts, &server, err, sizeof err) == HL_OK)
            g_port = p;
    }
    CHECK(server != NULL);
    CHECK(hl_net_server_port(server) == g_port);
    CHECK(hl_net_host_fingerprint("helium-net-cert", g_fingerprint,
                                  sizeof g_fingerprint, err,
                                  sizeof err) == HL_OK);
    CHECK(strlen(g_fingerprint) == 95);

    /* Probe: fingerprint + business, no password involved. */
    hl_net_host_info info;
    CHECK(hl_net_probe("127.0.0.1", g_port, 8000, &info, err,
                       sizeof err) == HL_OK);
    CHECK(!strcmp(info.fingerprint, g_fingerprint));
    CHECK(strstr(info.business_name, "شبکه") != NULL);

    /* Fingerprint mismatch, wrong password, unprotected account: denied. */
    CHECK(connect_as("acc1", "accountant-pass-1",
                     "00:11:22:33:44:55:66:77:88:99:AA:BB:CC:DD:EE:FF:00:11:"
                     "22:33:44:55:66:77:88:99:AA:BB:CC:DD:EE:FF",
                     err, sizeof err) == NULL);
    CHECK(strstr(err, "fingerprint") != NULL);
    CHECK(connect_as("acc1", "wrong-password", g_fingerprint, err,
                     sizeof err) == NULL);
    CHECK(connect_as("open1", "anything-123", g_fingerprint, err,
                     sizeof err) == NULL);
    CHECK(connect_as("nosuchuser", "anything-123", g_fingerprint, err,
                     sizeof err) == NULL);

    /* Sixteen accountants connect simultaneously: no client limit. */
    hl_db *clients[16] = {0};
    for (int i = 0; i < 16; i++) {
        char user[32];
        snprintf(user, sizeof user, "acc%d", i + 1);
        clients[i] = connect_as(user, "accountant-pass-1", g_fingerprint,
                                err, sizeof err);
        CHECK(clients[i] != NULL);
        CHECK(hl_db_is_remote(clients[i]));
    }
    hl_net_client_entry entries[20];
    int entry_count = 0;
    CHECK(hl_net_server_clients(server, entries, 20, &entry_count) == HL_OK);
    CHECK(entry_count == 16);

    /* Barcode scan lookup over RPC (protocol v7): accountant resolves
     * the host product by barcode and can assign a new barcode. */
    hl_product_info scanned;
    CHECK(hl_product_by_barcode(clients[0], "5901234123457", &scanned) ==
          HL_OK && scanned.id == g_product && scanned.sale_price == 1000);
    CHECK(hl_product_by_barcode(clients[0], "9999999999999", &scanned) ==
          HL_ERR_NOT_FOUND);
    CHECK(hl_set_product_barcode(clients[0], g_product, "4006381333931") ==
          HL_OK);
    CHECK(hl_product_by_barcode(clients[0], "4006381333931", &scanned) ==
          HL_OK && scanned.id == g_product);

    /* Concurrent read/write from all sixteen clients. */
    worker workers[16];
    test_thread threads[16];
    for (int i = 0; i < 16; i++) {
        workers[i] = (worker){clients[i], i + 1, HL_ERR, 0};
#if defined(_WIN32)
        threads[i] = CreateThread(NULL, 0, worker_main, &workers[i], 0, NULL);
        CHECK(threads[i] != NULL);
#else
        CHECK(pthread_create(&threads[i], NULL, worker_main,
                             &workers[i]) == 0);
#endif
    }
    for (int i = 0; i < 16; i++) {
#if defined(_WIN32)
        WaitForSingleObject(threads[i], INFINITE);
        CloseHandle(threads[i]);
#else
        pthread_join(threads[i], NULL);
#endif
        if (workers[i].rc != HL_OK)
            fprintf(stderr, "worker %d rc=%d err=%s\n", i, workers[i].rc,
                    hl_last_error(clients[i]));
        CHECK(workers[i].rc == HL_OK);
    }

    /* Host data: stock 1000 - 16*2 = 968, journals balanced, sales 32000. */
    hl_qty qty = 0;
    hl_money value = 0;
    CHECK(hl_stock(host, g_product, g_warehouse, &qty, &value) == HL_OK);
    CHECK(qty == 968000);
    int balanced = 0;
    CHECK(hl_journals_balanced(host, &balanced) == HL_OK && balanced);
    hl_money sales = 0;
    CHECK(hl_net_sales(host, &sales) == HL_OK && sales == 32000);

    /* Accountant admin methods denied server-side. */
    int64_t dummy = 0;
    CHECK(hl_create_user(clients[0], "evil", "owner", &dummy) != HL_OK);
    CHECK(hl_close_fiscal_period(clients[0], "x", "2026-01-01",
                                 "2026-12-31") != HL_OK);
    CHECK(hl_set_setting(clients[0], "business_name", "هک") != HL_OK);
    CHECK(hl_backup(clients[0], "helium-net-evil.db") != HL_OK);
    CHECK(hl_restore(clients[0], "helium-net-host.db") != HL_OK);
    /* Business settings unchanged on host. */
    char biz[128] = "";
    CHECK(hl_get_setting(host, "business_name", biz, sizeof biz) == HL_OK);
    CHECK(strstr(biz, "شبکه") != NULL);

    /* Remote reads: dashboard, route table, search, document info. */
    hl_dashboard dash;
    CHECK(hl_dashboard_data(clients[0], &dash) == HL_OK);
    CHECK(dash.net_sales == 32000);
    hl_dashboard_home home;
    CHECK(hl_dashboard_home_data(clients[0], HL_DASH_RANGE_MONTH, &home) ==
          HL_OK);
    CHECK(strlen(home.range_from) == 10 && home.account_count >= 1);
    hl_table table;
    CHECK(hl_route_table(clients[0], "sales", &table) == HL_OK);
CHECK(table.rows >= 16);
    hl_table_free(&table);
    hl_document_info doc;
    CHECK(hl_document_info_get(clients[0], workers[0].invoice_id, &doc) ==
          HL_OK);
    CHECK(doc.total == 2000 && doc.paid == 500);

    /* Per-item discount over RPC: 1x1000 @10% = 900 on the host. */
    int64_t net_contact = 0;
    CHECK(hl_create_contact(clients[0], "NET-C1", "مشتری تخفیف",
                            "customer", "", 0, &net_contact) == HL_OK);
    hl_line disc_line = {g_product, 1000, 1000, 1000};
    hl_invoice disc_inv = {.kind = HL_DOC_SALE,
        .contact_id = net_contact, .warehouse_id = g_warehouse,
        .date = "2026-12-02", .idempotency_key = "net-item-disc-1",
        .lines = &disc_line, .line_count = 1};
    int64_t disc_doc = 0;
    CHECK(hl_post_invoice(clients[0], &disc_inv, &disc_doc) == HL_OK);
    CHECK(hl_document_info_get(clients[0], disc_doc, &doc) == HL_OK);
    CHECK(doc.total == 900 && doc.item_discount == 100 &&
          doc.discount == 0);
    int disc_bps = -1;
    CHECK(hl_document_line_discount_bps(clients[0], disc_doc, g_product,
                                        &disc_bps) == HL_OK &&
          disc_bps == 1000);
    CHECK(hl_document_lines_table(clients[0], disc_doc, &table) == HL_OK);
    CHECK(table.rows == 1 && table.cols == 6);
    CHECK(!strcmp(table.cells[3], "۱۰٪"));
    hl_table_free(&table);
    CHECK(hl_document_info_get(host, disc_doc, &doc) == HL_OK);
    CHECK(doc.total == 900 && doc.item_discount == 100);


    /* Profiles over RPC (protocol v3): host stamps creator from the
     * authenticated connection; assignee is chosen by the client. */
    hl_named assignable[32]; int na = 0;
    CHECK(hl_list_assignable_users(clients[0], assignable, 32, &na) == HL_OK);
    int64_t acc1_id = 0, acc2_id = 0;
    for (int i = 0; i < na; i++) {
        if (!strncmp(assignable[i].sub, "acc1 ", 5)) acc1_id = assignable[i].id;
        if (!strncmp(assignable[i].sub, "acc2 ", 5)) acc2_id = assignable[i].id;
    }
    CHECK(acc1_id > 0 && acc2_id > 0);
    int64_t me = 0;
    CHECK(hl_current_user_id(clients[0], &me) == HL_OK && me == acc1_id);
    hl_invoice prof_inv = disc_inv;
    prof_inv.idempotency_key = "net-profile-1";
    prof_inv.assigned_user_id = acc2_id;
    int64_t prof_doc = 0;
    CHECK(hl_post_invoice(clients[0], &prof_inv, &prof_doc) == HL_OK);
    CHECK(hl_document_info_get(clients[0], prof_doc, &doc) == HL_OK);
    CHECK(doc.created_by_user_id == acc1_id &&
          doc.assigned_user_id == acc2_id);
    CHECK(strlen(doc.created_at_jalali) == 19 &&
          doc.created_at_jalali[4] == '/');
    int64_t prof_pay = 0;
    hl_named cashes[8]; int ncash = 0;
    CHECK(hl_list_cash_accounts(clients[0], cashes, 8, &ncash) == HL_OK &&
          ncash > 0);
    CHECK(hl_post_payment_assigned(clients[0], 1, net_contact,
                                   cashes[0].id, 400, "2026-12-03",
                                   prof_doc, acc1_id, "net-profile-pay",
                                   &prof_pay) == HL_OK);
    hl_user_profile prof;
    CHECK(hl_user_profile_get(clients[0], acc1_id, &prof) == HL_OK);
    CHECK(hl_user_profile_get(clients[0], acc2_id, &prof) ==
          HL_ERR_PERMISSION);
    hl_user_profile profs[8]; int np = 0;
    CHECK(hl_list_user_profiles(clients[0], profs, 8, &np) == HL_OK &&
          np == 1 && profs[0].id == acc1_id);
    hl_profile_event ev[64]; int nev = 0;
    CHECK(hl_user_profile_timeline(clients[0], acc1_id, HL_PROFILE_ALL, 0,
                                   ev, 64, &nev) == HL_OK);
    int saw_prof_pay = 0;
    for (int i = 0; i < nev; i++)
        if (ev[i].document_id == prof_pay &&
            ev[i].related_document_id == prof_doc)
            saw_prof_pay = 1;
    CHECK(saw_prof_pay);
    CHECK(hl_user_profile_timeline(clients[0], acc2_id, HL_PROFILE_ALL, 0,
                                   ev, 64, &nev) == HL_ERR_PERMISSION);

    /* Buyer profile + payment screenshot over RPC (protocol v6):
     * upload/download bytes, host stamps creator. */
    static const unsigned char net_png[] = {
        137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,0,4,0,0,0,4,
        8,6,0,0,0,169,241,158,126,0,0,0,18,73,68,65,84,120,156,99,224,
        168,47,248,143,140,25,72,23,0,0,20,144,31,97,9,97,91,58,0,0,0,0,
        73,69,78,68,174,66,96,130};
    hl_contact_details ndet;
    memset(&ndet, 0, sizeof ndet);
    snprintf(ndet.company, sizeof ndet.company, "شرکت شبکه");
    snprintf(ndet.tax_id, sizeof ndet.tax_id, "NET-TAX");
    snprintf(ndet.mobile, sizeof ndet.mobile, "0912");
    CHECK(hl_contact_details_update(clients[0], net_contact, &ndet) ==
          HL_OK);
    hl_buyer_profile bprof;
    CHECK(hl_buyer_profile_get(clients[0], net_contact, &bprof) == HL_OK);
    CHECK(!strcmp(bprof.company, "شرکت شبکه") &&
          !strcmp(bprof.tax_id, "NET-TAX"));
    CHECK(bprof.invoiced_total == 1800 && bprof.paid_total == 400 &&
          bprof.open_amount == 1400);
    hl_buyer_event bev[16]; int nb = 0;
    CHECK(hl_buyer_profile_timeline(clients[0], net_contact,
                                    HL_PROFILE_ALL, 0, bev, 16, &nb) ==
          HL_OK);
    int saw_buyer_pay = 0;
    for (int i = 0; i < nb; i++)
        if (bev[i].document_id == prof_pay &&
            bev[i].related_document_id == prof_doc)
            saw_buyer_pay = 1;
    CHECK(saw_buyer_pay);
    int64_t net_att = 0;
    CHECK(hl_attachment_add(clients[0], prof_doc, prof_pay, "net.png",
                            net_png, sizeof net_png, "رسید شبکه",
                            acc1_id, &net_att) == HL_OK && net_att > 0);
    hl_attachment_info atts[4]; int natt = 0;
    CHECK(hl_attachment_list(clients[0], prof_doc, atts, 4, &natt) ==
          HL_OK && natt == 1);
    CHECK(atts[0].created_by_user_id == acc1_id &&
          atts[0].contact_id == net_contact &&
          atts[0].payment_document_id == prof_pay);
    hl_attachment_info ainfo;
    unsigned char *abytes = NULL; size_t asize = 0;
    CHECK(hl_attachment_get(clients[0], net_att, &ainfo, &abytes,
                            &asize) == HL_OK);
    CHECK(asize == sizeof net_png && !memcmp(abytes, net_png, asize));
    CHECK(!strcmp(ainfo.sha256,
                  "8d542a39bf126bb7f6d81a3c9fe39b26721d8ee25a1ae0f1729102e0300aa150"));
    hl_attachment_free(abytes);
    /* Host sees the same BLOB. */
    CHECK(hl_attachment_list(host, prof_doc, atts, 4, &natt) == HL_OK &&
          natt == 1);
    /* Invoice-block counts/cover + document payments over RPC. */
    CHECK(hl_buyer_profile_timeline(clients[0], net_contact,
                                    HL_PROFILE_INVOICES, 0, bev, 16,
                                    &nb) == HL_OK);
    int saw_block = 0;
    for (int i = 0; i < nb; i++)
        if (bev[i].document_id == prof_doc && bev[i].item_count >= 1 &&
            bev[i].payment_count >= 1 && bev[i].attachment_count == 1 &&
            bev[i].first_attachment_id == net_att)
            saw_block = 1;
    CHECK(saw_block);
    hl_profile_event dpays[8]; int ndp = 0;
    CHECK(hl_document_payments(clients[0], prof_doc, dpays, 8, &ndp) ==
          HL_OK && ndp >= 1);
    int saw_dpay = 0;
    for (int i = 0; i < ndp; i++)
        if (dpays[i].document_id == prof_pay) saw_dpay = 1;
    CHECK(saw_dpay);

    /* Client-local appearance setting stays on the client. */
    CHECK(hl_set_setting(clients[0], "ui.zoom", "125") == HL_OK);
    char zoom[32] = "";
    CHECK(hl_get_setting(clients[0], "ui.zoom", zoom, sizeof zoom) == HL_OK);
    CHECK(!strcmp(zoom, "125"));
    CHECK(hl_get_setting(host, "ui.zoom", zoom, sizeof zoom) != HL_OK ||
          strcmp(zoom, "125"));
    CHECK(file_contains("helium-net-client-settings.conf", "ui.zoom=125"));
    CHECK(!file_contains("helium-net-client-settings.conf", "مشتری شبکه"));

    /* Invoice + report PDF bytes generated on host, saved on client. */
    CHECK(hl_export_invoice_pdf(clients[0], workers[0].invoice_id,
                                "helium-net-invoice.pdf", 0) == HL_OK);
    CHECK(file_starts_with("helium-net-invoice.pdf", "%PDF"));
    const char *headers[] = {"ستون"};
    CHECK(hl_export_report_pdf(clients[0], "report-sales", "گزارش فروش",
                               headers, 1, NULL, NULL,
                               "helium-net-report.pdf") == HL_OK);
    CHECK(file_starts_with("helium-net-report.pdf", "%PDF"));

    /* Audit actor records username + device + IP. */
    CHECK(hl_route_table(host, "audit", &table) == HL_OK);
    int audit_found = 0;
    for (int i = 0; i < table.rows * table.cols; i++)
        if (table.cells[i] && strstr(table.cells[i], "acc1@test-device"))
            audit_found = 1;
    hl_table_free(&table);
    CHECK(audit_found);

    /* Malformed/oversized frames do not crash the host. */
#if defined(_WIN32)
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
    SOCKET raw = socket(AF_INET, SOCK_STREAM, 0);
#else
    int raw = socket(AF_INET, SOCK_STREAM, 0);
#endif
    CHECK(raw >= 0);
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof addr);
    addr.sin_family = AF_INET;
    addr.sin_port = htons((unsigned short)g_port);
    addr.sin_addr.s_addr = htonl(0x7f000001);
    CHECK(connect(raw, (struct sockaddr *)&addr, sizeof addr) == 0);
    unsigned char garbage[] = {0x7f, 0xff, 0xff, 0xff, 0x01, 0x04, 'x'};
    send(raw, (const char *)garbage, sizeof garbage, 0);
#if defined(_WIN32)
    closesocket(raw);
#else
    close(raw);
#endif
    hl_search_result results[8];
    int result_count = 0;
    CHECK(hl_search_global(clients[1], "شبکه", results, 8,
                           &result_count) == HL_OK);

    /* A seventeenth authenticated client (viewer) also connects. */
    hl_db *viewer = connect_as("viewer1", "viewer-pass-123", g_fingerprint,
                               err, sizeof err);
    CHECK(viewer != NULL);
    CHECK(hl_net_server_clients(server, entries, 20, &entry_count) == HL_OK);
    CHECK(entry_count == 17);
    CHECK(hl_dashboard_data(viewer, &dash) == HL_OK);
    CHECK(hl_create_contact(viewer, "V-1", "نباید", "customer", "", 0,
                            &dummy) != HL_OK);
    /* Viewer can look up a barcode but cannot assign one. */
    CHECK(hl_product_by_barcode(viewer, "4006381333931", &scanned) == HL_OK);
    CHECK(hl_set_product_barcode(viewer, g_product, "111") != HL_OK);
    /* Viewer may view buyer profile/screenshots, never add/delete. */
    CHECK(hl_buyer_profile_get(viewer, net_contact, &bprof) == HL_OK);
    CHECK(hl_attachment_list(viewer, prof_doc, atts, 4, &natt) == HL_OK &&
          natt == 1);
    CHECK(hl_attachment_get(viewer, net_att, &ainfo, &abytes, &asize) ==
          HL_OK);
    hl_attachment_free(abytes);
    CHECK(hl_attachment_add(viewer, prof_doc, 0, "v.png", net_png,
                            sizeof net_png, "", 0, &dummy) != HL_OK);
    CHECK(hl_attachment_delete(viewer, net_att) != HL_OK);
    CHECK(hl_contact_details_update(viewer, net_contact, &ndet) != HL_OK);
    hl_close(viewer);
    /* Accountant deletes over RPC. */
    CHECK(hl_attachment_delete(clients[0], net_att) == HL_OK);
    CHECK(hl_attachment_list(clients[0], prof_doc, atts, 4, &natt) ==
          HL_OK && natt == 0);

    /* Disconnect/reconnect works while the others stay connected. */
    hl_close(clients[15]);
    clients[15] = connect_as("acc16", "accountant-pass-1", g_fingerprint,
                             err, sizeof err);
    CHECK(clients[15] != NULL);

    /* Config persistence: no password ever stored. */
    hl_net_config cfg;
    hl_net_config_defaults(&cfg);
    cfg.mode = 1;
    cfg.host_enabled = 1;
    snprintf(cfg.client_host, sizeof cfg.client_host, "192.168.1.10");
    snprintf(cfg.client_username, sizeof cfg.client_username, "acc1");
    snprintf(cfg.pinned_fingerprint, sizeof cfg.pinned_fingerprint, "%s",
             g_fingerprint);
    CHECK(hl_net_config_save("helium-net-config.conf", &cfg) == HL_OK);
    hl_net_config loaded;
    CHECK(hl_net_config_load("helium-net-config.conf", &loaded) == HL_OK);
    CHECK(loaded.mode == 1 && loaded.host_enabled == 1);
    CHECK(!strcmp(loaded.client_host, "192.168.1.10"));
    CHECK(!strcmp(loaded.pinned_fingerprint, g_fingerprint));
    CHECK(!file_contains("helium-net-config.conf", "accountant-pass"));

    for (int i = 0; i < 16; i++) hl_close(clients[i]);
    hl_net_server_stop(server);
    hl_close(host);
    printf("network tests passed (port %d)\n", g_port);
    return 0;
}
