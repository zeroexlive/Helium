/* Licensing tests: read-only without entitlement, offline 14-day
 * trial once, expiry, tamper, endpoint rules, host RPC read-only.
 * Temporary test workspace only; no shipped sample data. */
#include "helium.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#if defined(_WIN32)
#include <direct.h>
#define mkdir_p(p) _mkdir(p)
#else
#define mkdir_p(p) mkdir(p, 0700)
#endif
#define CHECK(cond) do { if (!(cond)) { \
    fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
    return 1; } } while (0)
int hl_license_activate_for_test(hl_db *db, int64_t seconds);
static void rm_all(const char *path) {
    char buf[320];
    const char *suf[] = {"", "-wal", "-shm", "-journal", ".license",
                         ".license.key", NULL};
    for (int i = 0; suf[i]; i++) {
        snprintf(buf, sizeof buf, "%s%s", path, suf[i]);
        remove(buf);
    }
}
int main(void) {
    char err[256] = "";
    if (!hl_license_available()) {
        printf("licensing unavailable in this build; skipping\n");
        return 0;
    }
    const char *db_path = "helium-license-test.db";
    rm_all(db_path);
    remove("helium-license-marker.dat");
#if defined(_WIN32)
    _putenv("HELIUM_LICENSE_MARKER=helium-license-marker.dat");
#else
    setenv("HELIUM_LICENSE_MARKER", "helium-license-marker.dat", 1);
#endif
    remove("helium-license-backup.db");
    hl_credential cred;
    char recovery[128] = "";
    CHECK(hl_credential_prepare("owner-pass-12345", &cred, recovery,
                                sizeof recovery) == HL_OK);
    hl_setup2 setup = {
        .business_name = "فروشگاه آزمون مجوز", .owner_name = "مالک",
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
    hl_db *db = hl_open(db_path, err, sizeof err);
    CHECK(db != NULL);
    hl_license_status st;
    CHECK(hl_license_status_get(db, &st) == HL_OK);
    CHECK(st.state == HL_LIC_NONE && !st.can_write);
    CHECK(!strcmp(st.endpoint, HL_LICENSE_DEFAULT_ENDPOINT));
    /* Read-only: writes denied, reads/backup/appearance allowed. */
    int64_t id = 0, lic_contact = 0;
    CHECK(hl_create_contact(db, NULL, "مشتری", "customer", "", 0, &id)
          == HL_ERR_LICENSE);
    CHECK(hl_create_user(db, "acc1", "accountant", &id)
          == HL_ERR_LICENSE);
    CHECK(hl_set_setting(db, "business_name", "دیگر") == HL_ERR_LICENSE);
    CHECK(hl_set_setting(db, "ui.zoom", "110") == HL_OK);
    hl_dashboard dash;
    CHECK(hl_dashboard_data(db, &dash) == HL_OK);
    hl_table table;
    CHECK(hl_route_table(db, "contacts", &table) == HL_OK);
    hl_table_free(&table);
    CHECK(hl_backup(db, "helium-license-backup.db") == HL_OK);
    /* Endpoint rules: HTTPS required except localhost. */
    CHECK(hl_license_configure(db, "http://example.com:8090", -1)
          == HL_ERR_LICENSE);
    CHECK(hl_license_configure(db, "https://licenses.example.com", 1)
          == HL_OK);
    CHECK(hl_license_status_get(db, &st) == HL_OK);
    CHECK(st.share_business == 1);
    CHECK(!strcmp(st.endpoint, "https://licenses.example.com"));
    /* Affiliate referral code persists (trimmed) in encrypted state. */
    CHECK(hl_license_set_affiliate_code(db, "  HEL-ABC123 ") == HL_OK);
    CHECK(hl_license_status_get(db, &st) == HL_OK);
    CHECK(!strcmp(st.affiliate_code, "HEL-ABC123"));
    /* Offline: only 72h provisional grace until server claim. */
    CHECK(hl_license_activate(db, "  helium ", "http://127.0.0.1:9", 0)
          == HL_OK);
    CHECK(hl_license_status_get(db, &st) == HL_OK);
    CHECK(st.state == HL_LIC_PROVISIONAL && st.can_write);
    CHECK(st.days_left == 3);
    CHECK(st.expires_at - st.issued_at == 72LL * 3600LL);
    int64_t provisional_expiry = st.expires_at;
    CHECK(hl_create_contact(db, NULL, "مشتری", "customer", "", 0, &id)
          == HL_OK);
    lic_contact = id;
    CHECK(hl_create_user(db, "acc1", "accountant", &id) == HL_OK);
    CHECK(hl_set_user_password(db, "acc1", "accountant-pass-1") == HL_OK);
    /* Provisional grace never renews by re-entering the code, even
     * after deleting app entitlement state (uninstall simulation):
     * the machine marker keeps the original expiry. */
    CHECK(hl_license_activate(db, "Helium", "http://127.0.0.1:9", 0)
          == HL_OK);
    CHECK(hl_license_status_get(db, &st) == HL_OK);
    CHECK(st.expires_at == provisional_expiry);
    remove("helium-license-test.db.license");
    remove("helium-license-test.db.license.key");
    {
        hl_db *db3 = hl_open(db_path, err, sizeof err);
        CHECK(db3 != NULL);
        CHECK(hl_license_activate(db3, "Helium", "http://127.0.0.1:9", 0)
              == HL_OK);
        CHECK(hl_license_status_get(db3, &st) == HL_OK);
        CHECK(st.state == HL_LIC_PROVISIONAL);
        CHECK(st.expires_at == provisional_expiry);
        hl_close(db3);
    }
    /* Encrypted file: no plaintext deadline/plan visible. */
    {
        FILE *f = fopen("helium-license-test.db.license", "rb");
        CHECK(f != NULL);
        char buf[8192] = "";
        size_t n = fread(buf, 1, sizeof buf - 1, f);
        fclose(f);
        CHECK(n > 0);
        CHECK(strstr(buf, "HELIUM-LICENSE-1") != NULL);
        CHECK(strstr(buf, "provisional") == NULL);
        CHECK(strstr(buf, "expires") == NULL);
    }
    /* <4 days reminder state. */
    CHECK(hl_license_activate_for_test(db, 3LL * 86400LL) == HL_OK);
    CHECK(hl_license_status_get(db, &st) == HL_OK);
    CHECK(st.can_write && st.days_left == 3 && st.days_left < 4);
    /* Expiry: read-only again, reads still work. */
    CHECK(hl_license_activate_for_test(db, -60) == HL_OK);
    CHECK(hl_license_status_get(db, &st) == HL_OK);
    CHECK(st.state == HL_LIC_EXPIRED && !st.can_write);
    CHECK(hl_create_contact(db, NULL, "دیگر", "customer", "", 0, &id)
          == HL_ERR_LICENSE);
    /* Per-item discount invoice is still a write: denied read-only. */
    {
        hl_line dline = {1, 1000, 1000, 1000};
        hl_invoice dinv = {.kind = HL_DOC_SALE, .contact_id = 1,
            .warehouse_id = 1, .date = "2026-01-01",
            .idempotency_key = "lic-item-disc", .lines = &dline,
            .line_count = 1};
        CHECK(hl_post_invoice(db, &dinv, &id) == HL_ERR_LICENSE);
        CHECK(hl_create_draft(db, &dinv, &id) == HL_ERR_LICENSE);
    }
    CHECK(hl_dashboard_data(db, &dash) == HL_OK);
    /* Profiles are reads: viewable read-only; assignment is a write. */
    CHECK(hl_session_start(db, "admin") == HL_OK);
    int64_t me = 0;
    CHECK(hl_current_user_id(db, &me) == HL_OK && me > 0);
    hl_user_profile prof;
    CHECK(hl_user_profile_get(db, me, &prof) == HL_OK);
    hl_profile_event ev[8]; int nev = 0;
    CHECK(hl_user_profile_timeline(db, me, HL_PROFILE_ALL, 0, ev, 8,
                                   &nev) == HL_OK);
    CHECK(hl_post_payment_assigned(db, 1, 1, 1, 1000, "2026-01-01", 0,
                                   me, "lic-prof-pay", &id) ==
          HL_ERR_LICENSE);
    /* Buyer profile/screenshots: viewable read-only, writes denied. */
    hl_buyer_profile bprof;
    CHECK(hl_buyer_profile_get(db, lic_contact, &bprof) == HL_OK);
    hl_buyer_event bev[8]; int nb = 0;
    CHECK(hl_buyer_profile_timeline(db, lic_contact, HL_PROFILE_ALL, 0,
                                    bev, 8, &nb) == HL_OK);
    hl_attachment_info atts[4]; int natt = 0;
    CHECK(hl_attachment_list(db, 1, atts, 4, &natt) == HL_OK);
    static const unsigned char lic_png[] = {
        137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,0,4,0,0,0,4,
        8,6,0,0,0,169,241,158,126,0,0,0,18,73,68,65,84,120,156,99,224,
        168,47,248,143,140,25,72,23,0,0,20,144,31,97,9,97,91,58,0,0,0,0,
        73,69,78,68,174,66,96,130};
    CHECK(hl_attachment_add(db, 1, 0, "lic.png", lic_png, sizeof lic_png,
                            "", 0, &id) == HL_ERR_LICENSE);
    CHECK(hl_attachment_delete(db, 1) == HL_ERR_LICENSE);
    hl_contact_details ldet;
    memset(&ldet, 0, sizeof ldet);
    CHECK(hl_contact_details_update(db, lic_contact, &ldet) ==
          HL_ERR_LICENSE);
    CHECK(hl_backup(db, "helium-license-backup.db") == HL_OK);
    CHECK(hl_restore(db, "helium-license-backup.db") == HL_ERR_LICENSE);

    /* Host RPC inherits host entitlement: expired host = read-only. */
    if (hl_net_available()) {
        mkdir_p("helium-license-cert");
        remove("helium-license-cert/host-cert.pem");
        remove("helium-license-cert/host-key.pem");
        hl_net_server *server = NULL;
        int port = 0;
        for (int p = 47510; p < 47530 && !server; p++) {
            hl_net_server_opts sopts = {db_path, "helium-license-cert", p};
            if (hl_net_server_start(&sopts, &server, err, sizeof err)
                == HL_OK)
                port = p;
        }
        CHECK(server != NULL);
        char fp[96] = "";
        CHECK(hl_net_host_fingerprint("helium-license-cert", fp,
                                      sizeof fp, err, sizeof err) == HL_OK);
        hl_net_connect_opts opts;
        memset(&opts, 0, sizeof opts);
        opts.host = "127.0.0.1";
        opts.port = port;
        opts.username = "acc1";
        opts.password = "accountant-pass-1";
        opts.device_name = "license-test";
        opts.expected_fingerprint = fp;
        opts.local_settings_path = "helium-license-client.conf";
        opts.timeout_ms = 8000;
        hl_db *client = NULL;
        CHECK(hl_net_connect(&opts, &client, err, sizeof err) == HL_OK);
        CHECK(hl_license_status_get(client, &st) == HL_OK);
        CHECK(!st.can_write);
        CHECK(hl_create_contact(client, NULL, "شبکه", "customer", "", 0,
                                &id) == HL_ERR_LICENSE);
        {
            hl_line dline = {1, 1000, 1000, 1000};
            hl_invoice dinv = {.kind = HL_DOC_SALE, .contact_id = 1,
                .warehouse_id = 1, .date = "2026-01-01",
                .idempotency_key = "lic-net-item-disc", .lines = &dline,
                .line_count = 1};
            CHECK(hl_post_invoice(client, &dinv, &id) == HL_ERR_LICENSE);
        }
        CHECK(hl_dashboard_data(client, &dash) == HL_OK);
        CHECK(hl_buyer_profile_get(client, lic_contact, &bprof) == HL_OK);
        CHECK(hl_attachment_list(client, 1, atts, 4, &natt) == HL_OK);
        CHECK(hl_attachment_add(client, 1, 0, "lic.png", lic_png,
                                sizeof lic_png, "", 0, &id) ==
              HL_ERR_LICENSE);
        /* Renewal on host restores client writing (same connection:
         * host checks entitlement file per mutation). */
        CHECK(hl_license_activate_for_test(db, 30LL * 86400LL) == HL_OK);
        CHECK(hl_create_contact(client, NULL, "شبکه", "customer", "", 0,
                                &id) == HL_OK);
        hl_close(client);
        hl_net_server_stop(server);
    }
    /* Tamper: corrupt ciphertext -> read-only, no crash. */
    {
        FILE *f = fopen("helium-license-test.db.license", "ab");
        CHECK(f != NULL);
        fputs("tamper", f);
        fclose(f);
        hl_license_status st2;
        /* Force cache reload via fresh handle. */
        hl_db *db2 = hl_open(db_path, err, sizeof err);
        CHECK(db2 != NULL);
        CHECK(hl_license_status_get(db2, &st2) == HL_OK);
        CHECK(st2.state == HL_LIC_TAMPERED && !st2.can_write);
        CHECK(hl_create_contact(db2, NULL, "x", "customer", "", 0, &id)
              == HL_ERR_LICENSE);
        hl_close(db2);
    }
    hl_close(db);
    printf("license tests ok\n");
    return 0;
}
