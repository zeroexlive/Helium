/* Helium (هلیوم) native CUI shell. Layout/tokens follow the approved
 * New Layouts v2 design system (Lucas, 2026-12-07): deep green
 * #064E3B, primary #16A34A, mint #DCFCE7, canvas #F3F4F6, text
 * #111827, Vazirmatn, radius 4/8/12/16, spacing 4/8/12/16/24/32.
 * All data comes from helium-core/SQLite. */
#include "helium.h"
#include "routes.h"
#include "text_edit.h"
#include "invoice_lines.h"
#include "action_dispatch.h"
#include "zoom.h"
#include "responsive.h"
#include "camera.h"
#include <assert.h>
#include <cui/cui.h>
#include <cui/cui_app.h>
#include <cui/cui_icons.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../core/platform.h"
#include <math.h>

typedef struct {
    hl_db *db;
    int route;          /* index into ROUTES */
    int dark;
    char search[128];
    char filter[128];
    char status[384];
    int page;
    int pdf_page;       /* HL_PAGE_A4 / HL_PAGE_A5 / HL_PAGE_THERMAL80 */
    /* invoice editor */
    char inv_contact[128], inv_number[32], inv_date[32], inv_warehouse[64];
    char inv_original[32], inv_reason[64], inv_method[64], inv_cash[64];
    char inv_due[32], inv_paid[32], inv_note[256];
    char inv_assignee[160];
    HlEditorLine lines[8];
    int line_count;
    char discount_pct[32], tax_pct[32];
    char inv_idem[128], pay_idem[128]; /* stable pending idempotency keys */
    /* reporting date range: Jalali input text + applied ISO bounds */
    char report_from[32], report_to[32];
    char report_from_iso[16], report_to_iso[16];
    /* generic form */
    char form[12][128];
    char form_route[48];
    int fonts_loaded;
    /* custom RTL text field registry/focus (logical-order buffers) */
    struct { char id[64]; char *buf; size_t cap; int rtl, password; } fields[80];
    int nfields;
    char focus_id[64];
    size_t cursor;
    long anchor; /* selection anchor byte offset, -1 = none */
    /* functional-spec state */
    struct {
        int theme_mode; /* 0 light, 1 dark, 2 system */
        int accent; char accent_hex[16];
        int font_size, table_font_size, icon_size, scale, density, radius;
        /* scale = zoom percent (50-200), stored as ui.scale + ui.zoom */
        int sidebar_width, sidebar_collapsed, zebra, grid, contrast;
        int digits; /* 0 Persian, 1 Latin */
        int language; /* 0 fa RTL, 1 en (partial LTR labels) */
        int motion; /* percent, 100 = normal, 0 = reduced */
    } prefs, prefs_draft;
    int prefs_loaded, appearance_editing;
    int search_open, search_sel, enter_pressed;
    int show_notifications, locked;
    int profile_menu_req; /* 0 none, 1 toggle, 2 close (popover owns state) */
    int nav_open; /* small breakpoint: navigation drawer open */
    int64_t sel_contact_id, sel_document_id, sel_product_id;
    int64_t pick_contact_id, pick_warehouse_id, pick_cash_id;
    int64_t pick_assignee_id, sel_user_id;
    int profile_filter, profile_desc;
    int buyer_filter, buyer_desc;
    int dash_range; /* HL_DASH_RANGE_* selector */
    /* payment screenshot attachments */
    char att_caption[256];
    char att_staged_path[1024], att_staged_caption[256];
    int64_t att_viewer_id;
    cui_image_view att_viewer_view;
    struct { int64_t id; char sha[65]; cui_texture tex; int w, h, failed; }
        att_tex[64];
    int att_tex_next;
    int64_t pick_contact2_id, pick_warehouse2_id, pick_cash2_id, pick_product_id;
    int picker_kind; /* 0 none 1 contact 2 product 3 warehouse 4 cash 5 assignee */
    int picker_target; /* form field index or invoice line or -1 invoice */
    char picker_search[128];
    /* barcode/QR scan dialog (invoice editor) */
    struct {
        int open;
        HlCamera *cam;
        char device[64];
        char devices[8][64];
        char device_labels[8][64];
        int ndevices, device_idx;
        char manual[128];
        char status[320];
        char last_code[128], last_format[32], last_product[160];
        char unknown_code[128];
        char last_seen_code[128];
        double last_seen_at; /* monotonic seconds, debounce */
        double last_decode_at;
        uint64_t frame_seq;
        unsigned char *rgba, *gray;
        size_t rgba_cap, gray_cap;
        int frame_w, frame_h, have_frame;
        cui_texture tex;
        int tex_w, tex_h;
        int added_count;
        char preset_image[1024]; /* dev/screenshot preset */
        char preset_code[128];
        int preset_done;
        char return_route[48]; /* invoice editor to resume after
                                  creating a product for a scan */
        char return_code[128];
    } scan;
    int sort_col, sort_desc, status_idx;
    char table_status[64];
    int confirm_void, confirm_delete;
    int contact_tab; /* 0 ledger 1 invoices 2 payments 3 returns 4 info */
    int64_t sel_journal_id, sel_cash_id, sel_cheque_id;
    int confirm_kind; /* 0 none 1 void 2 delete-draft 3 cheque-settle 4 delete-attachment */
    int64_t confirm_entity;
    int dirty; char pending_nav[48];
    char theme_path[256];
    char accent_hex_input[16];
    /* offline onboarding / local security */
    int authenticated;
    char db_path[640];
    char auth_user[128];
    struct {
        char biz_name[128], owner[128], tax[64], phone[64], address[256];
        char fiscal_start[32], fiscal_end[32];
        int currency_idx, display_idx, calendar_idx;
        char warehouse[128], cash[128];
        char admin_name[128], admin_user[128];
        int protected_mode;
        char pw[160], pw2[160];
        char recovery_key[64];
        int recovery_ack;
        hl_credential staged;
        int staged_context; /* 0 setup 1 set-password 2 rotate */
        char backup_path[512];
        int backup_auto, theme_idx, lang_idx;
        int review_ack;
        char login_business[128], login_user[128], login_pw[160];
        int remember;
        int remove_method; /* 0 password 1 recovery key */
        char remove_secret[160], remove_origin[32], grant_token[64];
        int confirm_ack;
        char set_pw[160], set_pw2[160];
        char change_cur[160], change_new[160], change_confirm[160];
        char rotate_pw[160];
        int rotate_auth_open;
        char restore_path[512], restore_dest[640], restore_secret[160];
        char restore_summary[512];
        int restore_ack, restore_inspected;
        char cancel_from[48], restore_origin[48];
        char error[256];
        int show_pw[8];
        char selected_user[128];
        char lic_endpoint[512], lic_code[160], lic_affiliate[64];
        int lic_share;
    } ob;
    /* networking: local config separate from business DB; password
     * is held only in client_pw until the connect attempt ends. */
    struct {
        hl_net_config cfg;
        int loaded;
        char data_dir[512], config_path[640], cert_dir[640];
        char client_settings_path[640];
        hl_net_server *server;
        char host_port[16], client_host[256], client_port[16];
        char client_user[128], client_pw[160], device[128];
        char probe_host[256];
        int probe_port, probe_ok, fp_confirmed, fp_mismatch;
        char probe_fp[96], probe_biz[128], host_fp[96];
        char error[384];
        char lan[8][64];
        int lan_count, lan_loaded;
    } net;
    /* licensing */
    struct {
        char endpoint[512], code[160], affiliate[64];
        int share, loaded;
        hl_license_status status;
        hl_server_notification notes[64];
        int nnotes, unread, notes_loaded, endpoint_loaded;
        int notif_req; /* 1 toggle popover */
    } lic;
} App;
static App A;
char hl_shot_discount_pct[32] = "", hl_shot_line_price[32] = "";
char hl_shot_line_discount[32] = "";
static void set_status_ok(const char *msg);
static int have_file_dialog(void);
static void set_status_err(void);
static void open_document_detail(int64_t doc_id);
static void dispatch_action(const char *action_id, int entity_kind,
                            int64_t entity_id, const char *origin_route);
static cui_texture logo_texture(cui_ctx *ui); /* approved logo, below */
static void request_nav(const char *route_id);
static void ob_action(const char *action_id);
static int is_onboarding_route(const char *id);
static void ob_wipe_secrets(void);
static void net_action(const char *action_id, int64_t entity_id);
static void net_disconnect_to_connect(const char *msg);
static int net_is_remote(void);
static void current_role(char *out, size_t cap);
static const char *role_fa(const char *role);
static void manifest_write(const char *path);
static void net_paths_init(void);
static int net_host_start(void);
static int net_host_start_as(int check_role);
static void lic_reload(void);
static int attachment_can_write(void);
static int attachment_add_from_path(int64_t document_id,
                                    int64_t payment_document_id,
                                    const char *path, const char *caption);
static void license_view(cui_ctx *ui);
static int scan_add_code(const char *code, const char *format);

static const HlRoute *route_by_id(const char *id) {
    for (int i = 0; i < ROUTE_COUNT; i++)
        if (strcmp(ROUTES[i].id, id) == 0) return &ROUTES[i];
    return &ROUTES[0];
}
static void go(const char *id) {
    for (int i = 0; i < ROUTE_COUNT; i++)
        if (strcmp(ROUTES[i].id, id) == 0) { A.route = i; A.page = 0; A.filter[0] = 0; A.status_idx = 0; A.sort_col = -1;
            if (strcmp(ROUTES[A.route].id, "appearance")) A.appearance_editing = 0;
            A.dirty = 0; A.confirm_kind = 0;
            return; }
}
/* Persisted session: lock/logout write through to the DB so they
 * survive restart; login/setup save an active session (core). */
static void lock_session_ui(void) {
    if (net_is_remote()) {
        net_disconnect_to_connect("نشست شبکه قفل شد؛ برای ادامه دوباره به میزبان وصل شوید.");
        return;
    }
    /* Unprotected accounts have no meaningful password lock. */
    if (!A.db || hl_user_protection(A.db, A.auth_user) != 1) {
        set_status_ok("این حساب رمز عبور ندارد؛ قفل رمز برای آن فعال نیست. از «خروج از حساب» استفاده کنید.");
        return;
    }
    hl_session_lock(A.db);
    A.locked = 1;
    A.authenticated = 0;
    ob_wipe_secrets();
    snprintf(A.ob.login_user, sizeof A.ob.login_user, "%s", A.auth_user);
    go("login");
    set_status_ok("نشست قفل شد. برای ادامه وارد شوید.");
}
static void logout_session_ui(void) {
    if (net_is_remote()) {
        net_disconnect_to_connect("از میزبان جدا شدید.");
        return;
    }
    if (A.db) hl_session_logout(A.db);
    A.locked = 1;
    A.authenticated = 0;
    ob_wipe_secrets();
    A.profile_menu_req = 2;
    /* Route by startup policy, not hardcoded login: protected ->
     * login, unprotected -> account selection. */
    if (A.db && hl_user_protection(A.db, A.auth_user) == 1) {
        snprintf(A.ob.login_user, sizeof A.ob.login_user, "%s", A.auth_user);
        go("login");
    } else {
        go("no-password");
    }
    set_status_ok("خارج شدید.");
}
static void current_username(char *out, size_t cap) {
    hl_session s;
    out[0] = 0;
    if (A.auth_user[0]) { snprintf(out, cap, "%s", A.auth_user); return; }
    if (!A.db) return;
    if (hl_session_get(A.db, &s) == HL_OK && s.username[0])
        snprintf(out, cap, "%s", s.username);
    else
        hl_get_setting(A.db, "owner_username", out, cap);
}
static void current_role(char *out, size_t cap) {
    char user[128] = "";
    out[0] = 0;
    if (!A.db) return;
    current_username(user, sizeof user);
    if (user[0]) hl_user_role(A.db, user, out, cap);
    if (!out[0] && !net_is_remote())
        snprintf(out, cap, "owner"); /* legacy local owner */
}
static const char *role_fa(const char *role) {
    if (!strcmp(role, "accountant")) return "حسابدار";
    if (!strcmp(role, "viewer")) return "مشاهده‌گر";
    return "مالک";
}
/* Default assignee for new invoices/payments: the current user.
 * Core stamps the creator from the session/host connection and
 * validates the assignee; the picker only chooses among active users. */
static void default_assignee(char *name, size_t cap) {
    A.pick_assignee_id = 0;
    if (name && cap) name[0] = 0;
    if (!A.db) return;
    int64_t id = 0;
    if (hl_current_user_id(A.db, &id) != HL_OK || !id) return;
    A.pick_assignee_id = id;
    hl_named users[64]; int n = 0;
    hl_list_assignable_users(A.db, users, 64, &n);
    for (int i = 0; i < n; i++)
        if (users[i].id == id && name && cap)
            snprintf(name, cap, "%s", users[i].name);
    if (name && cap && !name[0]) current_username(name, cap);
}
static void prefs_defaults(void) {
    memset(&A.prefs, 0, sizeof A.prefs);
    A.prefs.font_size = 14; A.prefs.table_font_size = 13;
    A.prefs.icon_size = 18; A.prefs.scale = 100; A.prefs.radius = 12;
    A.prefs.sidebar_width = 224; A.prefs.zebra = 1; A.prefs.motion = 100;
    A.prefs_draft = A.prefs;
}
static int pref_get_int(const char *key, int def) {
    char v[64] = "";
    if (A.db && hl_get_setting(A.db, key, v, sizeof v) == HL_OK && v[0]) return atoi(v);
    return def;
}
static void prefs_load(void) {
    if (A.prefs_loaded || !A.db) return;
    A.prefs_loaded = 1;
    prefs_defaults();
    A.prefs.theme_mode = pref_get_int("ui.theme_mode", A.dark ? 1 : 0);
    A.prefs.accent = pref_get_int("ui.accent", 0);
    hl_get_setting(A.db, "ui.accent_hex", A.prefs.accent_hex, sizeof A.prefs.accent_hex);
    A.prefs.font_size = pref_get_int("ui.font_size", 14);
    A.prefs.table_font_size = pref_get_int("ui.table_font_size", 13);
    A.prefs.icon_size = pref_get_int("ui.icon_size", 18);
    /* Zoom: explicit ui.zoom wins; older ui.scale values (80-150)
     * keep working as the same zoom percentage. */
    {
        char zv[64] = "";
        if (hl_get_setting(A.db, "ui.zoom", zv, sizeof zv) == HL_OK && zv[0])
            A.prefs.scale = atoi(zv);
        else
            A.prefs.scale = pref_get_int("ui.scale", HL_ZOOM_DEFAULT);
        A.prefs.scale = hl_zoom_clamp(A.prefs.scale);
    }
    A.prefs.density = pref_get_int("ui.density", 0);
    A.prefs.radius = pref_get_int("ui.radius", 12);
    A.prefs.sidebar_width = pref_get_int("ui.sidebar_width", 224);
    A.prefs.sidebar_collapsed = pref_get_int("ui.sidebar_collapsed", 0);
    A.prefs.zebra = pref_get_int("ui.zebra", 1);
    A.prefs.grid = pref_get_int("ui.grid", 0);
    A.prefs.contrast = pref_get_int("ui.contrast", 0);
    A.prefs.digits = pref_get_int("ui.digits", 0);
    A.prefs.motion = pref_get_int("ui.motion", 100);
    char lang[16] = "";
    hl_get_setting(A.db, "ui.language", lang, sizeof lang);
    A.prefs.language = !strcmp(lang, "en") ? 1 : 0;
    A.prefs_draft = A.prefs;
    A.dark = A.prefs.theme_mode == 1;
}
static void pref_set_int(const char *key, int v) {
    char buf[32]; snprintf(buf, sizeof buf, "%d", v);
    if (A.db) hl_set_setting(A.db, key, buf);
}
static void prefs_save(void) {
    if (!A.db) return;
    pref_set_int("ui.theme_mode", A.prefs.theme_mode);
    pref_set_int("ui.accent", A.prefs.accent);
    hl_set_setting(A.db, "ui.accent_hex", A.prefs.accent_hex);
    pref_set_int("ui.font_size", A.prefs.font_size);
    pref_set_int("ui.table_font_size", A.prefs.table_font_size);
    pref_set_int("ui.icon_size", A.prefs.icon_size);
    A.prefs.scale = hl_zoom_clamp(A.prefs.scale);
    pref_set_int("ui.scale", A.prefs.scale);
    pref_set_int("ui.zoom", A.prefs.scale);
    pref_set_int("ui.density", A.prefs.density);
    pref_set_int("ui.radius", A.prefs.radius);
    pref_set_int("ui.sidebar_width", A.prefs.sidebar_width);
    pref_set_int("ui.sidebar_collapsed", A.prefs.sidebar_collapsed);
    pref_set_int("ui.zebra", A.prefs.zebra);
    pref_set_int("ui.grid", A.prefs.grid);
    pref_set_int("ui.contrast", A.prefs.contrast);
    pref_set_int("ui.digits", A.prefs.digits);
    pref_set_int("ui.motion", A.prefs.motion);
    hl_set_setting(A.db, "ui.language", A.prefs.language ? "en" : "fa");
    hl_set_setting(A.db, "ui.direction", A.prefs.language ? "ltr" : "rtl");
}
static int active_prefs_is_draft(void) {
    return A.appearance_editing && !strcmp(ROUTES[A.route].id, "appearance");
}
#define P_ (active_prefs_is_draft() ? A.prefs_draft : A.prefs)
/* Single zoom factor: font_scale and scaled dimensions derive from
 * it once (base font-size pref is not pre-multiplied, so no
 * double-scaling). */
static float zoom_factor(void) { return hl_zoom_factor(P_.scale); }
static float zpx(float base) { return base * zoom_factor(); }
static float zpx_min(float base, float min_px) {
    float v = zpx(base);
    return v < min_px ? min_px : v;
}
/* Ctrl+Plus/Minus/0: persist immediately, even inside Appearance
 * (draft zoom follows so Cancel cannot undo a shortcut zoom). */
/* Responsive breakpoints from effective width (viewport / zoom):
 * small <760 drawer nav + stacked, compact <1024 icons-only +
 * stacked panels, medium <1280 narrowed sidebar, wide full.
 * See src/ui/responsive.h. */
static HlBreakpoint resp_bp(cui_ctx *ui) {
    return hl_breakpoint_for(cui_viewport_size(ui).x, P_.scale);
}
static int bp_small(cui_ctx *ui) { return resp_bp(ui) == HL_BP_SMALL; }
static int bp_stacked(cui_ctx *ui) { return resp_bp(ui) <= HL_BP_COMPACT; }
static int compact_layout(cui_ctx *ui) { return bp_stacked(ui); }
static float dialog_w(cui_ctx *ui, float preferred) {
    return hl_dialog_width(preferred, cui_viewport_size(ui).x);
}
/* Segmented control on wide/medium; wrapping choice chips when
 * stacked, where a segmented row would truncate its labels. */
static void choice_control(cui_ctx *ui, const char *id,
                           const char *const *labels, int n, int *idx) {
    if (!bp_stacked(ui)) {
        cui_segmented(ui, id, labels, n, idx);
        return;
    }
    cui_push_id(ui, id);
    cui_row(ui, .width = CUI_FILL, .gap = 8, .wrap = true,
            .direction = CUI_DIRECTION_RTL) {
        for (int i = 0; i < n; i++) {
            cui_push_id_int(ui, i);
            if (cui_button(ui, labels[i],
                           .variant = *idx == i ? CUI_BUTTON_PRIMARY
                                                : CUI_BUTTON_OUTLINE,
                           .size = CUI_SIZE_SM))
                *idx = i;
            cui_pop_id(ui);
        }
    }
    cui_pop_id(ui);
}
static void zoom_set_persisted(int zoom) {
    A.prefs.scale = hl_zoom_clamp(zoom);
    A.prefs_draft.scale = A.prefs.scale;
    pref_set_int("ui.scale", A.prefs.scale);
    pref_set_int("ui.zoom", A.prefs.scale);
    char pct[32], msg[128];
    hl_format_money(pct, sizeof pct, A.prefs.scale);
    snprintf(msg, sizeof msg, "بزرگ‌نمایی: %s٪", pct);
    set_status_ok(msg);
}
static const char *icon_for(const char *name) {
    if (!strcmp(name, "dashboard")) return CUI_ICON_LAYOUT_DASHBOARD;
    if (!strcmp(name, "users")) return CUI_ICON_USERS;
    if (!strcmp(name, "receipt")) return CUI_ICON_FILE_TEXT;
    if (!strcmp(name, "cart")) return CUI_ICON_SHOPPING_CART;
    if (!strcmp(name, "return")) return CUI_ICON_UNDO_2;
    if (!strcmp(name, "box")) return CUI_ICON_BOX;
    if (!strcmp(name, "wallet")) return CUI_ICON_WALLET;
    if (!strcmp(name, "bank")) return CUI_ICON_BUILDING_2;
    if (!strcmp(name, "book")) return CUI_ICON_BOOKMARK;
    if (!strcmp(name, "chart")) return CUI_ICON_CHART_BAR;
    if (!strcmp(name, "settings")) return CUI_ICON_SETTINGS;
    if (!strcmp(name, "network")) return CUI_ICON_WIFI;
    if (!strcmp(name, "calendar")) return CUI_ICON_CALENDAR;
    if (!strcmp(name, "shield")) return CUI_ICON_SHIELD;
    if (!strcmp(name, "print")) return CUI_ICON_PRINTER;
    return CUI_ICON_CHEVRON_LEFT;
}
/* Approved design tokens (New Layouts v2 board; assets/tokens.json). */
static cui_color C_CANVAS, C_SURFACE, C_TEXT, C_MUTED, C_BORDER, C_ACCENT,
    C_SOFT, C_DANGER, C_WARN, C_DEEP, C_INFO, C_SUCCESS,
    C_HOVER, C_PRESSED;
static void palette(void) {
    if (A.dark) {
        C_CANVAS = CUI_RGB(0x0c1713); C_SURFACE = CUI_RGB(0x14231d);
        C_TEXT = CUI_RGB(0xecfdf5); C_MUTED = CUI_RGB(0x9fb3aa);
        C_BORDER = CUI_RGB(0x24473a); C_ACCENT = CUI_RGB(0x22c55e);
        C_SOFT = CUI_RGB(0x123b2a); C_DEEP = CUI_RGB(0x16a34a);
    } else {
        C_CANVAS = CUI_RGB(0xf3f4f6); C_SURFACE = CUI_RGB(0xffffff);
        C_TEXT = CUI_RGB(0x111827); C_MUTED = CUI_RGB(0x6b7280);
        C_BORDER = CUI_RGB(0xe5e7eb); C_ACCENT = CUI_RGB(0x16a34a);
        C_SOFT = CUI_RGB(0xdcfce7); C_DEEP = CUI_RGB(0x064e3b);
    }
    C_DANGER = CUI_RGB(0xef4444); C_WARN = CUI_RGB(0xf59e0b);
    C_INFO = CUI_RGB(0x0ea5e9); C_SUCCESS = CUI_RGB(0x22c55e);
    /* Accent presets + optional custom HEX (contrast-validated on apply).
     * Preset 0 is the approved primary green. */
    static const unsigned presets[6] = {0x16a34a, 0x2563eb, 0x7c3aed,
                                        0xdb2777, 0xea580c, 0x0f766e};
    int ai = P_.accent < 0 || P_.accent > 5 ? 0 : P_.accent;
    unsigned accent = presets[ai];
    if (P_.accent_hex[0] == '#' && strlen(P_.accent_hex) == 7)
        accent = (unsigned)strtoul(P_.accent_hex + 1, NULL, 16);
    C_ACCENT = CUI_RGB(accent);
    if (A.dark) {
        unsigned r = ((accent >> 16) & 255) / 2 + 80;
        unsigned g = ((accent >> 8) & 255) / 2 + 80;
        unsigned b = (accent & 255) / 2 + 80;
        C_ACCENT = CUI_RGB((r << 16) | (g << 8) | b);
    }
    if (P_.contrast) {
        C_TEXT = A.dark ? CUI_RGB(0xffffff) : CUI_RGB(0x000000);
        C_MUTED = A.dark ? CUI_RGB(0xd7e3e3) : CUI_RGB(0x334155);
        C_BORDER = A.dark ? CUI_RGB(0x5b737a) : CUI_RGB(0x94a3b8);
    }
    /* Hover/pressed states derive from the resolved accent (preset or
     * custom HEX) mixed into the surface, so a non-green accent never
     * gets green mint hover. Default green hover ~= mint #DCFCE7 and
     * pressed is a deeper mint; dark mode mixes more accent in so the
     * state stays visible on the dark surface; high contrast mixes
     * further still. C_SOFT (tiles/chips) follows the accent too. */
    C_SOFT = cui_mix(C_SURFACE, C_ACCENT, A.dark ? 0.24f : 0.17f);
    C_HOVER = cui_mix(C_SURFACE, C_ACCENT,
                      P_.contrast ? 0.27f : A.dark ? 0.20f : 0.13f);
    C_PRESSED = cui_mix(C_SURFACE, C_ACCENT,
                        P_.contrast ? 0.40f : A.dark ? 0.33f : 0.23f);
    if (ai != 0 || P_.accent_hex[0])
        C_DEEP = cui_mix(C_ACCENT, CUI_RGB(0x000000), A.dark ? 0.15f : 0.45f);
}
static void apply_theme(cui_ctx *ui) {
    palette();
    cui_theme *t = cui_theme_get(ui);
    t->colors[CUI_TOKEN_BACKGROUND] = C_CANVAS;
    t->colors[CUI_TOKEN_SURFACE] = C_SURFACE;
    t->colors[CUI_TOKEN_SURFACE_RAISED] = C_SURFACE;
    t->colors[CUI_TOKEN_SURFACE_MUTED] = A.dark ? CUI_RGB(0x1b2f27) : CUI_RGB(0xf3f4f6);
    t->colors[CUI_TOKEN_FOREGROUND] = C_TEXT;
    t->colors[CUI_TOKEN_TEXT_SECONDARY] = C_MUTED;
    t->colors[CUI_TOKEN_TEXT_MUTED] = C_MUTED;
    t->colors[CUI_TOKEN_BORDER] = C_BORDER;
    t->colors[CUI_TOKEN_BORDER_SUBTLE] = C_BORDER;
    t->colors[CUI_TOKEN_BORDER_STRONG] = C_BORDER;
    t->colors[CUI_TOKEN_ACCENT] = C_ACCENT;
    t->colors[CUI_TOKEN_ACCENT_STRONG] = C_ACCENT;
    t->colors[CUI_TOKEN_ACCENT_SUBTLE] = C_SOFT;
    t->colors[CUI_TOKEN_ACCENT_FOREGROUND] = CUI_RGB(0xffffff);
    t->colors[CUI_TOKEN_DANGER] = C_DANGER;
    t->colors[CUI_TOKEN_WARNING] = C_WARN;
    t->colors[CUI_TOKEN_SUCCESS] = C_SUCCESS;
    t->colors[CUI_TOKEN_INFO] = C_INFO;
    /* Interaction states: CUI buttons/menus/selects/cards paint hover
     * from HOVER, pressed/selected/menu-highlight from ACTIVE, outline
     * and card hover borders from BORDER_STRONG, switch/checkbox tracks
     * from CONTROL_TRACK_HOVER. Setting every token here is what makes
     * hover+click feedback consistent app-wide (all cui_button /
     * cui_icon_button / cui_menu_item call sites inherit it). */
    t->colors[CUI_TOKEN_HOVER] = C_HOVER;
    t->colors[CUI_TOKEN_ACTIVE] = C_PRESSED;
    t->colors[CUI_TOKEN_ACCENT_STRONG] =
        cui_mix(C_ACCENT, CUI_RGB(0x000000), A.dark ? 0.05f : 0.28f);
    t->colors[CUI_TOKEN_BORDER_STRONG] = cui_mix(C_BORDER, C_TEXT, 0.38f);
    t->colors[CUI_TOKEN_CONTROL_ON] = C_ACCENT;
    t->colors[CUI_TOKEN_CONTROL_GLYPH] = CUI_RGB(0xffffff);
    t->colors[CUI_TOKEN_CONTROL_TRACK] = cui_mix(C_SURFACE, C_TEXT, 0.16f);
    t->colors[CUI_TOKEN_CONTROL_TRACK_HOVER] =
        cui_mix(C_SURFACE, C_ACCENT, 0.38f);
    t->colors[CUI_TOKEN_CONTROL_THUMB] = C_SURFACE;
    t->colors[CUI_TOKEN_CONTROL_THUMB_ON] = CUI_RGB(0xffffff);
    t->colors[CUI_TOKEN_FOCUS_RING] = C_ACCENT;
    t->colors[CUI_TOKEN_SERIES_1] = C_DEEP;
    t->colors[CUI_TOKEN_SERIES_2] = C_ACCENT;
    t->colors[CUI_TOKEN_SERIES_3] = C_SUCCESS;
    t->colors[CUI_TOKEN_SERIES_4] = C_INFO;
    t->colors[CUI_TOKEN_SERIES_5] = C_WARN;
    t->colors[CUI_TOKEN_SERIES_6] = C_DANGER;
    /* Design-system radii: control 8 / panel 12 / card 16, matching the
     * dashboard. Appearance radius shifts panel+card together. */
    t->radius_control = 8;
    t->radius_panel = P_.radius;
    t->radius_surface = P_.radius + 4;
    t->text_xs = P_.font_size - 3; t->text_sm = P_.font_size - 2;
    t->text_body = P_.font_size; t->text_lg = P_.font_size + 2;
    /* Vazirmatn type scale: h1 32 / h2 24 / h3 20 / h4 16. */
    t->heading[0] = 32; t->heading[1] = 24; t->heading[2] = 20; t->heading[3] = 16;
    {
        float base = P_.density == 1 ? 34 : P_.density == 2 ? 46 : 40;
        t->control_md = zpx_min(base, 30);
        t->control_sm = zpx_min(base - 8, 26);
        t->control_lg = zpx_min(base + 6, 34);
    }
    t->shadow_resting[0] = (cui_shadow){1, 3, 0, A.dark ? 0.25f : 0.05f};
    t->shadow_resting[1] = (cui_shadow){0, 0, 0, 0};
    t->shadow_raised[0] = (cui_shadow){2, 8, 0, A.dark ? 0.35f : 0.08f};
    t->shadow_raised[1] = (cui_shadow){0, 0, 0, 0};
    t->font_scale = zoom_factor();
    t->motion = P_.motion / 100.0f;
}
/* Hover/pressed prediction for custom canvas/box surfaces: CUI paints
 * canvas callbacks after layout with data copied at submission, so the
 * state must be known before submitting. The previous frame's rect for
 * this id (cui_get_rect) plus the live mouse position gives it; the
 * first frame simply shows the resting state. */
static int ui_hover_state(cui_ctx *ui, const char *id, int *pressed) {
    cui_rect r = cui_get_rect(ui, cui_make_id(ui, id));
    cui_vec2 m = cui_mouse_pos(ui);
    int hovered = r.w > 0 && m.x >= r.x && m.x < r.x + r.w &&
                  m.y >= r.y && m.y < r.y + r.h;
    if (pressed)
        *pressed = hovered && cui_mouse_down(ui, CUI_MOUSE_LEFT);
    return hovered;
}
static int try_font(cui_ctx *ui, const char *dir, const char *file, cui_font *out) {
    if (!dir || !*dir) return 0;
    char path[1024];
    snprintf(path, sizeof path, "%s/%s", dir, file);
    cui_font f = cui_font_load_file(ui, path);
    if (f < 0) return 0;
    *out = f;
    return 1;
}
static void load_fonts(cui_ctx *ui) {
    if (A.fonts_loaded) return;
    A.fonts_loaded = 1;
    /* Vazirmatn is the primary UI font (pinned release, OFL-1.1; fetched at
     * build time, installed under share/helium/fonts). Search order:
     * $HELIUM_FONT_DIR, ./assets/fonts, installed share dir, build font dir,
     * system font dirs. Noto Arabic is only a fallback. */
    const char *dirs[10];
    char installed[1024] = "", exe_dir[1024] = "", exe_fonts[1200] = "",
         exe_share_fonts[1200] = "";
#ifdef HELIUM_INSTALL_DATA_DIR
    snprintf(installed, sizeof installed, "%s/fonts", HELIUM_INSTALL_DATA_DIR);
#endif
    if (hl_plat_exe_dir(exe_dir, sizeof exe_dir) == 0) {
        snprintf(exe_share_fonts, sizeof exe_share_fonts,
                 "%s/../share/helium/fonts", exe_dir);
        snprintf(exe_fonts, sizeof exe_fonts, "%s/fonts", exe_dir);
    }
    dirs[0] = getenv("HELIUM_FONT_DIR");
    dirs[1] = exe_share_fonts[0] ? exe_share_fonts : NULL;
    dirs[2] = exe_fonts[0] ? exe_fonts : NULL;
    dirs[3] = "assets/fonts";
    dirs[4] = installed;
#ifdef HELIUM_FONT_DIR
    dirs[5] = HELIUM_FONT_DIR;
#else
    dirs[5] = NULL;
#endif
    dirs[6] = "/usr/share/fonts/truetype/vazirmatn";
    dirs[7] = "/usr/local/share/fonts";
    dirs[8] = "/usr/share/fonts";
    dirs[9] = NULL;
    cui_font regular = -1, medium = -1, bold = -1;
    for (int i = 0; i < 9; i++) {
        if (!dirs[i] || !dirs[i][0]) continue;
        if (regular < 0) try_font(ui, dirs[i], "Vazirmatn-Regular.ttf", &regular);
        if (medium < 0) try_font(ui, dirs[i], "Vazirmatn-Medium.ttf", &medium);
        if (bold < 0) try_font(ui, dirs[i], "Vazirmatn-Bold.ttf", &bold);
    }
    if (regular >= 0) {
        cui_font_set_role(ui, CUI_FONT_BODY, regular);
        cui_font_set_role(ui, CUI_FONT_MONO, regular);
        if (medium < 0) medium = regular;
        if (bold < 0) bold = medium;
        cui_font_set_role(ui, CUI_FONT_MEDIUM, medium);
        cui_font_set_role(ui, CUI_FONT_DISPLAY, bold);
        return;
    }
    /* Fallback only when Vazirmatn files are missing. */
    static const char *nregular[] = {
        "/usr/share/fonts/truetype/noto/NotoSansArabic-Regular.ttf",
        "/usr/share/fonts/truetype/noto/NotoKufiArabic-Regular.ttf", NULL};
    static const char *nbold[] = {
        "/usr/share/fonts/truetype/noto/NotoSansArabic-Bold.ttf",
        "/usr/share/fonts/truetype/noto/NotoKufiArabic-Bold.ttf", NULL};
    cui_font fr = -1, fb = -1;
    for (int i = 0; nregular[i] && fr < 0; i++) fr = cui_font_load_file(ui, nregular[i]);
    for (int i = 0; nbold[i] && fb < 0; i++) fb = cui_font_load_file(ui, nbold[i]);
    if (fr >= 0) {
        cui_font_add_fallback(ui, CUI_FONT_BODY, fr);
        cui_font_add_fallback(ui, CUI_FONT_MEDIUM, fr);
        cui_font_add_fallback(ui, CUI_FONT_MONO, fr);
    }
    if (fb >= 0) {
        cui_font_add_fallback(ui, CUI_FONT_DISPLAY, fb);
        cui_font_add_fallback(ui, CUI_FONT_MEDIUM, fb);
    }
}
static void text_r(cui_ctx *ui, const char *s, float size, cui_color color, int bold) {
    cui_text(ui, s, .size = size, .color = color, .align = CUI_TEXT_RIGHT,
             .font = bold ? CUI_FONT_MEDIUM : CUI_FONT_BODY,
             .direction = CUI_DIRECTION_RTL);
}
static void card_begin(cui_ctx *ui, const char *id) {
    cui_box_begin(ui, &(cui_box){._ = 0, .id = id, .dir = CUI_COLUMN,
        .width = CUI_FILL, .pad = hl_card_pad(resp_bp(ui)), .gap = 16, .bg = C_SURFACE,
        .border = 1, .border_color = C_BORDER, .radius = P_.radius + 4,
        .elevation = CUI_ELEVATION_RESTING,
        .direction = CUI_DIRECTION_RTL});
}
static void card_end(cui_ctx *ui) { cui_box_end(ui); }
/* Shared design-system components (dashboard language on every page):
 * mint icon tile, section title, empty state. */
static void icon_tile(cui_ctx *ui, const char *icon, float box_px) {
    cui_box(ui, .width = CUI_PX(box_px), .height = CUI_PX(box_px),
            .bg = C_SOFT, .radius = 12, .align = CUI_ALIGN_CENTER,
            .justify = CUI_JUSTIFY_CENTER, .direction = CUI_DIRECTION_RTL) {
        cui_icon(ui, icon, box_px * 0.52f, C_ACCENT);
    }
}
static void section_title(cui_ctx *ui, const char *icon, const char *title) {
    cui_row(ui, .width = CUI_FILL, .gap = 10, .align = CUI_ALIGN_CENTER,
            .direction = CUI_DIRECTION_RTL) {
        icon_tile(ui, icon, 36);
        text_r(ui, title, 16, C_TEXT, 1);
    }
}
static void empty_state(cui_ctx *ui, const char *icon, const char *msg) {
    cui_box(ui, .dir = CUI_COLUMN, .width = CUI_FILL, .pad = 24, .gap = 10,
            .bg = C_CANVAS, .border = 1, .border_color = C_BORDER,
            .radius = 12, .align = CUI_ALIGN_CENTER,
            .direction = CUI_DIRECTION_RTL) {
        icon_tile(ui, icon, 44);
        cui_text(ui, msg, .size = 13, .color = C_MUTED,
                 .align = CUI_TEXT_CENTER, .direction = CUI_DIRECTION_RTL);
    }
}
/* Branded invoice header (print preview + invoice detail): the
 * approved Helium logo (New Layouts v2) on a white tile (wordmark is
 * dark green, readable in dark mode), the user's business name from
 * DB, and "Helium · هلیوم". Painted on a canvas for exact RTL
 * placement; scales with zoom. */
typedef struct { char biz[128]; } BrandPaint;
static void invoice_brand_paint(cui_ctx *ui, cui_rect r, void *user) {
    BrandPaint *b = user;
    float z = zoom_factor();
    cui_push_clip(ui, r);
    float tile_w = 168 * z, tile_h = 52 * z;
    if (tile_h > r.h) { tile_h = r.h; tile_w = tile_h * 168.0f / 52.0f; }
    if (tile_w > r.w * 0.55f) { tile_w = r.w * 0.55f; tile_h = tile_w * 52.0f / 168.0f; }
    cui_rect tr = {r.x + r.w - tile_w, r.y + (r.h - tile_h) / 2, tile_w, tile_h};
    cui_draw_rect(ui, tr, CUI_CORNERS(12 * z), CUI_RGB(0xffffff));
    cui_texture tex = logo_texture(ui);
    if (tex) {
        float pad = 7 * z;
        float iw = tile_w - 2 * pad, ih = iw * 166.0f / 640.0f;
        if (ih > tile_h - 2 * pad) { ih = tile_h - 2 * pad; iw = ih * 640.0f / 166.0f; }
        cui_draw_image(ui, tex,
                       (cui_rect){tr.x + (tile_w - iw) / 2,
                                  tr.y + (tile_h - ih) / 2, iw, ih},
                       (cui_rect){0, 0, 1, 1}, CUI_CORNERS(0),
                       CUI_RGB(0xffffff));
    }
    float tx = tr.x - 14 * z; /* right edge of the text block */
    float fs = 18 * z;
    cui_text_metrics m = cui_measure_text(ui, CUI_FONT_MEDIUM, fs, b->biz, -1);
    cui_draw_text(ui, CUI_FONT_MEDIUM, fs,
                  (cui_vec2){tx - m.width, r.y + 4 * z}, C_TEXT, b->biz, -1);
    const char *brand = "Helium · هلیوم";
    fs = 13 * z;
    m = cui_measure_text(ui, CUI_FONT_BODY, fs, brand, -1);
    cui_draw_text(ui, CUI_FONT_BODY, fs,
                  (cui_vec2){tx - m.width, r.y + 32 * z}, C_ACCENT, brand, -1);
    cui_pop_clip(ui);
}
static void invoice_brand_header(cui_ctx *ui) {
    BrandPaint bp;
    memset(&bp, 0, sizeof bp);
    hl_get_setting(A.db, "business_name", bp.biz, sizeof bp.biz);
    if (!bp.biz[0]) snprintf(bp.biz, sizeof bp.biz, "کسب‌وکار");
    cui_canvas(ui, "invoice-brand", CUI_FILL, CUI_PX(zpx_min(58, 48)),
               invoice_brand_paint, &bp, sizeof bp);
}
/* Approved logo canvas: mode 1 = full logo (white tile in dark mode
 * so the dark-green wordmark stays readable), mode 0 = H mark only
 * (UV crop of the same provided artwork). */
typedef struct { int full; } LogoPaint;
static void logo_paint(cui_ctx *ui, cui_rect r, void *user) {
    LogoPaint *lp = user;
    cui_texture tex = logo_texture(ui);
    if (lp->full && A.dark)
        cui_draw_rect(ui, r, CUI_CORNERS(10), CUI_RGB(0xffffff));
    if (!tex) {
        cui_draw_rect(ui, r, CUI_CORNERS(10), C_DEEP);
        return;
    }
    float pad = lp->full && A.dark ? 5 : 0;
    cui_rect dst = {r.x + pad, r.y + pad, r.w - 2 * pad, r.h - 2 * pad};
    cui_rect uv = lp->full ? (cui_rect){0, 0, 1, 1}
                           : (cui_rect){0, 0, 0.3313f, 1};
    cui_draw_image(ui, tex, dst, uv, CUI_CORNERS(0), CUI_RGB(0xffffff));
}
static void logo_canvas(cui_ctx *ui, const char *id, float w, float h, int full) {
    LogoPaint lp = {full};
    cui_canvas(ui, id, CUI_PX(w), CUI_PX(h), logo_paint, &lp, sizeof lp);
}


/* --- sidebar nav item painted on canvas for exact RTL placement ---
 * Hover: mint (accent-derived) fill + text/icon darken to C_TEXT.
 * Pressed: deeper mint. Selected: deep-green pill, hover lightens it,
 * pressed darkens it. Focusable canvas: Tab reaches it, Enter/Space
 * activates, focus ring painted; pointer cursor on hover. */
typedef struct { char label[96]; const char *icon; int selected;
                 int hovered, pressed, focused; } NavPaint;
static void nav_paint(cui_ctx *ui, cui_rect r, void *user) {
    NavPaint *n = user;
    cui_color bg;
    int have_bg = 1;
    if (n->selected)
        bg = n->pressed ? cui_mix(C_DEEP, CUI_RGB(0x000000), 0.20f)
             : n->hovered ? cui_mix(C_DEEP, CUI_RGB(0xffffff), 0.15f)
                          : C_DEEP;
    else if (n->pressed) bg = C_PRESSED;
    else if (n->hovered) bg = C_HOVER;
    else have_bg = 0, bg = C_SURFACE;
    if (have_bg) cui_draw_rect(ui, r, CUI_CORNERS(10), bg);
    if (n->focused)
        cui_draw_rect_border(ui, (cui_rect){r.x + 1, r.y + 1, r.w - 2, r.h - 2},
                             CUI_CORNERS(9), CUI_RGBA(0x00000000), C_ACCENT, 2);
    cui_color col = n->selected ? CUI_RGB(0xffffff)
                    : (n->hovered || n->pressed || n->focused) ? C_TEXT
                                                               : C_MUTED;
    float z = zoom_factor();
    float fs = 14 * z;
    float icon = P_.icon_size * z;
    cui_rect ir = {r.x + r.w - 14 * z - icon, r.y + (r.h - icon) / 2, icon, icon};
    cui_draw_icon(ui, n->icon, ir, icon, col);
    if (r.w > 90 * z) { /* collapsed rail: icon only, label is tooltip */
        cui_text_metrics m = cui_measure_text(ui, CUI_FONT_MEDIUM, fs, n->label, -1);
        cui_push_clip(ui, r);
        cui_draw_text(ui, (n->selected || n->hovered) ? CUI_FONT_MEDIUM
                                                      : CUI_FONT_BODY, fs,
                      (cui_vec2){r.x + r.w - 24 * z - icon - m.width,
                                 r.y + (r.h - fs * 1.35f) / 2}, col, n->label, -1);
        cui_pop_clip(ui);
    }
}
static int nav_item(cui_ctx *ui, const char *id, const char *label, const char *icon, int selected) {
    NavPaint np; memset(&np, 0, sizeof np);
    snprintf(np.label, sizeof np.label, "%s", label);
    np.icon = icon; np.selected = selected;
    np.hovered = ui_hover_state(ui, id, &np.pressed);
    np.focused = cui_focus_visible(ui, cui_make_id(ui, id));
    const cui_canvas_opts opts = {.focusable = true};
    cui_canvas_result res = cui_canvas_ex(ui, id, CUI_FILL,
                                       CUI_PX(zpx_min(36, 30)), nav_paint,
                                       &np, sizeof np, &opts);
    if (res.hovered) cui_set_cursor(ui, CUI_CURSOR_HAND);
    if (res.rect.w > 0 && res.rect.w <= 90 * zoom_factor())
        cui_tooltip(ui, label);
    return res.clicked;
}
/* --- Custom RTL text field -------------------------------------------------
 * CUI shaping joins static Persian text, but built-in inputs draw unshaped
 * (separated letters). This field stores logical-order UTF-8 in the caller's
 * buffer and paints it with cui_draw_text (shaped), right-aligned for RTL.
 * Input arrives through cui_set_input_hook; focus/click via a focusable
 * canvas with component_input. */
typedef struct {
    char text[320];
    char placeholder[128];
    int focused, rtl, password, search, hovered;
    size_t cursor;
    long anchor;
} FieldPaint;
static void field_paint(cui_ctx *ui, cui_rect r, void *user) {
    FieldPaint *f = user;
    cui_draw_rect_border(ui, r, CUI_CORNERS(8), C_SURFACE,
                         f->focused ? C_ACCENT
                         : f->hovered ? cui_mix(C_BORDER, C_ACCENT, 0.55f)
                                      : C_BORDER,
                         f->focused ? 2 : 1);
    char display[320];
    if (f->password && f->text[0]) {
        size_t o = 0, pos = 0, len = strlen(f->text);
        while (pos < len && o + 4 < sizeof display) {
            memcpy(display + o, "●", 3); o += 3;
            pos = hl_utf8_next_cluster(f->text, pos);
        }
        display[o] = 0;
    } else {
        snprintf(display, sizeof display, "%s", f->text);
    }
    const char *shown = display[0] ? display : f->placeholder;
    cui_color col = display[0] ? C_TEXT : C_MUTED;
    float z = zoom_factor();
    float fs = 14 * z;
    cui_push_clip(ui, (cui_rect){r.x + 4, r.y + 2, r.w - 8, r.h - 4});
    cui_text_metrics m = cui_measure_text(ui, CUI_FONT_BODY, fs, shown, -1);
    float pad = (12 + (f->search ? 24 : 0)) * z;
    float x = f->rtl ? r.x + r.w - pad - m.width : r.x + pad;
    float y = r.y + (r.h > 48 * z ? 12 * z : (r.h - fs * 1.45f) / 2);
    if (f->focused && f->anchor >= 0 && display[0] &&
        (size_t)f->anchor != f->cursor) {
        size_t from = (size_t)f->anchor < f->cursor ? (size_t)f->anchor : f->cursor;
        size_t to = (size_t)f->anchor < f->cursor ? f->cursor : (size_t)f->anchor;
        char sel[320];
        size_t n = to - from < sizeof sel - 1 ? to - from : sizeof sel - 1;
        memcpy(sel, f->text + from, n); sel[n] = 0;
        cui_text_metrics sm = cui_measure_text(ui, CUI_FONT_BODY, fs, sel, -1);
        char prefix[320];
        size_t pn = to < sizeof prefix - 1 ? to : sizeof prefix - 1;
        memcpy(prefix, f->text, pn); prefix[pn] = 0;
        cui_text_metrics pm = cui_measure_text(ui, CUI_FONT_BODY, fs, prefix, -1);
        float sx = f->rtl ? r.x + r.w - pad - pm.width : r.x + pad + (pm.width - sm.width);
        cui_draw_rect(ui, (cui_rect){sx, y - 1, sm.width, fs * 1.6f}, CUI_CORNERS(3), C_SOFT);
    }
    if (shown[0])
        cui_draw_text(ui, CUI_FONT_BODY, fs, (cui_vec2){x, y}, col, shown, -1);
    if (f->search)
        cui_draw_icon(ui, CUI_ICON_SEARCH,
                      (cui_rect){r.x + 10 * z, r.y + (r.h - 18 * z) / 2, 18 * z, 18 * z},
                      16 * z, C_MUTED);
    if (f->focused) {
        char prefix[320];
        size_t pn = f->cursor < sizeof prefix - 1 ? f->cursor : sizeof prefix - 1;
        if (f->password) {
            size_t o = 0, pos = 0;
            while (pos < pn && o + 4 < sizeof prefix) {
                memcpy(prefix + o, "●", 3); o += 3;
                pos = hl_utf8_next_cluster(f->text, pos);
            }
            prefix[o] = 0;
        } else {
            memcpy(prefix, f->text, pn); prefix[pn] = 0;
        }
        cui_text_metrics pm = cui_measure_text(ui, CUI_FONT_BODY, fs, prefix, -1);
        float cx = f->rtl ? r.x + r.w - pad - pm.width : r.x + pad + pm.width;
        cui_draw_line(ui, (cui_vec2){cx, y}, (cui_vec2){cx, y + fs * 1.45f}, 1.5f, C_ACCENT);
    }
    cui_pop_clip(ui);
}
static int rtl_input(cui_ctx *ui, const char *id, char *buf, size_t cap,
                     const char *placeholder, cui_size width, float height,
                     int rtl, int password, int search) {
    if (A.nfields < 80) {
        int i = A.nfields++;
        snprintf(A.fields[i].id, sizeof A.fields[i].id, "%s", id);
        A.fields[i].buf = buf;
        A.fields[i].cap = cap;
        A.fields[i].rtl = rtl;
        A.fields[i].password = password;
    }
    int focused = strcmp(A.focus_id, id) == 0;
    if (focused && A.cursor > strlen(buf)) A.cursor = strlen(buf);
    FieldPaint fp;
    memset(&fp, 0, sizeof fp);
    snprintf(fp.text, sizeof fp.text, "%s", buf);
    snprintf(fp.placeholder, sizeof fp.placeholder, "%s", placeholder ? placeholder : "");
    fp.focused = focused; fp.rtl = rtl; fp.password = password; fp.search = search;
    fp.hovered = ui_hover_state(ui, id, NULL);
    fp.cursor = focused ? A.cursor : strlen(buf);
    fp.anchor = focused ? A.anchor : -1;
    const cui_canvas_opts opts = {.focusable = true, .component_input = true};
    float z = zoom_factor();
    if (width.kind == CUI_SIZE_FIXED) {
        float w = width.value * (z > 1.5f ? 1.5f : z);
        float cap_w = cui_viewport_size(ui).x * 0.38f;
        if (cap_w > 0 && w > cap_w) w = cap_w;
        width = CUI_PX(w);
    }
    float h = height * z;
    if (h < 30) h = 30;
    cui_canvas_result res = cui_canvas_ex(ui, id, width, CUI_PX(h),
                                          field_paint, &fp, sizeof fp, &opts);
    if (res.hovered) cui_set_cursor(ui, CUI_CURSOR_TEXT);
    if (res.clicked) {
        snprintf(A.focus_id, sizeof A.focus_id, "%s", id);
        A.anchor = -1;
        /* Place cursor at nearest cluster boundary to the click (approx.
         * visual mapping via shaped prefix widths). */
        size_t len = strlen(buf), best = len;
        float bestd = 1e9f;
        float pad = (12 + (search ? 24 : 0)) * z;
        for (size_t pos = 0;; pos = hl_utf8_next_cluster(buf, pos)) {
            char prefix[320];
            size_t pn = pos < sizeof prefix - 1 ? pos : sizeof prefix - 1;
            memcpy(prefix, buf, pn); prefix[pn] = 0;
            cui_text_metrics pm = cui_measure_text(ui, CUI_FONT_BODY, 14 * z, prefix, -1);
            float cx = rtl ? res.rect.w - pad - pm.width : pad + pm.width;
            float d = cx > res.mouse.x ? cx - res.mouse.x : res.mouse.x - cx;
            if (d < bestd) { bestd = d; best = pos; }
            if (pos >= len) break;
        }
        A.cursor = best;
        cui_request_component_focus(ui, cui_last_id(ui));
    }
    return focused;
}
static int field_index(const char *id) {
    for (int i = 0; i < A.nfields; i++)
        if (!strcmp(A.fields[i].id, id)) return i;
    return -1;
}
static void field_focus_index(int i) {
    if (i < 0 || i >= A.nfields) return;
    snprintf(A.focus_id, sizeof A.focus_id, "%s", A.fields[i].id);
    A.cursor = strlen(A.fields[i].buf);
    A.anchor = -1;
}

/* --- reporting date range (Jalali input, Gregorian storage) --- */
static int report_apply_range(void) {
    char from_iso[16] = "", to_iso[16] = "";
    if (A.report_from[0] &&
        hl_jalali_to_iso(A.report_from, from_iso, sizeof from_iso) != HL_OK) {
        set_status_ok("تاریخ شروع نامعتبر است؛ نمونه: ۱۴۰۴/۰۱/۰۱");
        return 0;
    }
    if (A.report_to[0] &&
        hl_jalali_to_iso(A.report_to, to_iso, sizeof to_iso) != HL_OK) {
        set_status_ok("تاریخ پایان نامعتبر است؛ نمونه: ۱۴۰۴/۱۲/۲۹");
        return 0;
    }
    if (from_iso[0] && to_iso[0] && strcmp(from_iso, to_iso) > 0) {
        set_status_ok("تاریخ شروع بعد از تاریخ پایان است.");
        return 0;
    }
    snprintf(A.report_from_iso, sizeof A.report_from_iso, "%s", from_iso);
    snprintf(A.report_to_iso, sizeof A.report_to_iso, "%s", to_iso);
    A.page = 0;
    set_status_ok(from_iso[0] || to_iso[0]
                      ? "بازه زمانی گزارش اعمال شد."
                      : "همه دوره‌ها نمایش داده می‌شود.");
    return 1;
}
static void report_clear_range(void) {
    A.report_from[0] = 0; A.report_to[0] = 0;
    A.report_from_iso[0] = 0; A.report_to_iso[0] = 0;
    A.page = 0;
    set_status_ok("بازه زمانی پاک شد؛ همه دوره‌ها نمایش داده می‌شود.");
}
static void export_report_pdf_ui(const HlRoute *route) {
    char path[1024];
    snprintf(path, sizeof path, "helium-%s.pdf", route->id);
    if (have_file_dialog()) {
        cui_file_dialog_opts opts = {.kind = CUI_FILE_SAVE,
            .title = "خروجی PDF گزارش", .filter_name = "PDF",
            .filter = "pdf", .default_name = path};
        if (!cui_app_file_dialog(NULL, &opts, path, sizeof path))
            return; /* user cancelled */
    }
    const char *headers[8];
    for (int c = 0; c < 8; c++) headers[c] = route->cols[c];
    if (hl_export_report_pdf(A.db, route->id, route->title, headers,
                             route->ncols, A.report_from_iso,
                             A.report_to_iso, path) == HL_OK) {
        char msg[240];
        snprintf(msg, sizeof msg, "PDF گزارش ذخیره شد: %.180s", path);
        set_status_ok(msg);
    } else set_status_err();
}
/* From/to Jalali inputs + apply/clear (+ PDF on report pages).
 * id_prefix keeps hub and report-page controls distinct. */
static void report_range_controls(cui_ctx *ui, const char *id_prefix,
                                  const HlRoute *route) {
    char id[64];
    cui_box(ui, .dir = CUI_ROW, .wrap = true, .width = CUI_FILL, .gap = 10,
            .align = CUI_ALIGN_CENTER, .direction = CUI_DIRECTION_RTL) {
        text_r(ui, "بازه زمانی (شمسی)", 13, C_TEXT, 1);
        text_r(ui, "از تاریخ", 12, C_MUTED, 0);
        snprintf(id, sizeof id, "%s-from", id_prefix);
        rtl_input(ui, id, A.report_from, sizeof A.report_from,
                  "۱۴۰۴/۰۱/۰۱", CUI_PX(140), 40, 0, 0, 0);
        text_r(ui, "تا تاریخ", 12, C_MUTED, 0);
        snprintf(id, sizeof id, "%s-to", id_prefix);
        rtl_input(ui, id, A.report_to, sizeof A.report_to,
                  "۱۴۰۴/۱۲/۲۹", CUI_PX(140), 40, 0, 0, 0);
        snprintf(id, sizeof id, "%s-apply", id_prefix);
        cui_push_id(ui, id);
        if (cui_button(ui, "اعمال بازه", .variant = CUI_BUTTON_PRIMARY,
                       .size = CUI_SIZE_SM))
            report_apply_range();
        cui_pop_id(ui);
        snprintf(id, sizeof id, "%s-clear", id_prefix);
        cui_push_id(ui, id);
        if (cui_button(ui, "پاک کردن بازه", .variant = CUI_BUTTON_GHOST,
                       .size = CUI_SIZE_SM))
            report_clear_range();
        cui_pop_id(ui);
        if (route) {
            snprintf(id, sizeof id, "%s-pdf", id_prefix);
            cui_push_id(ui, id);
            if (cui_button(ui, "خروجی PDF", .variant = CUI_BUTTON_OUTLINE,
                           .icon = CUI_ICON_DOWNLOAD, .size = CUI_SIZE_SM))
                export_report_pdf_ui(route);
            cui_pop_id(ui);
        }
    }
    if (route && hl_report_is_snapshot(route->id))
        text_r(ui, "این گزارش وضعیت را تا تاریخ پایان نشان می‌دهد؛ تاریخ شروع در آن اثر ندارد.",
               12, C_MUTED, 0);
    else if (route)
        text_r(ui, "تراکنش‌های بازه انتخاب‌شده (شامل هر دو سر بازه) نمایش داده می‌شوند؛ خالی یعنی همه دوره‌ها.",
               12, C_MUTED, 0);
}
static int parse_discount_pct(int *out_bps) {
    if (!A.discount_pct[0]) { *out_bps = 0; return 1; }
    return hl_parse_percent_bps(A.discount_pct, out_bps) == HL_OK;
}
static bool input_hook(cui_ctx *ui, const cui_input_event *ev, void *user) {
    (void)user;
    if (!A.focus_id[0]) return false;
    int fi = field_index(A.focus_id);
    if (fi < 0) return false;
    char *buf = A.fields[fi].buf;
    size_t cap = A.fields[fi].cap;
    int rtl = A.fields[fi].rtl;
    if (A.cursor > strlen(buf)) A.cursor = strlen(buf);
    if (ev->kind == CUI_INPUT_TEXT && ev->text && ev->text[0]) {
        if (A.anchor >= 0 && (size_t)A.anchor != A.cursor) {
            size_t from = (size_t)A.anchor < A.cursor ? (size_t)A.anchor : A.cursor;
            size_t to = (size_t)A.anchor < A.cursor ? A.cursor : (size_t)A.anchor;
            hl_text_delete_range(buf, &A.cursor, from, to);
            A.anchor = -1;
        }
        /* strip control chars/newlines from committed text */
        char clean[256]; size_t o = 0;
        for (const char *p = ev->text; *p && o + 1 < sizeof clean; p++)
            if ((unsigned char)*p >= 0x20) clean[o++] = *p;
        clean[o] = 0;
        if (clean[0]) { hl_text_insert(buf, cap, &A.cursor, clean); A.dirty = 1; }
        return true;
    }
    if (ev->kind != CUI_INPUT_KEY || !ev->down) return false;
    int shift = (ev->mods & CUI_MOD_SHIFT) != 0;
    int ctrl = (ev->mods & (CUI_MOD_CTRL | CUI_MOD_SUPER)) != 0;
    switch (ev->key) {
    case CUI_KEY_TAB:
        field_focus_index(fi + (shift ? -1 : 1) < 0 ? A.nfields - 1 :
                          fi + (shift ? -1 : 1) >= A.nfields ? 0 :
                          fi + (shift ? -1 : 1));
        return true;
    case CUI_KEY_ESCAPE:
        A.focus_id[0] = 0; A.anchor = -1;
        A.search_open = 0; A.show_notifications = 0; A.profile_menu_req = 2;
        A.picker_kind = 0;
        return true;
    case CUI_KEY_ENTER:
        A.enter_pressed = 1;
        A.focus_id[0] = 0; A.anchor = -1;
        return true;
    case CUI_KEY_BACKSPACE:
        if (A.anchor >= 0 && (size_t)A.anchor != A.cursor) {
            size_t from = (size_t)A.anchor < A.cursor ? (size_t)A.anchor : A.cursor;
            size_t to = (size_t)A.anchor < A.cursor ? A.cursor : (size_t)A.anchor;
            hl_text_delete_range(buf, &A.cursor, from, to);
            A.anchor = -1;
        } else { hl_text_backspace(buf, &A.cursor); A.dirty = 1; }
        return true;
    case CUI_KEY_DELETE:
        if (A.anchor >= 0 && (size_t)A.anchor != A.cursor) {
            size_t from = (size_t)A.anchor < A.cursor ? (size_t)A.anchor : A.cursor;
            size_t to = (size_t)A.anchor < A.cursor ? A.cursor : (size_t)A.anchor;
            hl_text_delete_range(buf, &A.cursor, from, to);
            A.anchor = -1;
        } else { hl_text_delete(buf, &A.cursor); A.dirty = 1; }
        return true;
    case CUI_KEY_LEFT:
    case CUI_KEY_RIGHT: {
        int forward = rtl ? ev->key == CUI_KEY_LEFT : ev->key == CUI_KEY_RIGHT;
        if (shift && A.anchor < 0) A.anchor = (long)A.cursor;
        if (!shift) A.anchor = -1;
        A.cursor = forward ? hl_utf8_next_cluster(buf, A.cursor)
                           : hl_utf8_prev_cluster(buf, A.cursor);
        return true;
    }
    case CUI_KEY_HOME:
        if (shift && A.anchor < 0) A.anchor = (long)A.cursor;
        if (!shift) A.anchor = -1;
        A.cursor = 0;
        return true;
    case CUI_KEY_END:
        if (shift && A.anchor < 0) A.anchor = (long)A.cursor;
        if (!shift) A.anchor = -1;
        A.cursor = strlen(buf);
        return true;
    case CUI_KEY_A:
        if (!ctrl) return false;
        A.anchor = 0; A.cursor = strlen(buf);
        return true;
    case CUI_KEY_C:
    case CUI_KEY_X: {
        if (!ctrl) return false;
        size_t from = 0, to = strlen(buf);
        if (A.anchor >= 0 && (size_t)A.anchor != A.cursor) {
            from = (size_t)A.anchor < A.cursor ? (size_t)A.anchor : A.cursor;
            to = (size_t)A.anchor < A.cursor ? A.cursor : (size_t)A.anchor;
        }
        char sel[512];
        size_t n = to - from < sizeof sel - 1 ? to - from : sizeof sel - 1;
        memcpy(sel, buf + from, n); sel[n] = 0;
        cui_set_clipboard_text(ui, sel);
        if (ev->key == CUI_KEY_X) {
            hl_text_delete_range(buf, &A.cursor, from, to);
            A.anchor = -1;
        }
        return true;
    }
    case CUI_KEY_V: {
        if (!ctrl) return false;
        const char *clip = cui_get_clipboard_text(ui);
        if (clip && clip[0]) {
            char clean[512]; size_t o = 0;
            for (const char *p = clip; *p && o + 1 < sizeof clean; p++)
                if ((unsigned char)*p >= 0x20) clean[o++] = *p;
            clean[o] = 0;
            if (A.anchor >= 0 && (size_t)A.anchor != A.cursor) {
                size_t from = (size_t)A.anchor < A.cursor ? (size_t)A.anchor : A.cursor;
                size_t to = (size_t)A.anchor < A.cursor ? A.cursor : (size_t)A.anchor;
                hl_text_delete_range(buf, &A.cursor, from, to);
                A.anchor = -1;
            }
            hl_text_insert(buf, cap, &A.cursor, clean);
        }
        return true;
    }
    default:
        return false;
    }
}

static int sidebar_collapsed_effective(cui_ctx *ui) {
    /* Compact = icons-only rail; small = drawer (no rail at all).
     * The user's collapsed preference applies at medium/wide. */
    return hl_nav_mode(resp_bp(ui), P_.sidebar_collapsed) != HL_NAV_EXPANDED;
}
static float sidebar_width_px(cui_ctx *ui) {
    float vw = cui_viewport_size(ui).x;
    HlBreakpoint bp = resp_bp(ui);
    if (bp == HL_BP_SMALL) return 0; /* drawer overlays instead */
    if (sidebar_collapsed_effective(ui)) {
        float width = zpx_min(72, 56);
        return width > 110 ? 110 : width;
    }
    float pref = (float)P_.sidebar_width;
    if (bp == HL_BP_MEDIUM && pref > 200) pref = 200;
    float width = zpx(pref);
    if (vw > 0 && width > vw * 0.30f) width = vw * 0.30f;
    return width;
}
static void sidebar_content(cui_ctx *ui, int collapsed, int in_drawer) {
        cui_row(ui, .width = CUI_FILL, .align = CUI_ALIGN_CENTER, .gap = 10,
                .direction = CUI_DIRECTION_RTL) {
            if (collapsed) {
                logo_canvas(ui, "logo-mark", 40, 40, 0);
            } else {
                /* Approved full logo (mark + Helium wordmark). */
                float lw = zpx(148);
                if (lw > 190) lw = 190;
                logo_canvas(ui, "logo-full", lw, lw * 166.0f / 640.0f +
                            (A.dark ? 10 : 0), 1);
                cui_spacer(ui);
            }
            if (!in_drawer && cui_icon_button(ui,
                                collapsed ? CUI_ICON_CHEVRON_LEFT : CUI_ICON_CHEVRON_RIGHT,
                                .variant = CUI_BUTTON_GHOST, .size = CUI_SIZE_SM,
                                .tooltip = collapsed ? "باز کردن نوار کناری" : "جمع کردن نوار کناری")) {
                if (bp_stacked(ui)) A.nav_open = 1; /* drawer with labels */
                else {
                    A.prefs.sidebar_collapsed = !A.prefs.sidebar_collapsed;
                    A.prefs_draft.sidebar_collapsed = A.prefs.sidebar_collapsed;
                    prefs_save();
                }
            }
        }
        if (!collapsed) {
            cui_gap(ui, 8);
            cui_box(ui, .dir = CUI_ROW, .width = CUI_FILL, .pad = 12, .gap = 10,
                    .bg = A.dark ? CUI_RGB(0x1b2f27) : CUI_RGB(0xf3f4f6),
                    .border = 1, .border_color = C_BORDER, .radius = 10,
                    .align = CUI_ALIGN_CENTER, .direction = CUI_DIRECTION_RTL) {
                char name[128] = "";
                hl_get_setting(A.db, "business_name", name, sizeof name);
                char initial[8] = "؟";
                if (name[0]) {
                    size_t adv;
                    hl_utf8_decode(name, strlen(name), 0, &adv);
                    snprintf(initial, sizeof initial, "%.*s", (int)(adv ? adv : 1), name);
                }
                cui_box(ui, .width = CUI_PX(34), .height = CUI_PX(34), .bg = C_SOFT,
                        .radius = 8, .align = CUI_ALIGN_CENTER, .justify = CUI_JUSTIFY_CENTER) {
                    cui_text(ui, initial, .size = 16, .color = C_ACCENT, .font = CUI_FONT_MEDIUM,
                             .align = CUI_TEXT_CENTER, .direction = CUI_DIRECTION_RTL);
                }
                cui_column(ui, .gap = 0) {
                    text_r(ui, name[0] ? name : "کسب‌وکار جدید", 14, C_TEXT, 1);
                    char fy[64] = "", line[128];
                    hl_get_setting(A.db, "fiscal_year", fy, sizeof fy);
                    snprintf(line, sizeof line, "سال مالی %s", fy[0] ? fy : "—");
                    text_r(ui, line, 11, C_MUTED, 0);
                }
            }
        }
        cui_gap(ui, 8);
        static const struct { const char *group; const char *ids[10]; } GROUPS[] = {
            {"فضای کاری", {"dashboard","contacts","sales","purchases","returns",NULL}},
            {"کالا و انبار", {"products","inventory","warehouses","stock-ledger","stock-adjust","stock-count","stock-transfer",NULL}},
            {"مالی", {"payments","cash","expenses","cheques","accounts","journal","reports",NULL}},
            {"مدیریت", {"settings","networking","license","appearance","fiscal","backup","audit","users",NULL}},
        };
        cui_scroll(ui, .id = "nav-scroll", .width = CUI_FILL, .height = CUI_FILL, .gap = 2) {
            for (size_t g = 0; g < sizeof GROUPS / sizeof GROUPS[0]; g++) {
                cui_gap(ui, 8);
                if (!collapsed) text_r(ui, GROUPS[g].group, 11, C_MUTED, 0);
                for (int i = 0; GROUPS[g].ids[i]; i++) {
                    const HlRoute *r = route_by_id(GROUPS[g].ids[i]);
                    char id[64]; snprintf(id, sizeof id, "nav-%s", r->id);
                    if (nav_item(ui, id, r->title, icon_for(r->icon),
                                 strcmp(ROUTES[A.route].id, r->id) == 0)) {
                        A.nav_open = 0;
                        char act[80];
                        snprintf(act, sizeof act, "shell.nav-%s", r->id);
                        dispatch_action(act, HL_ENT_ROUTE, 0, ROUTES[A.route].id);
                    }
                }
            }
        }
        cui_separator(ui);
        if (!collapsed) {
            char line[320];
            if (net_is_remote()) {
                hl_net_client_info ci;
                if (hl_net_client_info_get(A.db, &ci) == HL_OK)
                    snprintf(line, sizeof line, "● متصل به میزبان %s:%d · %s",
                             ci.host, ci.port, role_fa(ci.role));
                else
                    snprintf(line, sizeof line, "● متصل به میزبان");
            } else if (A.net.server) {
                hl_net_client_entry one;
                int total = 0;
                hl_net_server_clients(A.net.server, &one, 1, &total);
                char total_fa[32];
                hl_format_money(total_fa, sizeof total_fa, total);
                snprintf(line, sizeof line,
                         "● میزبان شبکه فعال · %s حسابدار متصل", total_fa);
            } else {
                snprintf(line, sizeof line, "● آفلاین");
            }
            text_r(ui, line, 11, C_MUTED, 0);
        }
}
static void sidebar(cui_ctx *ui) {
    if (bp_small(ui)) return; /* navigation lives in the drawer */
    int collapsed = sidebar_collapsed_effective(ui);
    cui_box(ui, .dir = CUI_COLUMN, .width = CUI_PX(sidebar_width_px(ui)),
            .height = CUI_FILL, .pad = collapsed ? 10 : 16, .gap = 4,
            .bg = C_SURFACE, .border = 1, .border_color = C_BORDER,
            .direction = CUI_DIRECTION_RTL) {
        sidebar_content(ui, collapsed, 0);
    }
}
/* Small/compact navigation drawer: overlay sheet from the right
 * (RTL start side), all routes reachable with labels. */
static void nav_drawer(cui_ctx *ui) {
    if (!bp_stacked(ui)) { A.nav_open = 0; return; }
    bool open = A.nav_open != 0;
    float vw = cui_viewport_size(ui).x;
    float size = vw > 0 && vw - 48 < 300 ? vw - 48 : 300;
    if (size < 240) size = 240;
    cui_sheet(ui, "ناوبری", &open, .side = CUI_SIDE_RIGHT, .size = size) {
        cui_box(ui, .dir = CUI_COLUMN, .width = CUI_FILL, .height = CUI_FILL,
                .pad = 16, .gap = 4, .direction = CUI_DIRECTION_RTL) {
            sidebar_content(ui, 0, 1);
        }
    }
    A.nav_open = open ? 1 : 0;
}

static void open_search_result(int kind, int64_t id) {
    A.search_open = 0; A.search[0] = 0;
    if (kind == HL_SEARCH_CONTACT) { A.sel_contact_id = id; go("contact"); }
    else if (kind == HL_SEARCH_PRODUCT) dispatch_action("products.detail", HL_ENT_PRODUCT, id, "shell");
    else if (kind == HL_SEARCH_DOCUMENT) { A.sel_document_id = id; go("invoice-view"); }
}
static void header_icons(cui_ctx *ui) {
    if (!bp_stacked(ui) &&
        cui_button(ui, "عملیات سریع", .variant = CUI_BUTTON_PRIMARY,
                   .icon = CUI_ICON_PLUS, .tooltip = "فاکتور فروش جدید"))
        dispatch_action("dashboard.new-sale", HL_ENT_NONE, 0, "shell");
    if (cui_icon_button(ui, CUI_ICON_CIRCLE_HELP, .variant = CUI_BUTTON_OUTLINE,
                        .size = compact_layout(ui) ? CUI_SIZE_SM : CUI_SIZE_MD,
                        .tooltip = "راهنما و میانبرها"))
        cui_popover_toggle(ui, "help-menu");
    cui_popover(ui, "help-menu", .placement = CUI_PLACE_BOTTOM_START,
                .width = 300, .pad = 14, .gap = 8) {
        cui_box(ui, .dir = CUI_COLUMN, .width = CUI_FILL, .gap = 8,
                .direction = CUI_DIRECTION_RTL) {
            text_r(ui, "راهنما و میانبرها", 15, C_TEXT, 1);
            text_r(ui, "Ctrl+K — جست‌وجوی سراسری", 13, C_TEXT, 0);
            text_r(ui, "Ctrl+N — مورد جدید در بخش جاری", 13, C_TEXT, 0);
            text_r(ui, "Ctrl+S — ذخیره پیش‌نویس", 13, C_TEXT, 0);
            text_r(ui, "Ctrl+P — چاپ / پیش‌نمایش", 13, C_TEXT, 0);
            text_r(ui, "Ctrl+Plus / Ctrl+Minus / Ctrl+0 — بزرگ‌نمایی", 13, C_TEXT, 0);
            text_r(ui, "داده‌ها روی همین دستگاه یا میزبان شبکه ذخیره می‌شوند.", 12, C_MUTED, 0);
        }
    }
    if (bp_stacked(ui) &&
        cui_icon_button(ui, CUI_ICON_MENU, .variant = CUI_BUTTON_OUTLINE,
                        .size = CUI_SIZE_SM, .tooltip = "ناوبری"))
        A.nav_open = 1;
    if (cui_icon_button(ui, CUI_ICON_CIRCLE_USER, .variant = CUI_BUTTON_OUTLINE, .size = compact_layout(ui) ? CUI_SIZE_SM : CUI_SIZE_MD,
                        .tooltip = "منوی کاربر"))
        cui_popover_toggle(ui, "profile-menu");
    /* Anchored popup under the profile icon (overlay; page content is
     * not pushed). CUI closes it on outside press / Esc / item pick. */
    if (A.profile_menu_req == 1) cui_popover_toggle(ui, "profile-menu");
    else if (A.profile_menu_req == 2) cui_popover_close(ui, "profile-menu");
    A.profile_menu_req = 0;
    {
        float vw = cui_viewport_size(ui).x;
        float pw = zpx(280);
        if (vw > 0 && pw > vw - 24) pw = vw - 24;
        if (pw < 220) pw = 220;
        cui_popover(ui, "profile-menu", .placement = CUI_PLACE_BOTTOM_START,
                    .width = pw, .pad = 8, .gap = 8) {
            char owner[128] = "", role[32] = "", biz[128] = "";
            current_username(owner, sizeof owner);
            if (owner[0]) hl_user_role(A.db, owner, role, sizeof role);
            hl_get_setting(A.db, "business_name", biz, sizeof biz);
            const char *role_label = role_fa(role);
            cui_box(ui, .dir = CUI_COLUMN, .width = CUI_FILL, .gap = 2,
                    .direction = CUI_DIRECTION_RTL) {
                cui_box(ui, .dir = CUI_ROW, .width = CUI_FILL, .pad_x = 10,
                        .pad_y = 8, .gap = 10, .align = CUI_ALIGN_CENTER,
                        .direction = CUI_DIRECTION_RTL) {
                    cui_icon(ui, CUI_ICON_CIRCLE_USER, 34, C_ACCENT);
                    cui_box(ui, .dir = CUI_COLUMN, .width = CUI_FILL, .gap = 2,
                            .direction = CUI_DIRECTION_RTL) {
                        text_r(ui, owner[0] ? owner : "کاربر", 14, C_TEXT, 1);
                        char sub[280];
                        if (biz[0])
                            snprintf(sub, sizeof sub, "%s · %s", role_label, biz);
                        else
                            snprintf(sub, sizeof sub, "%s", role_label);
                        text_r(ui, sub, 12, C_MUTED, 0);
                    }
                }
                cui_menu_separator(ui);
                if (cui_menu_item(ui, "پروفایل من", .icon = CUI_ICON_CIRCLE_USER))
                    dispatch_action("shell.profile", HL_ENT_USER, 0, "shell");
                if (cui_menu_item(ui, "ظاهر برنامه", .icon = CUI_ICON_PALETTE))
                    go("appearance");
                if (cui_menu_item(ui, "تنظیمات", .icon = CUI_ICON_SETTINGS))
                    go("settings");
                if (cui_menu_item(ui, "شبکه", .icon = CUI_ICON_WIFI))
                    go("networking");
                if (cui_menu_item(ui, "مجوز و اشتراک", .icon = CUI_ICON_SHIELD))
                    go("license");
                if (cui_menu_item(ui, "کاربران و دسترسی", .icon = CUI_ICON_USERS))
                    go("users");
                if (cui_menu_item(ui, "امنیت و ورود", .icon = CUI_ICON_SHIELD))
                    dispatch_action("dashboard.security", HL_ENT_NONE, 0, "dashboard");
                cui_menu_separator(ui);
                if (cui_menu_item(ui, "قفل نشست", .icon = CUI_ICON_LOCK))
                    lock_session_ui();
                if (cui_menu_item(ui, "خروج", .icon = CUI_ICON_LOG_OUT, .danger = true))
                    logout_session_ui();
            }
        }
    }
    if (!A.lic.notes_loaded && A.db) lic_reload();
    {
        hl_notification notes[24]; int nnotes = 0;
        if (A.db) hl_notifications(A.db, notes, 24, &nnotes);
        int lic_remind = A.db && A.authenticated &&
            (!A.lic.status.can_write || A.lic.status.days_left < 4 ||
             A.lic.status.state == HL_LIC_PROVISIONAL);
        int total_unread = A.lic.unread + (lic_remind ? 1 : 0);
        char bell_tip[96], bell_label[32];
        snprintf(bell_tip, sizeof bell_tip, "مرکز اعلان‌ها (%d خوانده‌نشده)",
                 total_unread);
        if (total_unread > 0) {
            char num[24];
            hl_format_money(num, sizeof num, total_unread);
            snprintf(bell_label, sizeof bell_label, "%s", num);
            if (cui_button(ui, bell_label, .variant = CUI_BUTTON_OUTLINE,
                           .size = compact_layout(ui) ? CUI_SIZE_SM : CUI_SIZE_MD,
                           .icon = CUI_ICON_BELL, .tooltip = bell_tip))
                cui_popover_toggle(ui, "notification-center");
        } else if (cui_icon_button(ui, CUI_ICON_BELL,
                        .variant = CUI_BUTTON_OUTLINE,
                        .size = compact_layout(ui) ? CUI_SIZE_SM : CUI_SIZE_MD,
                        .tooltip = bell_tip))
            cui_popover_toggle(ui, "notification-center");
        if (A.lic.notif_req == 1) cui_popover_toggle(ui, "notification-center");
        A.lic.notif_req = 0;
        float vw2 = cui_viewport_size(ui).x;
        float pw2 = zpx(380);
        if (vw2 > 0 && pw2 > vw2 - 24) pw2 = vw2 - 24;
        if (pw2 < 260) pw2 = 260;
        cui_popover(ui, "notification-center",
                    .placement = CUI_PLACE_BOTTOM_START,
                    .width = pw2, .pad = 12, .gap = 8) {
            cui_box(ui, .dir = CUI_COLUMN, .width = CUI_FILL, .gap = 8,
                    .direction = CUI_DIRECTION_RTL) {
                cui_row(ui, .width = CUI_FILL, .gap = 8, .wrap = true,
                        .align = CUI_ALIGN_CENTER,
                        .direction = CUI_DIRECTION_RTL) {
                    text_r(ui, "مرکز اعلان‌ها", 15, C_TEXT, 1);
                    cui_spacer(ui);
                    cui_push_id(ui, "notif-refresh");
                    if (cui_button(ui, "بازخوانی", .variant = CUI_BUTTON_GHOST,
                                   .size = CUI_SIZE_SM)) {
                        if (A.db && !net_is_remote())
                            hl_license_refresh(A.db);
                        lic_reload();
                    }
                    cui_pop_id(ui);
                    cui_push_id(ui, "notif-read-all");
                    if (cui_button(ui, "خواندن همه",
                                   .variant = CUI_BUTTON_GHOST,
                                   .size = CUI_SIZE_SM)) {
                        if (A.db && !net_is_remote())
                            hl_license_notifications_mark_all_read(A.db);
                        lic_reload();
                    }
                    cui_pop_id(ui);
                }
                if (lic_remind) {
                    char msg[420], days[24];
                    hl_format_money(days, sizeof days,
                                    A.lic.status.days_left);
                    if (!A.lic.status.can_write)
                        snprintf(msg, sizeof msg,
                            "مجوز: دوره آزمایشی/اشتراک تمام شده و برنامه فقط‌خواندنی است؛ هلیوم را بخرید و کد مجوز را فعال کنید.");
                    else if (A.lic.status.state == HL_LIC_PROVISIONAL)
                        snprintf(msg, sizeof msg,
                            "مجوز: مهلت موقت ۷۲ ساعته فعال است (%s روز مانده)؛ برای ثبت دوره آزمایشی ۱۴ روزه به سرور مجوز وصل شوید.", days);
                    else
                        snprintf(msg, sizeof msg,
                            "مجوز: فقط %s روز تا پایان دوره آزمایشی/اشتراک مانده است؛ برای ادامه هلیوم را بخرید.", days);
                    cui_box(ui, .dir = CUI_COLUMN, .width = CUI_FILL,
                            .pad = 10, .gap = 6, .bg = C_SOFT, .radius = 8,
                            .direction = CUI_DIRECTION_RTL) {
                        text_r(ui, msg, 12, C_TEXT, 0);
                        cui_push_id(ui, "notif-license");
                        if (cui_button(ui, "مجوز و اشتراک",
                                       .variant = CUI_BUTTON_PRIMARY,
                                       .size = CUI_SIZE_SM))
                            go("license");
                        cui_pop_id(ui);
                    }
                }
                for (int i = 0; i < A.lic.nnotes; i++) {
                    hl_server_notification *n = &A.lic.notes[i];
                    cui_box(ui, .dir = CUI_COLUMN, .width = CUI_FILL,
                            .pad = 10, .gap = 4,
                            .bg = n->read ? C_SURFACE : C_SOFT,
                            .border = 1, .border_color = C_BORDER,
                            .radius = 8, .direction = CUI_DIRECTION_RTL) {
                        text_r(ui, n->title[0] ? n->title : "پیام هلیوم",
                               13, C_TEXT, 1);
                        if (n->body[0]) text_r(ui, n->body, 12, C_MUTED, 0);
                        if (n->url[0]) text_r(ui, n->url, 11, C_ACCENT, 0);
                        if (!n->read && !net_is_remote()) {
                            char scope[128];
                            snprintf(scope, sizeof scope, "notif-read-%s",
                                     n->id);
                            cui_push_id(ui, scope);
                            if (cui_button(ui, "خواندم",
                                           .variant = CUI_BUTTON_GHOST,
                                           .size = CUI_SIZE_SM)) {
                                hl_license_notification_mark_read(A.db, n->id);
                                lic_reload();
                            }
                            cui_pop_id(ui);
                        }
                    }
                }
                if (nnotes) {
                    cui_separator(ui);
                    text_r(ui, "هشدارهای کسب‌وکار", 12, C_MUTED, 1);
                    for (int i = 0; i < nnotes; i++) {
                        char label[380];
                        snprintf(label, sizeof label, "%.150s — %.180s",
                                 notes[i].title, notes[i].detail);
                        cui_push_id_int(ui, 1000 + i);
                        if (cui_button(ui, label,
                                       .variant = CUI_BUTTON_GHOST,
                                       .full_width = true))
                            go(notes[i].route);
                        cui_pop_id(ui);
                    }
                }
                if (!lic_remind && !A.lic.nnotes && !nnotes)
                    text_r(ui, "اعلانی نیست.", 13, C_MUTED, 0);
            }
        }
    }
    if (cui_icon_button(ui, CUI_ICON_SHIELD, .variant = CUI_BUTTON_OUTLINE, .size = compact_layout(ui) ? CUI_SIZE_SM : CUI_SIZE_MD,
                        .tooltip = "پشتیبان‌گیری"))
        dispatch_action("shell.backup", HL_ENT_NONE, 0, "shell");
    if (cui_icon_button(ui, CUI_ICON_LOCK, .variant = CUI_BUTTON_OUTLINE, .size = compact_layout(ui) ? CUI_SIZE_SM : CUI_SIZE_MD,
                        .tooltip = "قفل نشست"))
        dispatch_action("shell.lock", HL_ENT_NONE, 0, "shell");
    if (cui_icon_button(ui, A.dark ? CUI_ICON_SUN : CUI_ICON_MOON,
                        .variant = CUI_BUTTON_OUTLINE, .size = compact_layout(ui) ? CUI_SIZE_SM : CUI_SIZE_MD, .tooltip = "تغییر تم")) {
        A.prefs.theme_mode = A.dark ? 0 : 1;
        A.dark = A.prefs.theme_mode == 1;
        A.prefs_draft.theme_mode = A.prefs.theme_mode;
        cui_set_theme(ui, A.dark ? CUI_THEME_DARK : CUI_THEME_LIGHT);
        prefs_save();
    }
}
static void header(cui_ctx *ui) {
    HlBreakpoint bp = resp_bp(ui);
    if (bp == HL_BP_SMALL) {
        /* Stacked header: icon row, then full-width search. */
        cui_box(ui, .dir = CUI_COLUMN, .width = CUI_FILL,
                .pad_x = 12, .pad_y = 10, .gap = 8, .bg = C_SURFACE,
                .border = 1, .border_color = C_BORDER) {
            cui_row(ui, .width = CUI_FILL, .gap = 8, .wrap = true,
                    .align = CUI_ALIGN_CENTER) {
                header_icons(ui);
                cui_spacer(ui);
                text_r(ui, "هلیوم", 15, C_TEXT, 1);
            }
            rtl_input(ui, "global-search", A.search, sizeof A.search,
                      "جستجو در هلیوم…  ⌘K",
                      CUI_FILL, 40, 1, 0, 1);
        }
    } else {
        float hh = zpx(65);
        if (hh < 48) hh = 48;
        if (hh > 104) hh = 104;
        cui_box(ui, .dir = CUI_ROW, .width = CUI_FILL, .height = CUI_PX(hh),
                .pad_x = bp == HL_BP_WIDE ? 24 : 16, .gap = 10, .bg = C_SURFACE,
                .border = 1, .border_color = C_BORDER,
                .align = CUI_ALIGN_CENTER) {
            header_icons(ui);
            rtl_input(ui, "global-search", A.search, sizeof A.search,
                      bp == HL_BP_COMPACT ? "جست‌وجو…"
                                          : "جستجو در هلیوم…  ⌘K",
                      bp == HL_BP_COMPACT ? CUI_FILL : CUI_PX(300), 40, 1, 0, 1);
            if (bp == HL_BP_WIDE) {
                cui_spacer(ui);
                char crumb[256];
                snprintf(crumb, sizeof crumb, "فضای کاری  /  %s", ROUTES[A.route].title);
                text_r(ui, crumb, 13, C_MUTED, 0);
            }
        }
    }
    /* Global search results panel */
    if (A.search[0] && strcmp(A.focus_id, "global-search") == 0) A.search_open = 1;
    if (A.search_open && A.search[0]) {
        hl_search_result res[16]; int nres = 0;
        hl_search_global(A.db, A.search, res, 16, &nres);
        /* Command matches (routes) with normalized query. */
        char q[128]; hl_normalize_fa(A.search, q, sizeof q);
        int cmd_idx[8], ncmd = 0;
        for (int i = 0; i < ROUTE_COUNT && ncmd < 8; i++) {
            char title[128], idn[64];
            hl_normalize_fa(ROUTES[i].title, title, sizeof title);
            hl_normalize_fa(ROUTES[i].id, idn, sizeof idn);
            if (strstr(title, q) || strstr(idn, q)) cmd_idx[ncmd++] = i;
        }
        if (A.enter_pressed) {
            A.enter_pressed = 0;
            if (nres > 0) open_search_result(res[0].kind, res[0].id);
            else if (ncmd > 0) { A.search_open = 0; A.search[0] = 0; go(ROUTES[cmd_idx[0]].id); }
        } else {
            cui_box(ui, .dir = CUI_COLUMN, .width = CUI_FILL, .pad = 12, .gap = 4,
                    .bg = C_SURFACE, .border = 1, .border_color = C_BORDER,
                    .radius = P_.radius, .direction = CUI_DIRECTION_RTL) {
                text_r(ui, "نتایج جست‌وجو — Enter برای باز کردن، Esc برای بستن", 12, C_MUTED, 0);
                /* CUI widget identity is the label hash: identical labels
                 * collide and every copy fires. Scope each row by ID. */
                for (int i = 0; i < nres; i++) {
                    char label[360], scope[64];
                    snprintf(label, sizeof label, "%s — %s", res[i].title, res[i].sub);
                    snprintf(scope, sizeof scope, "search-%d-%lld", res[i].kind,
                             (long long)res[i].id);
                    cui_push_id(ui, scope);
                    if (cui_button(ui, label, .variant = CUI_BUTTON_GHOST, .full_width = true))
                        open_search_result(res[i].kind, res[i].id);
                    cui_pop_id(ui);
                }
                for (int i = 0; i < ncmd; i++) {
                    char label[200];
                    snprintf(label, sizeof label, "دستور: %s (%s)",
                             ROUTES[cmd_idx[i]].title, ROUTES[cmd_idx[i]].id);
                    cui_push_id(ui, ROUTES[cmd_idx[i]].id);
                    if (cui_button(ui, label, .variant = CUI_BUTTON_GHOST, .full_width = true)) {
                        A.search_open = 0; A.search[0] = 0; go(ROUTES[cmd_idx[i]].id);
                    }
                    cui_pop_id(ui);
                }
                if (!nres && !ncmd) text_r(ui, "نتیجه‌ای یافت نشد.", 13, C_MUTED, 0);
            }
        }
    }
}

/* --- dashboard (approved New Layouts v2) --- */
typedef struct { float v[14]; cui_color col; } SparkPaint;
static void spark_paint(cui_ctx *ui, cui_rect r, void *user) {
    SparkPaint *sp = user;
    float mx = 0.0001f, mn = 0;
    for (int i = 0; i < 14; i++) {
        if (sp->v[i] > mx) mx = sp->v[i];
        if (sp->v[i] < mn) mn = sp->v[i];
    }
    cui_vec2 pts[14];
    for (int i = 0; i < 14; i++) {
        /* RTL: oldest at right, today at left. */
        float x = r.x + r.w - (r.w * i / 13.0f);
        float t = (sp->v[i] - mn) / (mx - mn > 0.0001f ? mx - mn : 1.0f);
        pts[i] = (cui_vec2){x, r.y + r.h - 3 - t * (r.h - 8)};
    }
    cui_draw_polyline(ui, pts, 14, 2, sp->col, false);
    cui_draw_circle(ui, pts[13], 3, sp->col);
}
static void dash_chip(cui_ctx *ui, const char *label, cui_color bg, cui_color fg) {
    cui_box(ui, .pad_x = 10, .pad_y = 3, .bg = bg, .radius = 999) {
        cui_text(ui, label, .size = 11, .color = fg, .font = CUI_FONT_MEDIUM,
                 .nowrap = true, .direction = CUI_DIRECTION_RTL);
    }
}
static void metric_card(cui_ctx *ui, const char *id, const char *label,
                        hl_money value, hl_money yesterday,
                        const hl_money spark[14], const char *icon,
                        int invert_good) {
    cui_box(ui, .dir = CUI_COLUMN, .width = CUI_FILL, .pad = 16, .gap = 6,
            .bg = C_SURFACE, .border = 1, .border_color = C_BORDER,
            .radius = 16, .direction = CUI_DIRECTION_RTL) {
        cui_row(ui, .width = CUI_FILL, .align = CUI_ALIGN_CENTER,
                .direction = CUI_DIRECTION_RTL) {
            text_r(ui, label, 14, C_TEXT, 1);
            cui_spacer(ui);
            cui_box(ui, .width = CUI_PX(36), .height = CUI_PX(36),
                    .bg = invert_good ? (A.dark ? CUI_RGB(0x3b1d1d)
                                                : CUI_RGB(0xfee2e2))
                                      : C_SOFT,
                    .radius = 10, .align = CUI_ALIGN_CENTER,
                    .justify = CUI_JUSTIFY_CENTER) {
                cui_icon(ui, icon, 19,
                         invert_good ? C_DANGER : C_ACCENT);
            }
        }
        char buf[160], amt[128];
        hl_format_money(amt, sizeof amt, value);
        snprintf(buf, sizeof buf, "%s تومان", amt);
        cui_text(ui, buf, .size = 22, .color = C_TEXT,
                 .font = CUI_FONT_MEDIUM, .align = CUI_TEXT_RIGHT,
                 .nowrap = true, .direction = CUI_DIRECTION_RTL);
        cui_row(ui, .width = CUI_FILL, .align = CUI_ALIGN_CENTER, .gap = 8,
                .direction = CUI_DIRECTION_RTL) {
            if (yesterday == 0) {
                dash_chip(ui, "—", A.dark ? CUI_RGB(0x1b2f27)
                                          : CUI_RGB(0xf3f4f6), C_MUTED);
            } else {
                /* Percent change vs yesterday, integer tenths. */
                int64_t diff = value - yesterday;
                int64_t base = yesterday < 0 ? -yesterday : yesterday;
                int64_t tenths = base ? diff * 1000 / base : 0;
                int up = diff >= 0;
                int good = invert_good ? !up : up;
                char pct[64], num[32];
                hl_format_money(num, sizeof num,
                                (tenths < 0 ? -tenths : tenths) / 10);
                snprintf(pct, sizeof pct, "%s %s٪", up ? "↑" : "↓", num);
                dash_chip(ui, pct,
                          good ? C_SOFT
                               : (A.dark ? CUI_RGB(0x3b1d1d)
                                         : CUI_RGB(0xfee2e2)),
                          good ? C_ACCENT : C_DANGER);
            }
            text_r(ui, "نسبت به دیروز", 11, C_MUTED, 0);
            cui_spacer(ui);
            SparkPaint sp;
            memset(&sp, 0, sizeof sp);
            hl_money mx = 1;
            for (int i = 0; i < 14; i++)
                if (spark[i] > mx) mx = spark[i];
            for (int i = 0; i < 14; i++)
                sp.v[i] = (float)spark[i] / (float)mx;
            sp.col = invert_good ? C_DANGER : C_ACCENT;
            cui_canvas(ui, id, CUI_PX(84), CUI_PX(28), spark_paint,
                       &sp, sizeof sp);
        }
    }
}
typedef struct {
    float sales[7], profit[7];
    char labels[7][32];
    char ymax[32];
} PerfPaint;
static void perf_paint(cui_ctx *ui, cui_rect r, void *user) {
    PerfPaint *c = user;
    float base = r.y + r.h - 26, top = r.y + 10;
    float axis_w = 64;
    float plot_x = r.x + axis_w, plot_w = r.w - axis_w - 8;
    for (int g = 0; g <= 4; g++) {
        float y = base - (base - top) * g / 4.0f;
        cui_draw_line(ui, (cui_vec2){plot_x, y},
                      (cui_vec2){plot_x + plot_w, y}, 1, C_BORDER);
    }
    cui_text_metrics m = cui_measure_text(ui, CUI_FONT_BODY, 11, c->ymax, -1);
    cui_draw_text(ui, CUI_FONT_BODY, 11,
                  (cui_vec2){plot_x - m.width - 6, top - 6}, C_MUTED,
                  c->ymax, -1);
    cui_draw_text(ui, CUI_FONT_BODY, 11,
                  (cui_vec2){plot_x - 18, base - 6}, C_MUTED, "۰", -1);
    float slot = plot_w / 7.0f;
    cui_vec2 pts[7];
    for (int i = 0; i < 7; i++) {
        /* RTL: oldest month at right. */
        float cx = plot_x + plot_w - slot * (i + 0.5f);
        float hs = (base - top) * c->sales[i];
        float bw = slot * 0.42f;
        if (bw > 34) bw = 34;
        if (hs > 2)
            cui_draw_rect(ui, (cui_rect){cx - bw / 2, base - hs, bw, hs},
                          CUI_CORNERS(6),
                          A.dark ? CUI_RGB(0x1d5c3a) : CUI_RGB(0xbbf7d0));
        float py = base - (base - top) * c->profit[i];
        if (py > base) py = base;
        if (py < top) py = top;
        pts[i] = (cui_vec2){cx, py};
        m = cui_measure_text(ui, CUI_FONT_BODY, 11, c->labels[i], -1);
        cui_draw_text(ui, CUI_FONT_BODY, 11,
                      (cui_vec2){cx - m.width / 2, base + 7}, C_MUTED,
                      c->labels[i], -1);
    }
    cui_draw_polyline(ui, pts, 7, 2, C_DEEP, false);
    for (int i = 0; i < 7; i++) {
        cui_draw_circle(ui, pts[i], 4.5f, C_SURFACE);
        cui_draw_circle(ui, pts[i], 3, C_DEEP);
    }
}
typedef struct { float frac[6]; int n; } DonutPaint;
static const unsigned DASH_DONUT_COLORS[6] = {
    0x064e3b, 0x16a34a, 0x22c55e, 0x86efac, 0xf59e0b, 0x9ca3af};
static void donut_paint(cui_ctx *ui, cui_rect r, void *user) {
    DonutPaint *d = user;
    float cx = r.x + r.w / 2, cy = r.y + r.h / 2;
    float rad = (r.w < r.h ? r.w : r.h) / 2 - 16;
    if (rad < 30) rad = 30;
    cui_draw_arc(ui, (cui_vec2){cx, cy}, rad, 0, 6.2832f, 26,
                 A.dark ? CUI_RGB(0x1b2f27) : CUI_RGB(0xe5e7eb));
    float a0 = -1.5708f;
    for (int i = 0; i < d->n; i++) {
        float sweep = d->frac[i] * 6.2832f;
        if (sweep > 0.01f)
            cui_draw_arc(ui, (cui_vec2){cx, cy}, rad, a0, a0 + sweep, 26,
                         CUI_RGB(DASH_DONUT_COLORS[i % 6]));
        a0 += sweep;
    }
}
/* Quick-action tile: whole tile is the click target (canvas, like nav).
 * Rest mint, hover deeper mint + accent border, pressed deepest mint,
 * focus ring; pointer cursor. */
typedef struct { char label[64]; const char *icon;
                 int hovered, pressed, focused; } QaPaint;
static void qa_paint(cui_ctx *ui, cui_rect r, void *user) {
    QaPaint *q = user;
    float z = zoom_factor();
    cui_color bg = q->pressed ? C_PRESSED
                   : q->hovered ? cui_mix(C_SOFT, C_ACCENT, 0.20f)
                                : C_SOFT;
    cui_draw_rect_border(ui, r, CUI_CORNERS(12), bg,
                         q->focused ? C_ACCENT
                         : q->hovered ? cui_mix(C_BORDER, C_ACCENT, 0.55f)
                                      : CUI_RGBA(0x00000000),
                         q->focused ? 2 : 1);
    float icon = 24 * z;
    cui_draw_icon(ui, q->icon,
                  (cui_rect){r.x + (r.w - icon) / 2, r.y + 16 * z, icon, icon},
                  icon, C_DEEP);
    float fs = 14 * z;
    cui_text_metrics m = cui_measure_text(ui, CUI_FONT_MEDIUM, fs, q->label, -1);
    cui_push_clip(ui, r);
    cui_draw_text(ui, CUI_FONT_MEDIUM, fs,
                  (cui_vec2){r.x + (r.w - m.width) / 2,
                             r.y + 16 * z + icon + 8 * z},
                  C_TEXT, q->label, -1);
    cui_pop_clip(ui);
}
static int qa_tile(cui_ctx *ui, const char *id, const char *label,
                   const char *icon) {
    QaPaint qp; memset(&qp, 0, sizeof qp);
    snprintf(qp.label, sizeof qp.label, "%s", label);
    qp.icon = icon;
    qp.hovered = ui_hover_state(ui, id, &qp.pressed);
    qp.focused = cui_focus_visible(ui, cui_make_id(ui, id));
    const cui_canvas_opts opts = {.focusable = true};
    cui_canvas_result res = cui_canvas_ex(ui, id, CUI_FILL,
                                          CUI_PX(zpx_min(92, 72)), qa_paint,
                                          &qp, sizeof qp, &opts);
    if (res.hovered) cui_set_cursor(ui, CUI_CURSOR_HAND);
    return res.clicked;
}
static void dashboard(cui_ctx *ui) {
    hl_dashboard_home h;
    if (A.dash_range < 0 || A.dash_range > 3) A.dash_range = 0;
    hl_dashboard_home_data(A.db, A.dash_range, &h);
    hl_dashboard d;
    hl_dashboard_data(A.db, &d);
    int compact = compact_layout(ui);
    /* Title + range selector */
    cui_row(ui, .width = CUI_FILL, .wrap = true, .gap = 12,
            .align = CUI_ALIGN_CENTER, .direction = CUI_DIRECTION_RTL) {
        cui_column(ui, .gap = 2, .direction = CUI_DIRECTION_RTL) {
            text_r(ui, "داشبورد مالی", 24, C_TEXT, 1);
            text_r(ui, "نمای کلی از وضعیت مالی، فروش و موجودی کسب‌وکار شما در یک نگاه",
                   12, C_MUTED, 0);
        }
        cui_spacer(ui);
        char from_fa[64], to_fa[64], range[160];
        hl_fmt_date_fa(from_fa, sizeof from_fa, h.range_from);
        hl_fmt_date_fa(to_fa, sizeof to_fa, h.range_to);
        snprintf(range, sizeof range, "%s تا %s", from_fa, to_fa);
        text_r(ui, range, 12, C_MUTED, 0);
        static const char *ranges[] = {"ماه جاری", "۳۰ روز گذشته", "امروز",
                                       "سال جاری"};
        cui_segmented(ui, "dash-range", ranges, 4, &A.dash_range);
    }
    hl_money net_today = h.cash_in_today - h.cash_out_today;
    hl_money net_yest = h.cash_in_yesterday - h.cash_out_yesterday;
    hl_money spark_net[14];
    for (int i = 0; i < 14; i++) spark_net[i] = h.spark_in[i] - h.spark_out[i];
    cui_box(ui, .dir = CUI_GRID, .columns = 4, .min_column_width = zpx(250),
            .width = CUI_FILL, .gap = 16, .direction = CUI_DIRECTION_RTL) {
        metric_card(ui, "spark-sales", "فروش امروز", h.sales_today,
                    h.sales_yesterday, h.spark_sales,
                    CUI_ICON_SHOPPING_CART, 0);
        metric_card(ui, "spark-in", "ورودی وجه", h.cash_in_today,
                    h.cash_in_yesterday, h.spark_in, CUI_ICON_DOWNLOAD, 0);
        metric_card(ui, "spark-out", "خروجی وجه", h.cash_out_today,
                    h.cash_out_yesterday, h.spark_out, CUI_ICON_UPLOAD, 1);
        metric_card(ui, "spark-net", "جریان خالص", net_today, net_yest,
                    spark_net, CUI_ICON_WALLET, 0);
    }
    if (d.low_stock_count > 0 || d.overdue_count > 0) {
        cui_box(ui, .dir = CUI_ROW, .width = CUI_FILL, .wrap = true,
                .pad_x = 14, .pad_y = 10, .gap = 10, .bg = C_SOFT,
                .radius = 12, .align = CUI_ALIGN_CENTER,
                .direction = CUI_DIRECTION_RTL) {
            char buf[160], n[32];
            if (d.overdue_count > 0) {
                hl_format_money(n, sizeof n, d.overdue_count);
                snprintf(buf, sizeof buf, "مطالبات سررسید گذشته: %s", n);
                text_r(ui, buf, 13, C_DANGER, 1);
                if (cui_button(ui, "مشاهده بدهکاران",
                               .variant = CUI_BUTTON_OUTLINE,
                               .size = CUI_SIZE_SM))
                    dispatch_action("dashboard.overdue", HL_ENT_NONE, 0,
                                    "dashboard");
            }
            if (d.low_stock_count > 0) {
                hl_format_money(n, sizeof n, d.low_stock_count);
                snprintf(buf, sizeof buf, "کالاهای کم‌موجودی: %s", n);
                text_r(ui, buf, 13, C_WARN, 1);
                if (cui_button(ui, "بررسی موجودی کم",
                               .variant = CUI_BUTTON_OUTLINE,
                               .size = CUI_SIZE_SM))
                    dispatch_action("dashboard.low-stock", HL_ENT_NONE, 0,
                                    "dashboard");
            }
        }
    }
    /* Performance + expense donut */
    cui_box(ui, .dir = compact ? CUI_COLUMN : CUI_ROW, .width = CUI_FILL,
            .gap = 16, .direction = CUI_DIRECTION_RTL) {
        cui_box(ui, .dir = CUI_COLUMN,
                .width = compact ? CUI_FILL : CUI_GROW(2), .pad = 16,
                .gap = 8, .bg = C_SURFACE, .border = 1,
                .border_color = C_BORDER, .radius = 16,
                .direction = CUI_DIRECTION_RTL) {
            cui_row(ui, .width = CUI_FILL, .align = CUI_ALIGN_CENTER,
                    .direction = CUI_DIRECTION_RTL) {
                text_r(ui, "نمای کلی عملکرد", 16, C_TEXT, 1);
                cui_spacer(ui);
                dash_chip(ui, "ماهانه", A.dark ? CUI_RGB(0x1b2f27)
                                               : CUI_RGB(0xf3f4f6), C_MUTED);
                cui_gap(ui, 6);
                dash_chip(ui, "تومان", A.dark ? CUI_RGB(0x1b2f27)
                                              : CUI_RGB(0xf3f4f6), C_MUTED);
            }
            cui_row(ui, .width = CUI_FILL, .gap = 14,
                    .direction = CUI_DIRECTION_RTL) {
                text_r(ui, "● فروش", 11, C_ACCENT, 0);
                text_r(ui, "● سود خالص", 11, C_DEEP, 0);
            }
            hl_money mx = 1;
            for (int i = 0; i < 7; i++) {
                if (h.month_sales[i] > mx) mx = h.month_sales[i];
                if (h.month_profit[i] > mx) mx = h.month_profit[i];
            }
            PerfPaint pp;
            memset(&pp, 0, sizeof pp);
            for (int i = 0; i < 7; i++) {
                pp.sales[i] = h.month_sales[i] > 0
                    ? (float)h.month_sales[i] / (float)mx * 0.92f : 0;
                pp.profit[i] = (float)h.month_profit[i] / (float)mx * 0.92f;
                snprintf(pp.labels[i], sizeof pp.labels[i], "%s",
                         h.month_labels[i]);
            }
            hl_format_money(pp.ymax, sizeof pp.ymax, mx);
            cui_canvas(ui, "perf-chart", CUI_FILL,
                       CUI_PX(bp_small(ui) ? 190 : 240), perf_paint,
                       &pp, sizeof pp);
        }
        cui_box(ui, .dir = CUI_COLUMN,
                .width = compact ? CUI_FILL : CUI_GROW(1), .pad = 16,
                .gap = 10, .bg = C_SURFACE, .border = 1,
                .border_color = C_BORDER, .radius = 16,
                .direction = CUI_DIRECTION_RTL) {
            text_r(ui, "هزینه‌ها بر اساس دسته‌بندی", 16, C_TEXT, 1);
            if (h.expense_total <= 0 || h.expense_count == 0) {
                text_r(ui, "در این بازه هزینه‌ای ثبت نشده است.", 13,
                       C_MUTED, 0);
                DonutPaint dp;
                memset(&dp, 0, sizeof dp);
                cui_canvas(ui, "expense-donut", CUI_FILL, CUI_PX(170),
                           donut_paint, &dp, sizeof dp);
            } else {
                /* Top 5 + سایر */
                int shown = h.expense_count < 5 ? h.expense_count : 5;
                hl_money shown_sum = 0;
                for (int i = 0; i < shown; i++)
                    shown_sum += h.expense_amounts[i];
                hl_money other = h.expense_total - shown_sum;
                int slices = shown + (other > 0 ? 1 : 0);
                cui_row(ui, .width = CUI_FILL, .gap = 12,
                        .align = CUI_ALIGN_CENTER,
                        .direction = CUI_DIRECTION_RTL) {
                    cui_box(ui, .dir = CUI_COLUMN, .width = CUI_GROW(1),
                            .gap = 8, .direction = CUI_DIRECTION_RTL) {
                        for (int i = 0; i < slices; i++) {
                            const char *label = i < shown
                                ? h.expense_labels[i] : "سایر";
                            hl_money amt = i < shown
                                ? h.expense_amounts[i] : other;
                            int pct = h.expense_total
                                ? (int)(amt * 100 / h.expense_total) : 0;
                            char line[200], pct_fa[32];
                            hl_format_money(pct_fa, sizeof pct_fa, pct);
                            snprintf(line, sizeof line, "● %s  %s٪",
                                     label, pct_fa);
                            cui_text(ui, line, .size = 12,
                                     .color = CUI_RGB(DASH_DONUT_COLORS[i % 6]),
                                     .align = CUI_TEXT_RIGHT, .nowrap = true,
                                     .direction = CUI_DIRECTION_RTL);
                        }
                        char tot[224], amt[96];
                        hl_format_money(amt, sizeof amt, h.expense_total);
                        snprintf(tot, sizeof tot, "کل هزینه‌ها: %s تومان", amt);
                        text_r(ui, tot, 12, C_TEXT, 1);
                    }
                    DonutPaint dp;
                    memset(&dp, 0, sizeof dp);
                    dp.n = slices;
                    for (int i = 0; i < slices; i++) {
                        hl_money amt = i < shown ? h.expense_amounts[i]
                                                 : other;
                        dp.frac[i] = (float)amt / (float)h.expense_total;
                    }
                    cui_canvas(ui, "expense-donut", CUI_PX(170), CUI_PX(170),
                               donut_paint, &dp, sizeof dp);
                }
            }
        }
    }
    /* Quick actions + accounts */
    cui_box(ui, .dir = compact ? CUI_COLUMN : CUI_ROW, .width = CUI_FILL,
            .gap = 16, .direction = CUI_DIRECTION_RTL) {
        cui_box(ui, .dir = CUI_COLUMN,
                .width = compact ? CUI_FILL : CUI_GROW(2), .pad = 16,
                .gap = 12, .bg = C_SURFACE, .border = 1,
                .border_color = C_BORDER, .radius = 16,
                .direction = CUI_DIRECTION_RTL) {
            text_r(ui, "عملیات سریع", 16, C_TEXT, 1);
            cui_box(ui, .dir = CUI_GRID, .columns = 4,
                    .min_column_width = zpx(150), .width = CUI_FILL,
                    .gap = 12, .direction = CUI_DIRECTION_RTL) {
                static const struct { const char *label, *icon, *act; }
                QA[] = {
                    {"فاکتور فروش", CUI_ICON_FILE_TEXT, "dashboard.new-sale"},
                    {"ثبت خرید", CUI_ICON_SHOPPING_CART,
                     "dashboard.new-purchase"},
                    {"دریافت وجه", CUI_ICON_DOWNLOAD, "dashboard.receipt"},
                    {"افزودن کالا", CUI_ICON_BOX, "dashboard.new-product"},
                };
                for (int i = 0; i < 4; i++) {
                    char qa_id[32];
                    snprintf(qa_id, sizeof qa_id, "qa-tile-%d", i);
                    if (qa_tile(ui, qa_id, QA[i].label, QA[i].icon))
                        dispatch_action(QA[i].act, HL_ENT_NONE, 0,
                                        "dashboard");
                }
            }
        }
        cui_box(ui, .dir = CUI_COLUMN,
                .width = compact ? CUI_FILL : CUI_GROW(1), .pad = 16,
                .gap = 10, .bg = C_SURFACE, .border = 1,
                .border_color = C_BORDER, .radius = 16,
                .direction = CUI_DIRECTION_RTL) {
            cui_row(ui, .width = CUI_FILL, .align = CUI_ALIGN_CENTER,
                    .direction = CUI_DIRECTION_RTL) {
                text_r(ui, "نمای کلی حساب‌ها", 16, C_TEXT, 1);
                cui_spacer(ui);
                if (cui_button(ui, "مشاهده همه", .variant = CUI_BUTTON_GHOST,
                               .size = CUI_SIZE_SM))
                    go("cash");
            }
            if (h.account_count == 0)
                text_r(ui, "حساب نقدی/بانکی تعریف نشده است.", 13, C_MUTED, 0);
            for (int i = 0; i < h.account_count; i++) {
                cui_row(ui, .width = CUI_FILL, .align = CUI_ALIGN_CENTER,
                        .gap = 10, .direction = CUI_DIRECTION_RTL) {
                    cui_box(ui, .width = CUI_PX(34), .height = CUI_PX(34),
                            .bg = C_SOFT, .radius = 8,
                            .align = CUI_ALIGN_CENTER,
                            .justify = CUI_JUSTIFY_CENTER) {
                        cui_icon(ui, CUI_ICON_WALLET, 18, C_DEEP);
                    }
                    text_r(ui, h.account_names[i], 13, C_TEXT, 0);
                    cui_spacer(ui);
                    char amt[128], line[160];
                    hl_format_money(amt, sizeof amt, h.account_balances[i]);
                    snprintf(line, sizeof line, "%s تومان", amt);
                    text_r(ui, line, 13, C_TEXT, 1);
                }
                if (i + 1 < h.account_count) cui_separator(ui);
            }
        }
    }
    /* Latest transactions + recent activity */
    cui_box(ui, .dir = compact ? CUI_COLUMN : CUI_ROW, .width = CUI_FILL,
            .gap = 16, .direction = CUI_DIRECTION_RTL) {
        cui_box(ui, .dir = CUI_COLUMN,
                .width = compact ? CUI_FILL : CUI_GROW(2), .pad = 16,
                .gap = 8, .bg = C_SURFACE, .border = 1,
                .border_color = C_BORDER, .radius = 16,
                .direction = CUI_DIRECTION_RTL) {
            cui_row(ui, .width = CUI_FILL, .align = CUI_ALIGN_CENTER,
                    .direction = CUI_DIRECTION_RTL) {
                text_r(ui, "آخرین تراکنش‌ها", 16, C_TEXT, 1);
                cui_spacer(ui);
                if (cui_button(ui, "مشاهده همه", .variant = CUI_BUTTON_GHOST,
                               .size = CUI_SIZE_SM))
                    go("payments");
            }
            cui_row(ui, .width = CUI_FILL, .pad_x = 10, .pad_y = 8,
                    .bg = A.dark ? CUI_RGB(0x1b2f27) : CUI_RGB(0xf3f4f6),
                    .radius = 8, .direction = CUI_DIRECTION_RTL) {
                text_r(ui, "تاریخ", 11, C_MUTED, 1);
                cui_spacer(ui);
                text_r(ui, "شرح", 11, C_MUTED, 1);
                cui_spacer(ui);
                text_r(ui, "نوع", 11, C_MUTED, 1);
                cui_spacer(ui);
                text_r(ui, "مبلغ (تومان)", 11, C_MUTED, 1);
            }
            if (h.txn_count == 0)
                text_r(ui, "در این بازه تراکنشی ثبت نشده است.", 13,
                       C_MUTED, 0);
            for (int i = 0; i < h.txn_count; i++) {
                cui_push_id_int(ui, 800 + i);
                int txn_pressed = 0;
                cui_color txn_bg = CUI_RGBA(0x00000000);
                if (ui_hover_state(ui, "txn-row", &txn_pressed))
                    txn_bg = txn_pressed ? C_PRESSED : C_HOVER;
                cui_box(ui, .id = "txn-row", .dir = CUI_ROW,
                        .width = CUI_FILL, .align = CUI_ALIGN_CENTER,
                        .gap = 10, .pad_x = 8, .pad_y = 6, .bg = txn_bg,
                        .radius = 8,
                        .direction = CUI_DIRECTION_RTL) {
                    char date_fa[64];
                    hl_fmt_date_fa(date_fa, sizeof date_fa, h.txn_dates[i]);
                    text_r(ui, date_fa, 12, C_MUTED, 0);
                    if (cui_button(ui, h.txn_descs[i],
                                   .variant = CUI_BUTTON_GHOST,
                                   .size = CUI_SIZE_SM)) {
                        A.sel_document_id = h.txn_doc_ids[i];
                        go("invoice-view");
                    }
                    cui_spacer(ui);
                    dash_chip(ui, h.txn_dirs[i] > 0 ? "↓ ورودی" : "↑ خروجی",
                              h.txn_dirs[i] > 0
                                  ? C_SOFT
                                  : (A.dark ? CUI_RGB(0x3b1d1d)
                                            : CUI_RGB(0xfee2e2)),
                              h.txn_dirs[i] > 0 ? C_ACCENT : C_DANGER);
                    char amt[128];
                    hl_format_money(amt, sizeof amt, h.txn_amounts[i]);
                    text_r(ui, amt, 13, C_TEXT, 1);
                }
                cui_pop_id(ui);
                if (i + 1 < h.txn_count) cui_separator(ui);
            }
        }
        cui_box(ui, .dir = CUI_COLUMN,
                .width = compact ? CUI_FILL : CUI_GROW(1), .pad = 16,
                .gap = 10, .bg = C_SURFACE, .border = 1,
                .border_color = C_BORDER, .radius = 16,
                .direction = CUI_DIRECTION_RTL) {
            text_r(ui, "فعالیت‌های اخیر", 16, C_TEXT, 1);
            if (h.activity_count == 0)
                text_r(ui, "هنوز فعالیتی ثبت نشده است.", 13, C_MUTED, 0);
            for (int i = 0; i < h.activity_count; i++) {
                cui_push_id_int(ui, 900 + i);
                int act_pressed = 0;
                cui_color act_bg = CUI_RGBA(0x00000000);
                if (ui_hover_state(ui, "activity-row", &act_pressed))
                    act_bg = act_pressed ? C_PRESSED : C_HOVER;
                cui_box(ui, .id = "activity-row", .dir = CUI_ROW,
                        .width = CUI_FILL, .align = CUI_ALIGN_CENTER,
                        .gap = 10, .pad_x = 8, .pad_y = 4, .bg = act_bg,
                        .radius = 8,
                        .direction = CUI_DIRECTION_RTL) {
                    cui_box(ui, .width = CUI_PX(34), .height = CUI_PX(34),
                            .bg = C_SOFT, .radius = 8,
                            .align = CUI_ALIGN_CENTER,
                            .justify = CUI_JUSTIFY_CENTER) {
                        cui_icon(ui, CUI_ICON_FILE_TEXT, 18, C_DEEP);
                    }
                    cui_column(ui, .gap = 1, .direction = CUI_DIRECTION_RTL) {
                        if (cui_button(ui, h.activity_descs[i],
                                       .variant = CUI_BUTTON_GHOST,
                                       .size = CUI_SIZE_SM)) {
                            A.sel_document_id = h.activity_doc_ids[i];
                            go("invoice-view");
                        }
                        char ts_fa[64];
                        hl_fmt_jalali_timestamp_fa(ts_fa, sizeof ts_fa,
                                                   h.activity_times[i]);
                        text_r(ui, ts_fa, 11, C_MUTED, 0);
                    }
                }
                cui_pop_id(ui);
            }
        }
    }
}

/* --- generic DB table with toolbar, tags, pagination footer --- */
static int is_tag(const char *s) {
    static const char *tags[] = {"فعال","قطعی","تسویه","موجود","پیش‌نویس","کمبود",
        "ناموجود","سالم","در جریان","خدمت","غیرفعال","باطل","وصول شده",
        "پرداخت‌شده","پرداخت جزئی","پرداخت‌نشده","ابطال‌شده","مرجوعی",
        "دریافت","پرداخت","هزینه","درآمد",NULL};
    for (int i = 0; tags[i]; i++) if (!strcmp(s, tags[i])) return 1;
    return 0;
}
static void cell_text(cui_ctx *ui, const char *s, int header) {
    if (!header && is_tag(s)) {
        cui_color bg = C_SOFT, fg = C_ACCENT;
        if (!strcmp(s, "کمبود") || !strcmp(s, "پیش‌نویس") ||
            !strcmp(s, "پرداخت جزئی") || !strcmp(s, "در جریان")) {
            bg = cui_mix(C_SURFACE, C_WARN, A.dark ? 0.28f : 0.16f); fg = C_WARN;
        }
        if (!strcmp(s, "ناموجود") || !strcmp(s, "باطل") ||
            !strcmp(s, "پرداخت‌نشده") || !strcmp(s, "ابطال‌شده")) {
            bg = cui_mix(C_SURFACE, C_DANGER, A.dark ? 0.28f : 0.13f); fg = C_DANGER;
        }
        if (!strcmp(s, "غیرفعال") || !strcmp(s, "خدمت")) {
            bg = cui_mix(C_SURFACE, C_MUTED, A.dark ? 0.25f : 0.14f); fg = C_MUTED;
        }
        if (!strcmp(s, "دریافت") || !strcmp(s, "درآمد")) fg = C_SUCCESS;
        if (!strcmp(s, "پرداخت") || !strcmp(s, "هزینه")) {
            bg = cui_mix(C_SURFACE, C_INFO, A.dark ? 0.28f : 0.14f); fg = C_INFO;
        }
        cui_row(ui, .direction = CUI_DIRECTION_RTL) {
            cui_box(ui, .pad_x = 10, .pad_y = 3, .bg = bg, .radius = 999) {
                cui_text(ui, s, .size = 12, .color = fg, .font = CUI_FONT_MEDIUM,
                         .nowrap = true, .direction = CUI_DIRECTION_RTL);
            }
        }
        return;
    }
    cui_text(ui, s, .size = header ? 12 : P_.table_font_size,
             .color = header ? C_DEEP : C_TEXT,
             .font = header ? CUI_FONT_MEDIUM : CUI_FONT_BODY,
             .align = CUI_TEXT_RIGHT,
             .direction = CUI_DIRECTION_RTL);
}
static int cell_cmp(const char *a, const char *b) {
    hl_money ma = 0, mb = 0;
    int oka = hl_parse_money(a, &ma) == HL_OK;
    int okb = hl_parse_money(b, &mb) == HL_OK;
    int da = 0, db = 0;
    for (const char *p = a; *p; p++) if (*p >= '0' && *p <= '9') da = 1;
    for (const char *p = b; *p; p++) if (*p >= '0' && *p <= '9') db = 1;
    /* Persian-digit money: normalize then parse. */
    if (!da || !db) {
        char na[128], nb[128];
        hl_normalize_fa(a, na, sizeof na);
        hl_normalize_fa(b, nb, sizeof nb);
        oka = hl_parse_money(na, &ma) == HL_OK;
        okb = hl_parse_money(nb, &mb) == HL_OK;
        da = db = 1;
        for (const char *p = na; *p; p++) if (*p >= '0' && *p <= '9') da = 2;
        for (const char *p = nb; *p; p++) if (*p >= '0' && *p <= '9') db = 2;
        if (oka && okb && da == 2 && db == 2)
            return ma < mb ? -1 : ma > mb ? 1 : 0;
        return strcmp(na, nb);
    }
    if (oka && okb) return ma < mb ? -1 : ma > mb ? 1 : 0;
    return strcmp(a, b);
}
static void table_view(cui_ctx *ui, const HlRoute *route, int with_toolbar) {
    hl_table t;
    int table_rc = !strcmp(route->id, "stock-ledger")
        ? hl_stock_ledger_table(A.db, A.sel_product_id, &t)
        : !strcmp(route->kind, "report")
            ? hl_report_table(A.db, route->id, A.report_from_iso,
                              A.report_to_iso, &t)
            : hl_route_table(A.db, route->id, &t);
    if (table_rc != HL_OK) {
        text_r(ui, "داده‌ای برای نمایش نیست.", 13, C_MUTED, 0);
        return;
    }
    int cols = route->ncols > 0 ? route->ncols : t.cols;
    if (cols > t.cols) cols = t.cols;
    /* Domain-specific filters only; reports/audit/accounts get none
     * (contract §0: no meaningless generic status selector). */
    static const char *f_doc[] = {"همه وضعیت‌ها", "قطعی", "پیش‌نویس", "باطل"};
    static const char *f_contact[] = {"همه", "فعال", "غیرفعال", "مشتری", "تأمین‌کننده", "هر دو"};
    static const char *f_product[] = {"همه", "موجود", "کمبود", "ناموجود", "خدمت"};
    static const char *f_cheque[] = {"همه", "در جریان", "وصول شده", "دریافتی", "پرداختی"};
    static const char *f_cash[] = {"همه", "بانک", "نقد", "فعال", "غیرفعال"};
    static const char *f_pay[] = {"همه", "دریافت", "پرداخت"};
    static const char *f_exp[] = {"همه", "هزینه", "درآمد"};
    static const char *f_active[] = {"همه", "فعال", "غیرفعال"};
    const char **statuses = NULL; int nstatuses = 0;
    if (!strcmp(route->id,"sales")||!strcmp(route->id,"purchases")||!strcmp(route->id,"returns"))
        { statuses = f_doc; nstatuses = 4; }
    else if (!strcmp(route->id,"contacts")) { statuses = f_contact; nstatuses = 6; }
    else if (!strcmp(route->id,"products")) { statuses = f_product; nstatuses = 5; }
    else if (!strcmp(route->id,"cheques")) { statuses = f_cheque; nstatuses = 5; }
    else if (!strcmp(route->id,"cash")) { statuses = f_cash; nstatuses = 5; }
    else if (!strcmp(route->id,"payments")) { statuses = f_pay; nstatuses = 3; }
    else if (!strcmp(route->id,"expenses")) { statuses = f_exp; nstatuses = 3; }
    else if (!strcmp(route->id,"warehouses")||!strcmp(route->id,"users"))
        { statuses = f_active; nstatuses = 3; }
    if (A.status_idx >= nstatuses) A.status_idx = 0;
    /* Filter (normalized) + status, dynamic (no 512 cap). */
    int *filtered = malloc(sizeof(int) * (size_t)(t.rows > 0 ? t.rows : 1));
    int nf = 0;
    char fq[160]; hl_normalize_fa(A.filter, fq, sizeof fq);
    for (int r = 0; r < t.rows; r++) {
        int match = 1;
        if (with_toolbar && fq[0]) {
            match = 0;
            for (int c = 0; c < cols; c++) {
                char cell[256];
                hl_normalize_fa(t.cells[r * t.cols + c], cell, sizeof cell);
                if (strstr(cell, fq)) match = 1;
            }
        }
        if (match && with_toolbar && statuses && A.status_idx > 0) {
            match = 0;
            for (int c = 0; c < cols; c++)
                if (!strcmp(t.cells[r * t.cols + c], statuses[A.status_idx]))
                    match = 1;
        }
        if (match) filtered[nf++] = r;
    }
    if (with_toolbar && A.sort_col >= 0 && A.sort_col < cols) {
        for (int i = 1; i < nf; i++) {
            int v = filtered[i], j = i - 1;
            while (j >= 0) {
                int cmp = cell_cmp(t.cells[filtered[j] * t.cols + A.sort_col],
                                   t.cells[v * t.cols + A.sort_col]);
                if (A.sort_desc) cmp = -cmp;
                if (cmp <= 0) break;
                filtered[j + 1] = filtered[j]; j--;
            }
            filtered[j + 1] = v;
        }
    }
    if (with_toolbar && !strcmp(route->kind, "report"))
        report_range_controls(ui, "report-page", route);
    if (with_toolbar) {
        cui_box(ui, .dir = bp_small(ui) ? CUI_COLUMN : CUI_ROW, .wrap = true,
                .width = CUI_FILL, .gap = 12,
                .align = bp_small(ui) ? CUI_ALIGN_STRETCH : CUI_ALIGN_CENTER,
                .direction = CUI_DIRECTION_RTL) {
            rtl_input(ui, "table-filter", A.filter, sizeof A.filter,
                      "جست‌وجو در فهرست…",
                      bp_small(ui) ? CUI_FILL : CUI_PX(280), 40, 1, 0, 1);
            if (!bp_stacked(ui)) cui_spacer(ui);
            if (bp_small(ui))
                cui_box_begin(ui, &(cui_box){._ = 0, .dir = CUI_ROW,
                    .wrap = true, .width = CUI_FILL, .gap = 10,
                    .align = CUI_ALIGN_CENTER, .direction = CUI_DIRECTION_RTL});
            if (statuses) {
                float sel_w = zpx_min(170, 150);
                float vw2 = cui_viewport_size(ui).x;
                if (vw2 > 0 && sel_w > vw2 * 0.45f) sel_w = vw2 * 0.45f;
                cui_select(ui, "table-status", statuses, nstatuses, &A.status_idx,
                           .width = CUI_PX(sel_w));
            }
            if (!strcmp(route->id, "cash") &&
                cui_button(ui, "انتقال وجه", .variant = CUI_BUTTON_OUTLINE))
                dispatch_action("cash.transfer", HL_ENT_NONE, 0, "cash");
            if (!strcmp(route->id, "users")) {
                char role[32] = ""; current_role(role, sizeof role);
                if (!strcmp(role, "owner") &&
                    cui_button(ui, "بدون مسئول", .variant = CUI_BUTTON_OUTLINE))
                    dispatch_action("users.detail", HL_ENT_USER, 0, "users");
            }
            if (!strcmp(route->id, "stock-ledger") && A.sel_product_id &&
                cui_button(ui, "همه کالاها", .variant = CUI_BUTTON_OUTLINE))
                A.sel_product_id = 0;
            if (cui_button(ui, "پاک کردن فیلتر", .variant = CUI_BUTTON_GHOST)) {
                A.filter[0] = 0; A.status_idx = 0; A.page = 0;
            }
            if (cui_button(ui, "خروجی CSV (فیلترشده)", .variant = CUI_BUTTON_OUTLINE,
                           .icon = CUI_ICON_DOWNLOAD)) {
                char path[256];
                snprintf(path, sizeof path, "helium-%s.csv", route->id);
                hl_table out = {.cols = cols, .rows = nf,
                    .cells = malloc(sizeof(char *) * (size_t)(nf > 0 ? nf : 1) * (size_t)cols)};
                for (int i = 0; i < nf; i++)
                    for (int c = 0; c < cols; c++)
                        out.cells[i * cols + c] = t.cells[filtered[i] * t.cols + c];
                const char *headers[8];
                for (int c = 0; c < cols; c++) headers[c] = route->cols[c];
                if (hl_export_table_csv(&out, headers, cols, path) == HL_OK) {
                    char msg[240];
                    snprintf(msg, sizeof msg, "خروجی CSV ذخیره شد: %.180s", path);
                    set_status_ok(msg);
                } else set_status_ok("خطا در ساخت خروجی CSV.");
                free(out.cells);
            }
            if (bp_small(ui)) cui_box_end(ui);
        }
    }
    int is_doc_list = !strcmp(route->id, "sales") || !strcmp(route->id, "purchases") ||
                      !strcmp(route->id, "returns") || !strcmp(route->id, "payments");
    int is_master = !strcmp(route->id, "contacts") || !strcmp(route->id, "products");
    HlBreakpoint bp = resp_bp(ui);
    int hidden_cols = cols - hl_visible_col_count(route->id, cols, bp);
    if (with_toolbar && hidden_cols > 0)
        text_r(ui, "در این اندازه برخی ستون‌ها پنهان‌اند؛ «جزئیات» و خروجی CSV همه ستون‌ها را دارند.",
               11, C_MUTED, 0);
    float action_eff = is_doc_list || is_master ? 300 : 170;
    if (bp == HL_BP_MEDIUM) action_eff *= 0.85f;
    if (bp == HL_BP_COMPACT) action_eff *= 0.75f;
    float action_w = zpx_min(action_eff, 150);
    {
        float vw = cui_viewport_size(ui).x;
        if (vw > 0 && action_w > vw * 0.42f) action_w = vw * 0.42f;
    }
    /* header (click to sort) */
    cui_box(ui, .dir = CUI_ROW, .width = CUI_FILL, .pad_x = 12, .pad_y = 10,
            .gap = 8, .bg = C_SOFT, .radius = 12,
            .direction = CUI_DIRECTION_RTL) {
        for (int c = 0; c < cols; c++) {
            if (!hl_col_visible(route->id, c, cols, bp)) continue;
            cui_push_id_int(ui, c);
            cui_box(ui, .width = CUI_FILL, .direction = CUI_DIRECTION_RTL) {
                if (with_toolbar) {
                    char label[96];
                    snprintf(label, sizeof label, "%s%s", route->cols[c],
                             A.sort_col == c ? (A.sort_desc ? " ↓" : " ↑") : "");
                    if (cui_button(ui, label, .variant = CUI_BUTTON_GHOST,
                                   .size = CUI_SIZE_SM)) {
                        if (A.sort_col == c) A.sort_desc = !A.sort_desc;
                        else { A.sort_col = c; A.sort_desc = 0; }
                    }
                } else cell_text(ui, route->cols[c], 1);
            }
            cui_pop_id(ui);
        }
        if (bp != HL_BP_SMALL)
            cui_box(ui, .width = CUI_PX(action_w)) { cell_text(ui, "عملیات", 1); }
    }
    int shown = 0;
    int per_page = P_.density == 1 ? 16 : P_.density == 2 ? 9 : 12;
    per_page = per_page * 100 / hl_zoom_clamp(P_.scale);
    if (per_page < 4) per_page = 4;
    if (per_page > 24) per_page = 24;
    int pages = nf ? (nf + per_page - 1) / per_page : 1;
    if (A.page >= pages) A.page = pages - 1;
    if (A.page < 0) A.page = 0;
    for (int i = A.page * per_page; i < nf && shown < per_page; i++, shown++) {
        int r = filtered[i];
        /* Row scope: جزئیات/تکثیر/باطل/… labels repeat on every row; without
         * a per-row ID scope CUI resolves the click to all/first rows. */
        char row_scope[96];
        snprintf(row_scope, sizeof row_scope, "row-%s-%d", route->id, r);
        cui_push_id(ui, row_scope);
        cui_color row_bg = C_SURFACE;
        if (P_.zebra && shown % 2 == 1)
            row_bg = cui_mix(C_SURFACE, C_CANVAS, 0.55f);
        /* Row hover/pressed tint (actions inside keep their own states;
         * the row itself is not a click target, so no hand cursor). */
        {
            int row_pressed = 0;
            if (ui_hover_state(ui, "row", &row_pressed))
                row_bg = cui_mix(row_bg, C_ACCENT, row_pressed ? 0.20f : 0.10f);
        }
        cui_box(ui, .id = "row",
                .dir = bp == HL_BP_SMALL ? CUI_COLUMN : CUI_ROW,
                .width = CUI_FILL,
                .min_height = zpx_min(P_.density == 1 ? 40 : P_.density == 2 ? 56 : 48, 36),
                .pad_x = 12, .pad_y = 8, .gap = 8,
                .align = bp == HL_BP_SMALL ? CUI_ALIGN_STRETCH : CUI_ALIGN_CENTER,
                .bg = row_bg,
                .border = P_.grid ? 1 : 0, .border_color = C_BORDER,
                .direction = CUI_DIRECTION_RTL) {
            cui_box(ui, .dir = CUI_ROW, .width = CUI_FILL, .gap = 8,
                    .align = CUI_ALIGN_CENTER, .direction = CUI_DIRECTION_RTL) {
            for (int c = 0; c < cols; c++) {
                if (!hl_col_visible(route->id, c, cols, bp)) continue;
                cui_box(ui, .width = CUI_FILL, .direction = CUI_DIRECTION_RTL) {
                    cell_text(ui, t.cells[r * t.cols + c], 0);
                }
            }
            }
            cui_box(ui, .width = bp == HL_BP_SMALL ? CUI_FILL : CUI_PX(action_w),
                    .dir = CUI_ROW, .wrap = true, .gap = 4,
                    .direction = CUI_DIRECTION_RTL) {
                /* Typed payload: resolve this row's stable entity id;
                 * dispatch by route.action, never caption/index. */
                int64_t eid = 0; int ekind = HL_ENT_NONE;
                const char *c0 = t.cells[r * t.cols];
                if (!strcmp(route->id,"contacts")) { hl_find_contact_by_code(A.db,c0,&eid); ekind=HL_ENT_CONTACT; }
                else if (!strcmp(route->id,"products")) { hl_find_product_by_sku(A.db,c0,&eid); ekind=HL_ENT_PRODUCT; }
                else if (!strcmp(route->id,"journal")) { hl_find_journal_by_number(A.db,c0,&eid); ekind=HL_ENT_JOURNAL; }
                else if (!strcmp(route->id,"cheques")) { hl_find_cheque_by_number(A.db,c0,&eid); ekind=HL_ENT_CHEQUE; }
                else if (!strcmp(route->id,"cash")) { hl_find_cash_by_name(A.db,c0,&eid); ekind=HL_ENT_CASH; }
                else if (!strcmp(route->id,"warehouses")) { hl_find_warehouse_by_code(A.db,c0,&eid); ekind=HL_ENT_WAREHOUSE; }
                else if (!strcmp(route->id,"accounts")) { hl_find_account_by_code(A.db,c0,&eid); ekind=HL_ENT_ACCOUNT; }
                else if (!strcmp(route->id,"inventory")||!strcmp(route->id,"report-stock")||!strcmp(route->id,"report-returns"))
                    { hl_find_product_by_name(A.db,c0,&eid); ekind=HL_ENT_PRODUCT; }
                else if (!strcmp(route->id,"audit")) { hl_find_document_by_number(A.db,t.cells[r*t.cols+2],&eid,NULL); ekind=HL_ENT_DOCUMENT; }
                else if (!strcmp(route->id,"users")) {
                    ekind = HL_ENT_USER;
                    hl_user_profile profs[64]; int np = 0;
                    hl_list_user_profiles(A.db, profs, 64, &np);
                    for (int i = 0; i < np; i++)
                        if (cols > 1 && !strcmp(profs[i].username, t.cells[r*t.cols+1]))
                            eid = profs[i].id;
                }
                else if (!strcmp(route->id,"expenses")) { /* no doc number column: detail via date+note is ambiguous, disabled below */ }
                else { hl_find_document_by_number(A.db,c0,&eid,NULL); ekind=HL_ENT_DOCUMENT; }
                char act[80];
                int no_detail = !strcmp(route->id,"expenses") ||
                    (!strncmp(route->id,"report-",7) && strcmp(route->id,"report-contacts") &&
                    strcmp(route->id,"report-stock") && strcmp(route->id,"report-returns"));
                if (!no_detail) {
                    snprintf(act,sizeof act,"%s.detail",route->id);
                    cui_push_disabled(ui, eid==0 && strcmp(route->id,"backup") && strcmp(route->id,"users"));
                    if (cui_button(ui, !strcmp(route->id, "users") ? "پروفایل" :
                                   !strcmp(route->id, "contacts") ? "پروفایل خریدار" : "جزئیات",
                                   .variant = CUI_BUTTON_GHOST, .size = CUI_SIZE_SM))
                        dispatch_action(act, ekind, eid, route->id);
                    cui_pop_disabled(ui);
                }
                if (!strcmp(route->id,"products")) {
                    if (cui_button(ui, "کاردکس", .variant = CUI_BUTTON_GHOST, .size = CUI_SIZE_SM))
                        dispatch_action("products.kardex", HL_ENT_PRODUCT, eid, route->id);
                }
                if (!strcmp(route->id,"cheques") && cols>5 && !strcmp(t.cells[r*t.cols+5],"در جریان")) {
                    if (cui_button(ui, "وصول", .variant = CUI_BUTTON_GHOST, .size = CUI_SIZE_SM))
                        dispatch_action("cheques.settle", HL_ENT_CHEQUE, eid, route->id);
                }
                if (!strcmp(route->id,"cash")) {
                    if (cui_button(ui, "انتقال", .variant = CUI_BUTTON_GHOST, .size = CUI_SIZE_SM))
                        dispatch_action("cash.transfer", HL_ENT_CASH, eid, route->id);
                }
                if (is_master && cui_button(ui, "ویرایش", .variant = CUI_BUTTON_GHOST,
                                            .size = CUI_SIZE_SM)) {
                    snprintf(act,sizeof act,"%s.edit",route->id);
                    dispatch_action(act, ekind, eid, route->id);
                }
                if (is_master) {
                    int inactive = cols > 5 && !strcmp(t.cells[r * t.cols + 5], "غیرفعال");
                    if (cui_button(ui, inactive ? "فعال‌سازی" : "بایگانی",
                                   .variant = CUI_BUTTON_GHOST, .size = CUI_SIZE_SM)) {
                        snprintf(act,sizeof act,"%s.%s",route->id,
                                 inactive ? "reactivate" : "archive");
                        dispatch_action(act, ekind, eid, route->id);
                    }
                }
                if (is_doc_list) {
                    if (cui_button(ui, "تکثیر", .variant = CUI_BUTTON_GHOST,
                                   .size = CUI_SIZE_SM)) {
                        snprintf(act,sizeof act,"%s.duplicate",route->id);
                        dispatch_action(act, HL_ENT_DOCUMENT, eid, route->id);
                    }
                    if (cui_button(ui, "باطل", .variant = CUI_BUTTON_GHOST,
                                   .size = CUI_SIZE_SM)) {
                        snprintf(act,sizeof act,"%s.void",route->id);
                        dispatch_action(act, HL_ENT_DOCUMENT, eid, route->id);
                    }
                    if (cui_button(ui, "حذف پیش‌نویس", .variant = CUI_BUTTON_GHOST,
                                   .size = CUI_SIZE_SM)) {
                        snprintf(act,sizeof act,"%s.delete",route->id);
                        dispatch_action(act, HL_ENT_DOCUMENT, eid, route->id);
                    }
                }
            }
        }
        cui_separator(ui);
        cui_pop_id(ui);
    }
    if (nf == 0) empty_state(ui, icon_for(route->icon), "ردیفی یافت نشد.");
    if (with_toolbar) {
        cui_row(ui, .width = CUI_FILL, .wrap = true, .gap = 8,
                .align = CUI_ALIGN_CENTER, .direction = CUI_DIRECTION_RTL) {
            char buf[160];
            char n1[32], n2[32], n3[32], n4[32];
            hl_format_money(n1, sizeof n1, shown);
            hl_format_money(n2, sizeof n2, A.page + 1);
            hl_format_money(n3, sizeof n3, pages);
            hl_format_money(n4, sizeof n4, nf);
            snprintf(buf, sizeof buf, "نمایش %s از %s ردیف فیلترشده", n1, n4);
            text_r(ui, buf, 12, C_MUTED, 0);
            cui_spacer(ui);
            cui_push_disabled(ui, A.page <= 0);
            if (cui_button(ui, "قبلی", .variant = CUI_BUTTON_OUTLINE, .size = CUI_SIZE_SM) && A.page > 0) A.page--;
            cui_pop_disabled(ui);
            snprintf(buf, sizeof buf, "صفحه %s از %s", n2, n3);
            text_r(ui, buf, 12, C_MUTED, 0);
            cui_push_disabled(ui, A.page + 1 >= pages);
            if (cui_button(ui, "بعدی", .variant = CUI_BUTTON_OUTLINE, .size = CUI_SIZE_SM) && A.page + 1 < pages) A.page++;
            cui_pop_disabled(ui);
        }
    }
    free(filtered);
    hl_table_free(&t);
}

/* --- generic forms (fields from design kit app.js) --- */
typedef struct { const char *route; int n; const char *label[12]; const char *def[12]; } FormDef;
/* Labels only: field values come from the database or start empty.
 * No business data is hard-coded here; fields start empty. */
static const FormDef FORMS[] = {
 {"contact-edit",11,{"نام و نام خانوادگی","نوع شخص","موبایل","کد ملی","نام شرکت","تلفن","مانده اولیه","نوع مانده","سقف اعتبار","آدرس","شناسه مالیاتی"},
  {"","مشتری","","","","","","بدون مانده","","",""}},
 {"product-edit",10,{"نام کالا","کد کالا","بارکد","نوع","واحد","دسته","قیمت خرید","قیمت فروش","حداقل موجودی","مالیات درصد"},
  {"","","","کالا","","","","","",""}},
 {"payment-edit",9,{"نوع سند","شخص","مبلغ","حساب","تاریخ","فاکتور مرتبط","شماره پیگیری","روش","مسئول سند"},
  {"دریافت","","","","","","","",""}},
 {"cash-transfer",4,{"مبدأ","مقصد","مبلغ","تاریخ"},{"","","",""}},
 {"expense-edit",6,{"نوع","دسته","مبلغ","حساب","تاریخ","طرف حساب"},
  {"هزینه","","","","",""}},
 /* Cheque status is derived from lifecycle transitions (register ->
  * settle/bounce), never an editable dropdown (contract §0). */
 {"cheque-edit",6,{"نوع","شخص","شماره چک","بانک","مبلغ","سررسید"},
  {"دریافتی","","","","",""}},
 {"fiscal",5,{"نام سال مالی","شروع","پایان","وضعیت","مانده افتتاحیه"},
  {"","","","باز",""}},
 {"setup",11,{"نام کسب‌وکار","واحد پول","نام سال مالی","شروع سال مالی (YYYY-MM-DD)","پایان سال مالی (YYYY-MM-DD)","انبار پیش‌فرض","حساب صندوق","حساب بانک","نام کاربری مالک","زبان","رمز عبور مالک (اختیاری)"},
  {"","تومان","","","","","","","","فارسی",""}},
 {"login",3,{"کسب‌وکار","نام کاربری","رمز عبور"},{"","",""}},
 {"settings",4,{"نام کسب‌وکار","واحد پول","زبان","تم"},{"","","فارسی","روشن"}},
 {"stock-adjust",5,{"کالا","انبار","تغییر تعداد","بهای واحد","دلیل"},
  {"","","","",""}},
 {"stock-count",4,{"کالا","انبار","موجودی واقعی","دلیل"},
  {"","","",""}},
 {"stock-transfer",4,{"کالا","انبار مبدأ","انبار مقصد","تعداد"},
  {"","","",""}},
 {"journal-edit",5,{"حساب بدهکار (کد)","حساب بستانکار (کد)","مبلغ","تاریخ","شرح"},
  {"","","","",""}},
 {"warehouses-new",2,{"کد انبار","نام انبار"},{"",""}},
 {"cash-edit",2,{"نام حساب","نوع (نقد/بانک)"},{"","نقد"}},
 {"account-edit",4,{"کد حساب","نام حساب","گروه","ماهیت"},{"","","دارایی","بدهکار"}},
 {"user-edit",3,{"نام کاربری","نقش (مالک/حسابدار/مشاهده‌گر)","رمز عبور"},{"","حسابدار",""}},
};
static const FormDef *form_def(const char *route) {
    for (size_t i = 0; i < sizeof FORMS / sizeof FORMS[0]; i++)
        if (!strcmp(FORMS[i].route, route)) return &FORMS[i];
    return NULL;
}
static void form_init(const char *route) {
    if (!strcmp(A.form_route, route)) return;
    snprintf(A.form_route, sizeof A.form_route, "%s", route);
    const FormDef *f = form_def(route);
    for (int i = 0; i < 12; i++)
        snprintf(A.form[i], sizeof A.form[i], "%s", f && i < f->n ? f->def[i] : "");
    /* Prefill from the database where a value already exists. */
    if (!strcmp(route, "setup") || !strcmp(route, "settings") ||
        !strcmp(route, "login")) {
        hl_get_setting(A.db, "business_name", A.form[0], sizeof A.form[0]);
        if (!strcmp(route, "login")) {
            /* Remembered business/username from the saved session. */
            hl_session s;
            if (hl_session_get(A.db, &s) == HL_OK) {
                if (s.business_name[0])
                    snprintf(A.form[0], sizeof A.form[0], "%s", s.business_name);
                if (s.username[0])
                    snprintf(A.form[1], sizeof A.form[1], "%s", s.username);
            }
            if (!A.form[1][0])
                hl_get_setting(A.db, "owner_username", A.form[1], sizeof A.form[1]);
            A.form[2][0] = 0; /* never prefill a password */
        }
        else {
            char cur[64] = "";
            if (hl_get_setting(A.db, "currency", cur, sizeof cur) == HL_OK && cur[0])
                snprintf(A.form[1], sizeof A.form[1], "%s", cur);
        }
        if (!strcmp(route, "setup"))
            hl_get_setting(A.db, "fiscal_year", A.form[2], sizeof A.form[2]);
    }
    if (!strcmp(route, "fiscal"))
        hl_get_setting(A.db, "fiscal_year", A.form[0], sizeof A.form[0]);
    if (!strcmp(route, "payment-edit"))
        default_assignee(A.form[8], sizeof A.form[8]);
}
static void today_iso(char *buf, size_t cap) {
    time_t t = time(NULL);
    struct tm tmv;
    hl_plat_localtime(&t, &tmv);
    strftime(buf, cap, "%Y-%m-%d", &tmv);
}
static void set_status_ok(const char *msg) { snprintf(A.status, sizeof A.status, "%s", msg); }
static void set_status_err(void) {
    /* Never show raw core/SQLite English to the user: map known errors to
     * Persian, fall back to a generic Persian message. */
    static const struct { const char *en, *fa; } MAP[] = {
        {"document has dependent returns/allocations; correct them first",
         "این سند مرجوعی یا تخصیص وابسته دارد؛ ابتدا آن‌ها را اصلاح کنید."},
        {"only posted documents can be voided", "فقط اسناد قطعی قابل ابطال‌اند."},
        {"only drafts can be deleted", "فقط پیش‌نویس‌ها قابل حذف‌اند."},
        {"insufficient stock", "موجودی انبار کافی نیست."},
        {"return quantity exceeds original",
         "مقدار مرجوعی از مقدار سند اصلی بیشتر است."},
        {"product not on original document", "این کالا در سند اصلی نیست."},
        {"fiscal period is closed", "دوره مالی بسته است."},
        {"allocation exceeds open amount", "مبلغ تخصیص از مانده باز بیشتر است."},
        {"paid amount exceeds total", "مبلغ پرداختی از مبلغ سند بیشتر است."},
        {"discount percent out of range",
         "درصد تخفیف باید بین ۰ تا ۱۰۰ باشد."},
        {"item discount percent out of range",
         "درصد تخفیف هر قلم باید بین ۰ تا ۱۰۰ باشد."},
        {"return line discount must match original",
         "درصد تخفیف قلم مرجوعی باید با فاکتور مبدأ یکسان باشد."},
        {"discount percent/payment/tax out of range",
         "درصد تخفیف باید بین ۰ تا ۱۰۰ باشد."},
        {"invalid report date", "تاریخ گزارش نامعتبر است."},
        {"report range start is after end",
         "تاریخ شروع بعد از تاریخ پایان است."},
        {"PDF support not built: pangocairo/cairo/fontconfig not found",
         "خروجی PDF در این ساخت فعال نیست."},
        {"Vazirmatn font not found (set HELIUM_FONT_DIR)",
         "فونت وزیرمتن برای ساخت PDF یافت نشد."},
        {"amount must be positive", "مبلغ باید مثبت باشد."},
        {"line qty must be positive", "تعداد هر ردیف باید مثبت باشد."},
        {"invoice needs lines and date", "سند به اقلام و تاریخ نیاز دارد."},
        {"return needs original document", "مرجوعی به سند مبدأ نیاز دارد."},
        {"contact name required", "نام شخص الزامی است."},
        {"product name required", "نام کالا الزامی است."},
        {"document not found", "سند یافت نشد."},
        {"record not found", "رکورد یافت نشد."},
        {"contact not found", "شخص یافت نشد."},
        {"product not found", "کالا یافت نشد."},
        {"barcode already assigned to another product",
         "این بارکد قبلاً برای کالای دیگری ثبت شده است."},
        {"barcode too long", "بارکد بیش از حد طولانی است."},
        {"barcode not found", "کالایی با این بارکد یافت نشد."},
        {"account not found", "حساب یافت نشد."},
        {"cheque not found", "چک یافت نشد."},
        {"cheque not open", "این چک باز نیست."},
        {"invalid transfer", "انتقال نامعتبر است."},
        {"zero adjustment", "مقدار تعدیل صفر است."},
        {"setup fields are required", "همه فیلدهای راه‌اندازی را کامل کنید."},
        {"wrong password", "رمز عبور نادرست است."},
        {"user not found", "کاربر یافت نشد."},
        {"only invoice documents can be duplicated",
         "فقط اسناد فاکتور قابل تکثیرند."},
        {"document has no lines", "سند اقلامی ندارد."},
        {"theme file not found", "فایل تم یافت نشد."},
        {"invalid theme file", "فایل تم نامعتبر است."},
        {"not a Helium theme file", "این فایل تم هلیوم نیست."},
        {"invalid theme value", "مقدار تم نامعتبر است."},
        {"theme file has no preferences", "فایل تم تنظیمی ندارد."},
        {"no invoice document", "سند فاکتوری یافت نشد."},
        {"cannot create PDF file", "ساخت فایل PDF ممکن نشد."},
        {"PDF rendering failed", "ساخت PDF ناموفق بود."},
        {"backup failed", "پشتیبان‌گیری ناموفق بود."},
        {"restore failed", "بازیابی ناموفق بود."},
        {"cannot open export file", "باز کردن فایل خروجی ممکن نشد."},
        {"cannot open theme file for writing", "نوشتن فایل تم ممکن نشد."},
        {"password hashing not built (OpenSSL not found)",
         "رمزنگاری رمز عبور در این ساخت فعال نیست."},
        {"username and a 4+ character password required",
         "نام کاربری و رمز عبور حداقل ۴ نویسه‌ای لازم است."},
        {"assigned user not found or inactive",
         "کاربر مسئول یافت نشد یا فعال نیست."},
        {"اسکرین‌شات پرداخت خالی یا خراب است؛ فقط تصویر PNG، JPEG یا WebP مجاز است.",
         "اسکرین‌شات پرداخت خالی یا خراب است؛ فقط تصویر PNG، JPEG یا WebP مجاز است."},
        {"حجم اسکرین‌شات پرداخت بیش از ۱۰ مگابایت است.",
         "حجم اسکرین‌شات پرداخت بیش از ۱۰ مگابایت است."},
        {"اسکرین‌شات پرداخت فقط به فاکتور فروش یا خرید شخص اختصاص می‌یابد.",
         "اسکرین‌شات پرداخت فقط به فاکتور فروش یا خرید شخص اختصاص می‌یابد."},
        {"سند دریافت/پرداخت انتخاب‌شده به این فاکتور اختصاص نیافته است.",
         "سند دریافت/پرداخت انتخاب‌شده به این فاکتور اختصاص نیافته است."},
        {"توضیح اسکرین‌شات پرداخت بیش از حد طولانی است.",
         "توضیح اسکرین‌شات پرداخت بیش از حد طولانی است."},
        {"اسکرین‌شات پرداخت ذخیره‌شده خراب است.",
         "اسکرین‌شات پرداخت ذخیره‌شده خراب است."},
        {"اسکرین‌شات پرداخت یافت نشد.", "اسکرین‌شات پرداخت یافت نشد."},
        {"permission denied",
         "نقش شما اجازه این عملیات را ندارد؛ این محدودیت روی میزبان اعمال می‌شود."},
        {"invalid credentials",
         "نام کاربری یا رمز عبور صحیح نیست. حساب شبکه‌ای باید روی میزبان رمز عبور داشته باشد."},
        {"fingerprint mismatch",
         "اثر انگشت میزبان با مقدار تأییدشده یکسان نیست؛ اتصال متوقف شد."},
        {"host unreachable",
         "میزبان در دسترس نیست؛ نشانی، درگاه، روشن بودن میزبان و شبکه محلی را بررسی کنید."},
        {"connection to host lost",
         "اتصال به میزبان قطع شد؛ دوباره وصل شوید."},
        {"host connection lost; outcome unknown",
         "اتصال هنگام ثبت قطع شد و نتیجه نامعلوم است؛ پیش از ثبت دوباره، سند را روی میزبان بررسی کنید."},
        {"networking not built: OpenSSL not found",
         "شبکه در این ساخت فعال نیست، چون OpenSSL یافت نشد؛ اتصال ناامن جایگزین نمی‌شود."},
        {"host port in use or unavailable",
         "درگاه میزبان در حال استفاده است یا در دسترس نیست؛ درگاه دیگری انتخاب کنید."},
        {"cannot create host certificate",
         "ساخت گواهی میزبان انجام نشد."},
        {"host certificate corrupt or mismatched",
         "گواهی میزبان خراب یا ناسازگار است و خودکار جایگزین نمی‌شود."},
        {"host certificate incomplete",
         "گواهی میزبان ناقص است و خودکار جایگزین نمی‌شود."},
        {"backup/restore is host-local only",
         "پشتیبان‌گیری و بازیابی فقط روی سیستم میزبان انجام می‌شود."},
        {"setup is host-local only",
         "راه‌اندازی کسب‌وکار فقط روی سیستم میزبان انجام می‌شود."},
        {"role must be owner, accountant or viewer",
         "نقش باید مالک، حسابدار یا مشاهده‌گر باشد."},
        {"malformed host response", "پاسخ میزبان معتبر نیست؛ اتصال قطع شد."},
        {"host address required", "نشانی میزبان را وارد کنید."},
        {"invalid port", "درگاه باید بین ۱ تا ۶۵۵۳۵ باشد."},
        {"license expired or not activated: read-only mode; buy Helium and activate a license to restore writing",
         "دوره آزمایشی یا اشتراک تمام شده است؛ برنامه فقط‌خواندنی است. برای ثبت و ویرایش، هلیوم را بخرید و کد مجوز را در «مجوز و اشتراک» فعال کنید."},
        {"license expired or not activated: read-only mode; buy Helium and activate a license on the host",
         "مجوز میزبان تمام شده است؛ برنامه فقط‌خواندنی است. مالک باید روی سیستم میزبان هلیوم را بخرد و مجوز را فعال کند."},
        {"trial_already_used",
         "دوره آزمایشی قبلاً برای این دستگاه یا کسب‌وکار استفاده شده است؛ برای ادامه هلیوم را بخرید."},
        {"trial already used; buy Helium and activate a license code",
         "دوره آزمایشی قبلاً استفاده شده است؛ برای ادامه هلیوم را بخرید و کد مجوز را فعال کنید."},
        {"license endpoint unreachable; paid activation needs the server",
         "سرور مجوز در دسترس نیست؛ فعال‌سازی کد خریداری‌شده نیازمند اتصال به سرور است."},
        {"license endpoint unreachable",
         "سرور مجوز در دسترس نیست؛ نشانی سرور و اتصال اینترنت/شبکه را بررسی کنید."},
        {"custom endpoint must use HTTPS (plain HTTP only for localhost)",
         "نشانی سفارشی سرور باید HTTPS باشد؛ HTTP فقط برای localhost مجاز است."},
        {"license file is damaged or tampered; reactivate",
         "فایل مجوز آسیب دیده یا دست‌کاری شده است؛ برنامه فقط‌خواندنی است و باید مجوز دوباره فعال شود."},
        {"licensing not built: OpenSSL not found",
         "مجوز در این ساخت فعال نیست، چون OpenSSL یافت نشد."},
    };
    const char *err = hl_last_error(A.db);
    const char *fa = "عملیات انجام نشد. داده‌ها را بررسی و دوباره تلاش کنید.";
    for (size_t i = 0; i < sizeof MAP / sizeof MAP[0]; i++)
        if (err && !strcmp(err, MAP[i].en)) { fa = MAP[i].fa; break; }
    snprintf(A.status, sizeof A.status, "خطا: %s", fa);
}

/* --- invoice PDF export (core service; Cairo/Pango + Vazirmatn) --- */
static int have_file_dialog(void) {
#if defined(_WIN32)
    return 1; /* CUI uses the native Win32 common dialogs. */
#else
    const char *path = getenv("PATH");
    if (!path) return 0;
    static const char *tools[] = {"zenity", "kdialog", NULL};
    char buf[2048];
    snprintf(buf, sizeof buf, "%s", path);
    for (char *dir = strtok(buf, ":"); dir; dir = strtok(NULL, ":")) {
        for (int i = 0; tools[i]; i++) {
            char full[1024];
            snprintf(full, sizeof full, "%s/%s", dir, tools[i]);
            if (access(full, X_OK) == 0) return 1;
        }
    }
    return 0;
#endif
}
static void export_invoice_pdf_ui(void) {
    int64_t doc = A.sel_document_id;
    if (!doc && hl_latest_invoice_id(A.db, &doc) != HL_OK) { set_status_err(); return; }
    char path[1024];
    snprintf(path, sizeof path, "helium-invoice-%lld.pdf", (long long)doc);
    if (have_file_dialog()) {
        cui_file_dialog_opts opts = {.kind = CUI_FILE_SAVE,
            .title = "خروجی PDF فاکتور", .filter_name = "PDF",
            .filter = "pdf", .default_name = path};
        if (!cui_app_file_dialog(NULL, &opts, path, sizeof path))
            return; /* user cancelled */
    }
    if (hl_export_invoice_pdf(A.db, doc, path, A.pdf_page) == HL_OK) {
        char msg[240];
        snprintf(msg, sizeof msg, "PDF فاکتور ذخیره شد: %.180s", path);
        set_status_ok(msg);
    } else set_status_err();
}
static void pdf_controls(cui_ctx *ui) {
    cui_row(ui, .width = CUI_FILL, .gap = 12, .wrap = true,
            .align = CUI_ALIGN_CENTER, .direction = CUI_DIRECTION_RTL) {
        text_r(ui, "اندازه صفحه", 12, C_MUTED, 0);
        static const char *sizes[] = {"A4", "A5", "حرارتی ۸۰"};
        choice_control(ui, "pdf-page-size", sizes, 3, &A.pdf_page);
        cui_spacer(ui);
        if (cui_button(ui, "خروجی PDF", .variant = CUI_BUTTON_PRIMARY,
                       .icon = CUI_ICON_DOWNLOAD))
            export_invoice_pdf_ui();
    }
}
static void make_idem_key(char *out, size_t cap, const char *prefix) {
    static long counter = 0;
    if (out[0]) return;
    counter++;
    snprintf(out, cap, "%s-%.40s-%lld-%ld", prefix,
             A.auth_user[0] ? A.auth_user : "user",
             (long long)time(NULL), counter);
    for (char *c = out; *c; c++)
        if (*c == ' ' || *c == '@') *c = '-';
}
static void form_save(const char *route) {
    char role[32] = "";
    current_role(role, sizeof role);
    if (!strcmp(role, "viewer")) {
        set_status_ok("نقش مشاهده‌گر اجازه ثبت ندارد.");
        return;
    }
    if (!strcmp(role, "accountant") &&
        (!strcmp(route, "settings") || !strcmp(route, "fiscal") ||
         !strcmp(route, "user-edit"))) {
        set_status_ok("حسابدار اجازه مدیریت کاربران، دوره مالی یا تنظیمات کسب‌وکار را ندارد.");
        return;
    }
    char today[32]; today_iso(today, sizeof today);
    int64_t id = 0, doc = 0;
    hl_money amount = 0;
    int rc = HL_OK;
    if (!strcmp(route, "contact-edit")) {
        const char *kind = strstr(A.form[1], "تأمین") ? "supplier" :
                           strstr(A.form[1], "هر") ? "both" : "customer";
        hl_money credit = 0; hl_parse_money(A.form[8], &credit);
        int64_t contact_id = A.sel_contact_id;
        if (contact_id > 0) {
            rc = hl_update_contact(A.db, contact_id, A.form[0], kind,
                                   A.form[2], credit);
        } else {
            rc = hl_create_contact(A.db, NULL, A.form[0], kind, A.form[2],
                                   credit, &id);
            contact_id = id;
        }
        if (!rc && contact_id > 0) {
            hl_contact_details det;
            memset(&det, 0, sizeof det);
            snprintf(det.company, sizeof det.company, "%s", A.form[4]);
            snprintf(det.phone, sizeof det.phone, "%.63s",
                     A.form[5][0] ? A.form[5] : A.form[2]);
            snprintf(det.mobile, sizeof det.mobile, "%.63s", A.form[2]);
            snprintf(det.national_id, sizeof det.national_id, "%.63s", A.form[3]);
            snprintf(det.tax_id, sizeof det.tax_id, "%.63s", A.form[10]);
            snprintf(det.address, sizeof det.address, "%s", A.form[9]);
            rc = hl_contact_details_update(A.db, contact_id, &det);
        }
        if (!rc) {
            A.sel_contact_id = 0;
            set_status_ok("شخص ذخیره شد.");
            go("contacts");
        }
    } else if (!strcmp(route, "product-edit")) {
        hl_money buy = 0, sell = 0, low = 0;
        hl_parse_money(A.form[6], &buy); hl_parse_money(A.form[7], &sell);
        hl_parse_money(A.form[8], &low);
        int64_t product_id = A.sel_product_id;
        if (product_id > 0) {
            rc = hl_update_product(A.db, product_id, A.form[0], A.form[4],
                                   buy, sell, low * 1000);
        } else {
            rc = hl_create_product(A.db, A.form[1], A.form[0], A.form[4],
                                   strstr(A.form[3], "خدمت") != NULL, buy, sell, low * 1000, &id);
            product_id = id;
        }
        if (!rc && product_id > 0)
            rc = hl_set_product_barcode(A.db, product_id, A.form[2]);
        if (rc && product_id > 0)
            A.sel_product_id = product_id; /* retry updates, not duplicates */
        if (!rc) {
            A.sel_product_id = 0;
            set_status_ok("کالا ذخیره شد.");
            if (A.scan.return_route[0] &&
                !strcmp(A.scan.return_code, A.form[2])) {
                char route[48], code[128];
                snprintf(route, sizeof route, "%s", A.scan.return_route);
                snprintf(code, sizeof code, "%s", A.scan.return_code);
                A.scan.return_route[0] = 0;
                A.scan.return_code[0] = 0;
                go(route);
                scan_add_code(code, "");
            } else {
                A.scan.return_route[0] = 0;
                A.scan.return_code[0] = 0;
                go("products");
            }
        }
    } else if (!strcmp(route, "payment-edit")) {
        hl_parse_money(A.form[2], &amount);
        make_idem_key(A.pay_idem, sizeof A.pay_idem, "gui-pay");
        int64_t alloc_doc = 0;
        if (A.form[5][0])
            hl_find_document_by_number(A.db, A.form[5], &alloc_doc, NULL);
        if (A.att_staged_path[0] && !alloc_doc) {
            set_status_ok("برای اختصاص اسکرین‌شات پرداخت، ابتدا فاکتور مرتبط را انتخاب کنید.");
            return;
        }
        rc = hl_post_payment_assigned(
            A.db, strstr(A.form[0], "دریافت") != NULL,
            A.pick_contact_id, A.pick_cash_id, amount,
            strlen(A.form[4]) == 10 ? A.form[4] : today,
            alloc_doc, A.pick_assignee_id, A.pay_idem, &doc);
        if (!rc || rc == HL_OK_DUPLICATE) {
            A.pay_idem[0] = 0;
            if (A.att_staged_path[0] && alloc_doc) {
                if (attachment_add_from_path(alloc_doc, doc,
                                             A.att_staged_path,
                                             A.att_staged_caption)) {
                    A.att_staged_path[0] = 0;
                    A.att_staged_caption[0] = 0;
                    set_status_ok("سند دریافت/پرداخت و اسکرین‌شات آن ثبت شد.");
                } else {
                    set_status_ok("سند دریافت/پرداخت ثبت شد، اما افزودن اسکرین‌شات انجام نشد؛ از پروفایل خریدار یا جزئیات فاکتور دوباره تلاش کنید.");
                }
            } else {
                set_status_ok("سند دریافت/پرداخت ثبت شد.");
            }
            go("payments");
        }
    } else if (!strcmp(route, "cash-transfer")) {
        hl_parse_money(A.form[2], &amount);
        int64_t cash = A.pick_cash_id;
        int64_t other = A.pick_cash2_id;
        if (!other) {
            hl_named accts[16]; int na = 0;
            hl_list_cash_accounts(A.db, accts, 16, &na);
            for (int i = 0; i < na; i++)
                if (accts[i].id != cash) { other = accts[i].id; break; }
        }
        rc = other && other != cash
                 ? hl_cash_transfer(A.db, cash, other, amount, today, &doc)
                 : HL_ERR_VALIDATION;
        if (!rc) { set_status_ok("انتقال وجه ثبت شد."); go("cash"); }
    } else if (!strcmp(route, "expense-edit")) {
        hl_parse_money(A.form[2], &amount);
        rc = hl_post_expense(A.db, strstr(A.form[0], "درآمد") != NULL, A.form[1],
                             A.pick_cash_id,
                             amount, strlen(A.form[4]) == 10 ? A.form[4] : today,
                             A.pick_contact_id, &doc);
        if (!rc) { set_status_ok("سند هزینه/درآمد ثبت شد."); go("expenses"); }
    } else if (!strcmp(route, "cheque-edit")) {
        hl_parse_money(A.form[4], &amount);
        rc = hl_create_cheque(A.db, strstr(A.form[0], "دریافتی") != NULL,
                              A.pick_contact_id,
                              A.form[2], A.form[3], amount,
                              strlen(A.form[5]) == 10 ? A.form[5] : today, &id);
        if (!rc) { set_status_ok("چک ذخیره شد."); go("cheques"); }
    } else if (!strcmp(route, "fiscal")) {
        if (strstr(A.form[3], "بسته"))
            rc = hl_close_fiscal_period(A.db, A.form[0], today, today);
        else {
            rc = hl_set_setting(A.db, "fiscal_year", A.form[0]);
        }
        if (!rc) set_status_ok("دوره مالی ذخیره شد.");
    } else if (!strcmp(route, "setup")) {
        hl_setup st = {.business_name = A.form[0], .currency = A.form[1],
            .fiscal_name = A.form[2], .fiscal_start = A.form[3],
            .fiscal_end = A.form[4], .warehouse_name = A.form[5],
            .cash_account_name = A.form[6], .bank_account_name = A.form[7],
            .owner_username = A.form[8]};
        rc = hl_setup_business(A.db, &st);
        if (!rc) {
            if (A.form[10][0]) {
                int prc = hl_set_user_password(A.db, A.form[8], A.form[10]);
                if (prc != HL_OK) set_status_err();
            }
            hl_set_setting(A.db, "language", A.form[9]);
            A.locked = 0; /* setup saved the owner's session (core) */
            set_status_ok("کسب‌وکار راه‌اندازی شد و نشست شما ذخیره شد.");
            go("dashboard");
        } else set_status_ok("همه فیلدهای راه‌اندازی را کامل کنید.");
    } else if (!strcmp(route, "settings")) {
        rc = hl_set_setting(A.db, "business_name", A.form[0]);
        if (!rc) rc = hl_set_setting(A.db, "currency", A.form[1]);
        if (!rc) rc = hl_set_setting(A.db, "language", A.form[2]);
        if (!rc) set_status_ok("تنظیمات ذخیره شد.");
    } else if (!strcmp(route, "login")) {
        const char *user = A.form[1];
        if (!user[0]) {
            set_status_ok("نام کاربری را وارد کنید.");
            return;
        }
        if (hl_user_has_password(A.db, user)) {
            rc = hl_verify_user_password(A.db, user, A.form[2]);
            if (rc != HL_OK) {
                set_status_ok("رمز عبور نادرست است.");
                return;
            }
        }
        /* Successful login saves the session for next launches. This
         * also rejects unknown/inactive users. */
        rc = hl_session_start(A.db, user);
        if (rc != HL_OK) {
            set_status_ok("کاربر یافت نشد.");
            return;
        }
        A.locked = 0;
        A.form[2][0] = 0;
        set_status_ok("ورود انجام شد و نشست شما ذخیره شد.");
        go("dashboard");
    } else if (!strcmp(route, "stock-adjust") || !strcmp(route, "stock-count")) {
        hl_money qty = 0, cost = 0;
        hl_parse_money(A.form[2], &qty);
        if (!strcmp(route, "stock-adjust")) {
            hl_parse_money(A.form[3], &cost);
            rc = hl_stock_adjust(A.db, A.pick_product_id,
                                 A.pick_warehouse_id,
                                 qty * 1000, cost, today, A.form[4], &doc);
        } else {
            hl_qty cur; hl_money val;
            int64_t pid = A.pick_product_id;
            int64_t wid = A.pick_warehouse_id;
            hl_stock(A.db, pid, wid, &cur, &val);
            hl_qty delta = qty * 1000 - cur;
            hl_money unit = cur > 0 ? val * 1000 / cur : 0;
            rc = delta == 0 ? HL_OK :
                 hl_stock_adjust(A.db, pid, wid, delta, unit, today,
                                 "انبارگردانی", &doc);
        }
        if (!rc) { set_status_ok("تعدیل موجودی ثبت شد."); go("inventory"); }
    } else if (!strcmp(route, "stock-transfer")) {
        hl_money qty = 0; hl_parse_money(A.form[3], &qty);
        int64_t wh1 = A.pick_warehouse_id;
        int64_t wh2 = A.pick_warehouse2_id;
        if (!wh2) {
            hl_named whs[16]; int nw = 0;
            hl_list_warehouses(A.db, whs, 16, &nw);
            for (int i = 0; i < nw; i++)
                if (whs[i].id != wh1) { wh2 = whs[i].id; break; }
        }
        rc = wh2 && wh2 != wh1
                 ? hl_stock_transfer(A.db,
                       A.pick_product_id,
                       wh1, wh2, qty * 1000, today, &doc)
                 : HL_ERR_VALIDATION;
        if (!rc) { set_status_ok("انتقال انبار ثبت شد."); go("inventory"); }
    } else if (!strcmp(route, "journal-edit")) {
        hl_parse_money(A.form[2], &amount);
        char debit[16], credit[16];
        hl_money d = 0, c = 0;
        hl_parse_money(A.form[0], &d); hl_parse_money(A.form[1], &c);
        snprintf(debit, sizeof debit, "%lld", (long long)d);
        snprintf(credit, sizeof credit, "%lld", (long long)c);
        rc = hl_manual_journal(A.db, debit, credit, amount, today, A.form[4], &doc);
        if (!rc) { set_status_ok("سند حسابداری ثبت شد."); go("journal"); }
    } else if (!strcmp(route, "warehouses-new")) {
        rc = hl_create_warehouse(A.db, A.form[0][0] ? A.form[0] : NULL, A.form[1], &id);
        if (!rc) { set_status_ok("انبار ساخته شد."); go("warehouses"); }
    } else if (!strcmp(route, "cash-edit")) {
        /* cash.new creates a master record; transfer is separate. */
        rc = hl_create_cash_account(A.db, A.form[0],
                 strstr(A.form[1], "بانک") ? "bank" : "cash", &id);
        if (!rc) { set_status_ok("حساب نقدی ساخته شد."); go("cash"); }
    } else if (!strcmp(route, "account-edit")) {
        rc = hl_create_account(A.db, A.form[0], A.form[1], A.form[2], A.form[3], &id);
        if (!rc) { set_status_ok("حساب ساخته شد."); go("accounts"); }
    } else if (!strcmp(route, "user-edit")) {
        const char *new_role =
            strstr(A.form[1], "حسابدار") || !strcmp(A.form[1], "accountant")
                ? "accountant"
            : strstr(A.form[1], "مالک") || !strcmp(A.form[1], "owner")
                ? "owner"
            : strstr(A.form[1], "مشاهده") || !strcmp(A.form[1], "viewer")
                ? "viewer" : "";
        if (!new_role[0]) {
            set_status_ok("نقش باید مالک، حسابدار یا مشاهده‌گر باشد.");
            return;
        }
        rc = hl_create_user(A.db, A.form[0], new_role, &id);
        if (!rc && A.form[2][0]) rc = hl_set_user_password(A.db, A.form[0], A.form[2]);
        if (!rc) { set_status_ok("کاربر ساخته شد."); go("users"); }
    } else {
        set_status_ok("برای این صفحه ذخیره‌ای تعریف نشده است.");
        return;
    }
    if (rc) set_status_err();
}

/* --- searchable pickers (contact/product/warehouse/cash) --- */
/* Return editor: prefill a newly added/changed line's item discount
 * from the original document line (core validates it must match). */
static void return_prefill_line_discount(int line_index, int64_t product_id) {
    if (strcmp(ROUTES[A.route].id, "return-edit")) return;
    if (line_index < 0 || line_index >= A.line_count) return;
    int64_t original = 0;
    if (A.inv_original[0])
        hl_find_document_by_number(A.db, A.inv_original, &original, NULL);
    if (!original) original = A.sel_document_id;
    if (!original) {
        char buf[32] = "";
        if (hl_get_setting(A.db, "latest_sale_id", buf, sizeof buf) == HL_OK)
            original = atoll(buf);
    }
    int bps = 0;
    if (!original ||
        hl_document_line_discount_bps(A.db, original, product_id, &bps) != HL_OK)
        return;
    if (bps % 100 == 0)
        snprintf(A.lines[line_index].discount,
                 sizeof A.lines[line_index].discount, "%d", bps / 100);
    else if (bps % 10 == 0)
        snprintf(A.lines[line_index].discount,
                 sizeof A.lines[line_index].discount, "%d.%d",
                 bps / 100, (bps % 100) / 10);
    else
        snprintf(A.lines[line_index].discount,
                 sizeof A.lines[line_index].discount, "%d.%02d",
                 bps / 100, bps % 100);
}
static void picker_apply(int64_t id, const char *name) {
    int kind = A.picker_kind, target = A.picker_target;
    if (target == -3) { /* scan: assign unknown barcode to product, add it */
        char code[128];
        snprintf(code, sizeof code, "%s", A.scan.unknown_code);
        A.picker_kind = 0;
        A.picker_search[0] = 0;
        if (code[0] &&
            hl_set_product_barcode(A.db, id, code) == HL_OK)
            scan_add_code(code, "");
        else
            snprintf(A.scan.status, sizeof A.scan.status,
                     "اختصاص بارکد انجام نشد؛ ممکن است این بارکد قبلاً ثبت شده باشد.");
        return;
    }
    if (target >= 100 || target == -2) { /* invoice line product / add line */
        hl_product_info prods[64]; int n = 0;
        hl_list_products(A.db, prods, 64, &n);
        int k = 0;
        char price[32] = "0";
        for (int j = 0; j < n; j++)
            if (prods[j].id == id) {
                k = j;
                snprintf(price, sizeof price, "%lld",
                         (long long)prods[j].sale_price);
            }
        if (target == -2) {
            /* Adding a product already in the lines only raises its
             * quantity (keeping its item discount); no duplicate row. */
            int existing = hl_editor_line_find(A.lines, A.line_count, id);
            int added = hl_editor_line_add(A.lines, &A.line_count, 8, id, k, 1,
                                           price);
            if (added < 0)
                set_status_ok("حداکثر ۸ ردیف قابل ثبت است.");
            else if (existing < 0)
                return_prefill_line_discount(added, id);
        } else {
            int i = target - 100;
            if (i >= 0 && i < A.line_count) {
                int other = hl_editor_line_find(A.lines, A.line_count, id);
                int result = hl_editor_line_set_product(
                    A.lines, &A.line_count, i, id, k, price);
                if (other < 0)
                    return_prefill_line_discount(result, id);
            }
        }
    } else if (target >= 0 && target < 12) { /* generic form field */
        snprintf(A.form[target], sizeof A.form[target], "%s", name);
        const char *route = ROUTES[A.route].id;
        if (kind == 1) A.pick_contact_id = id;
        else if (kind == 5) A.pick_assignee_id = id;
        else if (kind == 2) A.pick_product_id = id;
        else if (kind == 3) {
            if (!strcmp(route, "stock-transfer") && target == 2)
                A.pick_warehouse2_id = id;
            else A.pick_warehouse_id = id;
        } else if (kind == 4) {
            if (!strcmp(route, "cash-transfer") && target == 1)
                A.pick_cash2_id = id;
            else A.pick_cash_id = id;
        }
    } else { /* invoice header */
        if (kind == 1) {
            A.pick_contact_id = id;
            snprintf(A.inv_contact, sizeof A.inv_contact, "%s", name);
        } else if (kind == 3) {
            A.pick_warehouse_id = id;
            snprintf(A.inv_warehouse, sizeof A.inv_warehouse, "%s", name);
        } else if (kind == 4) {
            A.pick_cash_id = id;
            snprintf(A.inv_cash, sizeof A.inv_cash, "%s", name);
        } else if (kind == 5) {
            A.pick_assignee_id = id;
            snprintf(A.inv_assignee, sizeof A.inv_assignee, "%s", name);
        }
    }
    A.picker_kind = 0;
    A.picker_search[0] = 0;
}
static void picker_view(cui_ctx *ui) {
    if (!A.picker_kind) return;
    bool open = true;
    const char *title = A.picker_kind == 1 ? "انتخاب شخص" :
                        A.picker_kind == 2 ? "انتخاب کالا" :
                        A.picker_kind == 3 ? "انتخاب انبار" :
                        A.picker_kind == 5 ? "انتخاب مسئول سند" :
                                             "انتخاب حساب نقدی";
    cui_dialog(ui, title, &open, .width = dialog_w(ui, 520)) {
        rtl_input(ui, "picker-search", A.picker_search, sizeof A.picker_search,
                  "جست‌وجو…", CUI_FILL, 40, 1, 0, 1);
        char q[160]; hl_normalize_fa(A.picker_search, q, sizeof q);
        float vh = cui_viewport_size(ui).y;
        float list_h = vh > 0 && vh * 0.45f < 320 ? vh * 0.45f : 320;
        if (list_h < 150) list_h = 150;
        cui_scroll(ui, .id = "picker-list", .width = CUI_FILL, .height = CUI_PX(list_h), .gap = 4) {
            if (A.picker_kind == 2) {
                hl_product_info prods[64]; int n = 0;
                hl_list_products(A.db, prods, 64, &n);
                for (int i = 0; i < n; i++) {
                    char norm[256]; hl_normalize_fa(prods[i].name, norm, sizeof norm);
                    if (q[0] && !strstr(norm, q)) continue;
                    char qty[64], price[64], label[320];
                    hl_format_qty(qty, sizeof qty, prods[i].stock_milli);
                    hl_format_money(price, sizeof price, prods[i].sale_price);
                    snprintf(label, sizeof label, "%s — موجودی %s · قیمت %s",
                             prods[i].name, qty, price);
                    char scope[64];
                    snprintf(scope, sizeof scope, "pick-product-%lld",
                             (long long)prods[i].id);
                    cui_push_id(ui, scope);
                    if (cui_button(ui, label, .variant = CUI_BUTTON_GHOST, .full_width = true))
                        picker_apply(prods[i].id, prods[i].name);
                    cui_pop_id(ui);
                }
                if (!n) text_r(ui, "کالایی تعریف نشده است.", 13, C_MUTED, 0);
            } else {
                hl_named items[64]; int n = 0;
                if (A.picker_kind == 1) hl_list_contacts(A.db, items, 64, &n);
                else if (A.picker_kind == 3) hl_list_warehouses(A.db, items, 64, &n);
                else if (A.picker_kind == 5) hl_list_assignable_users(A.db, items, 64, &n);
                else hl_list_cash_accounts(A.db, items, 64, &n);
                for (int i = 0; i < n; i++) {
                    char norm[320], joined[340];
                    snprintf(joined, sizeof joined, "%s %s", items[i].name, items[i].sub);
                    hl_normalize_fa(joined, norm, sizeof norm);
                    if (q[0] && !strstr(norm, q)) continue;
                    char bal[64], label[380];
                    hl_format_money(bal, sizeof bal, items[i].balance);
                    if (A.picker_kind == 5)
                        snprintf(label, sizeof label, "%s — %s%s",
                                 items[i].name, items[i].sub,
                                 items[i].archived ? " · محافظت‌شده" : "");
                    else
                        snprintf(label, sizeof label, "%s — %s · مانده %s%s",
                                 items[i].name, items[i].sub, bal,
                                 items[i].archived ? " · بایگانی" : "");
                    char scope[64];
                    snprintf(scope, sizeof scope, "pick-%d-%lld", A.picker_kind,
                             (long long)items[i].id);
                    cui_push_id(ui, scope);
                    if (cui_button(ui, label, .variant = CUI_BUTTON_GHOST, .full_width = true))
                        picker_apply(items[i].id, items[i].name);
                    cui_pop_id(ui);
                }
                if (!n) text_r(ui, "رکوردی یافت نشد.", 13, C_MUTED, 0);
            }
        }
        cui_dialog_footer(ui) {
            cui_push_id(ui, "picker");
            if (cui_button(ui, "انصراف", .variant = CUI_BUTTON_OUTLINE))
                A.picker_kind = 0;
            cui_pop_id(ui);
        }
    }
    if (!open) A.picker_kind = 0;
}
static int picker_kind_for_field(const char *route, int field) {
    if (!strcmp(route, "payment-edit"))
        return field == 1 ? 1 : field == 3 ? 4 : field == 8 ? 5 : 0;
    if (!strcmp(route, "cash-transfer")) return field <= 1 ? 4 : 0;
    if (!strcmp(route, "expense-edit")) return field == 3 ? 4 : field == 5 ? 1 : 0;
    if (!strcmp(route, "cheque-edit")) return field == 1 ? 1 : 0;
    if (!strcmp(route, "stock-adjust") || !strcmp(route, "stock-count"))
        return field == 0 ? 2 : field == 1 ? 3 : 0;
    if (!strcmp(route, "stock-transfer"))
        return field == 0 ? 2 : field <= 2 ? 3 : 0;
    return 0;
}

static void form_view(cui_ctx *ui, const HlRoute *route) {
    form_init(route->id);
    const FormDef *f = form_def(route->id);
    if (!f) { text_r(ui, "فرمی برای این صفحه تعریف نشده است.", 13, C_MUTED, 0); return; }
    cui_box(ui, .dir = bp_stacked(ui) ? CUI_COLUMN : CUI_ROW,
            .width = CUI_FILL, .gap = 16, .direction = CUI_DIRECTION_RTL) {
        card_begin(ui, "form-main");
        section_title(ui, icon_for(route->icon), "اطلاعات اصلی");
        /* Fields: 2 columns, single column on small. */
        cui_box(ui, .dir = CUI_GRID, .columns = 2,
                .min_column_width = zpx(bp_small(ui) ? 600 : 260),
                .width = CUI_FILL, .gap = 14, .direction = CUI_DIRECTION_RTL) {
            for (int i = 0; i < f->n; i++) {
                cui_column(ui, .gap = 5, .direction = CUI_DIRECTION_RTL) {
                    text_r(ui, f->label[i], 12, C_MUTED, 0);
                    char id[64];
                    snprintf(id, sizeof id, "field-%s-%d", route->id, i);
                    int is_pw = strstr(f->label[i], "رمز") != NULL;
                    rtl_input(ui, id, A.form[i], sizeof A.form[i],
                              f->label[i], CUI_FILL, 40, 1, is_pw, 0);
                    int pk = picker_kind_for_field(route->id, i);
                    cui_push_id_int(ui, i);
                    if (pk && cui_button(ui, "انتخاب از فهرست…",
                                         .variant = CUI_BUTTON_GHOST, .size = CUI_SIZE_SM)) {
                        A.picker_kind = pk; A.picker_target = i;
                        A.picker_search[0] = 0;
                    }
                    cui_pop_id(ui);
                }
            }
        }
        cui_column(ui, .gap = 5, .direction = CUI_DIRECTION_RTL) {
            text_r(ui, "یادداشت", 12, C_MUTED, 0);
            static char note[256];
            rtl_input(ui, "form-note", note, sizeof note,
                      "توضیحات اختیاری", CUI_FILL, 64, 1, 0, 0);
        }
        if (!strcmp(route->id, "payment-edit")) {
            cui_box(ui, .dir = CUI_COLUMN, .width = CUI_FILL, .pad = 16,
                    .gap = 8, .bg = C_CANVAS, .border = 1,
                    .border_color = C_BORDER, .radius = 12,
                    .direction = CUI_DIRECTION_RTL) {
                section_title(ui, CUI_ICON_IMAGE, "اسکرین‌شات پرداخت (اختیاری)");
                text_r(ui, "اگر فاکتور مرتبط انتخاب شده باشد، پس از ثبت سند دریافت/پرداخت، تصویر به همان فاکتور اختصاص می‌یابد. PNG، JPEG یا WebP، حداکثر ۱۰ مگابایت.",
                       12, C_MUTED, 0);
                if (A.att_staged_path[0]) {
                    const char *base = A.att_staged_path;
                    for (const char *q = base; *q; q++)
                        if (*q == '/' || *q == '\\') base = q + 1;
                    char line[320];
                    snprintf(line, sizeof line, "تصویر انتخاب‌شده: %.200s", base);
                    text_r(ui, line, 12, C_TEXT, 0);
                }
                rtl_input(ui, "payment-att-caption", A.att_staged_caption,
                          sizeof A.att_staged_caption,
                          "توضیح اسکرین‌شات (اختیاری)", CUI_FILL, 36, 1, 0, 0);
                cui_row(ui, .width = CUI_FILL, .wrap = true, .gap = 10,
                        .direction = CUI_DIRECTION_RTL) {
                    cui_push_disabled(ui, !attachment_can_write());
                    if (cui_button(ui, "افزودن اسکرین‌شات پرداخت",
                                   .variant = CUI_BUTTON_OUTLINE,
                                   .icon = CUI_ICON_PLUS)) {
                        if (have_file_dialog()) {
                            char path[1024] = "";
                            cui_file_dialog_opts opts = {
                                .kind = CUI_FILE_OPEN,
                                .title = "افزودن اسکرین‌شات پرداخت",
                                .filter_name = "تصویر (PNG/JPEG/WebP)",
                                .filter = "png;jpg;jpeg;webp"};
                            if (cui_app_file_dialog(NULL, &opts, path,
                                                    sizeof path))
                                snprintf(A.att_staged_path,
                                         sizeof A.att_staged_path,
                                         "%s", path);
                        } else {
                            set_status_ok("انتخاب فایل در این سیستم در دسترس نیست (zenity یا kdialog لازم است).");
                        }
                    }
                    cui_pop_disabled(ui);
                    if (A.att_staged_path[0] &&
                        cui_button(ui, "حذف تصویر انتخاب‌شده",
                                   .variant = CUI_BUTTON_GHOST)) {
                        A.att_staged_path[0] = 0;
                        A.att_staged_caption[0] = 0;
                    }
                }
            }
        }
        if (!strcmp(route->id, "settings")) {
            cui_box(ui, .dir = CUI_COLUMN, .width = CUI_FILL, .pad = 16,
                    .gap = 8, .bg = C_CANVAS, .border = 1,
                    .border_color = C_BORDER, .radius = 12,
                    .direction = CUI_DIRECTION_RTL) {
                section_title(ui, CUI_ICON_WIFI, "شبکه");
                text_r(ui, "این سیستم را میزبان کنید یا به‌عنوان حسابدار به میزبان شبکه محلی وصل شوید؛ محدودیت مصنوعی برای تعداد حسابداران متصل وجود ندارد.",
                       12, C_MUTED, 0);
                if (cui_button(ui, "تنظیمات شبکه", .variant = CUI_BUTTON_OUTLINE,
                               .icon = CUI_ICON_WIFI))
                    go("networking");
            }
            cui_box(ui, .dir = CUI_COLUMN, .width = CUI_FILL, .pad = 16,
                    .gap = 8, .bg = C_CANVAS, .border = 1,
                    .border_color = C_BORDER, .radius = 12,
                    .direction = CUI_DIRECTION_RTL) {
                section_title(ui, CUI_ICON_SHIELD, "مجوز و اشتراک");
                text_r(ui, "کد Helium دوره آزمایشی ۱۴ روزه را پس از ثبت روی سرور فعال می‌کند؛ بدون مجوز معتبر برنامه فقط‌خواندنی است.",
                       12, C_MUTED, 0);
                if (cui_button(ui, "مجوز و اشتراک", .variant = CUI_BUTTON_OUTLINE,
                               .icon = CUI_ICON_SHIELD))
                    go("license");
            }
            if (cui_button(ui, "ظاهر برنامه (تم، رنگ، فونت…)", .variant = CUI_BUTTON_OUTLINE))
                go("appearance");
        }
        card_end(ui);
        cui_box(ui, .dir = CUI_COLUMN,
                .width = bp_stacked(ui) ? CUI_FILL : CUI_PX(320),
                .pad = hl_card_pad(resp_bp(ui)), .gap = 12,
                .bg = C_SURFACE, .border = 1, .border_color = C_BORDER,
                .radius = P_.radius + 4, .elevation = CUI_ELEVATION_RESTING,
                .direction = CUI_DIRECTION_RTL) {
            section_title(ui, CUI_ICON_CIRCLE_HELP, "راهنما");
            if (!strcmp(route->id,"stock-adjust"))
                text_r(ui, "تعدیل: تغییر دستی موجودی با دلیل و بهای واحد؛ سند تعدیل ثبت می‌شود.", 12, C_MUTED, 0);
            else if (!strcmp(route->id,"stock-count"))
                text_r(ui, "انبارگردانی: موجودی واقعی شمارش‌شده وارد می‌شود؛ اختلاف با موجودی دفتری سند می‌شود.", 12, C_MUTED, 0);
            else if (!strcmp(route->id,"stock-transfer"))
                text_r(ui, "انتقال: جابه‌جایی بین دو انبار؛ موجودی و ارزش کل تغییر نمی‌کند.", 12, C_MUTED, 0);
            cui_text(ui, "اطلاعات را بررسی کنید. ثبت نهایی از مسیر سرویس‌های هسته و با اعتبارسنجی حسابداری انجام می‌شود.",
                     .size = 13, .color = C_MUTED, .align = CUI_TEXT_RIGHT,
                     .direction = CUI_DIRECTION_RTL);
            cui_box(ui, .width = CUI_FILL, .pad = 12, .bg = C_SOFT, .radius = 8,
                    .direction = CUI_DIRECTION_RTL) {
                cui_text(ui, "فیلدهای مالی با اعتبارسنجی سمت هسته کنترل می‌شوند.",
                         .size = 12, .color = C_ACCENT, .align = CUI_TEXT_RIGHT,
                         .direction = CUI_DIRECTION_RTL);
            }
        }
    }
}

/* --- invoice editor --- */
static void invoice_init(const char *route) {
    static char last[48] = "";
    if (!strcmp(last, route)) return;
    snprintf(last, sizeof last, "%s", route);
    /* No predefined or first-record values: contact/warehouse/cash start
     * empty and are chosen explicitly with the pickers (or carried from a
     * record the user opened). */
    A.inv_contact[0] = 0;
    A.inv_warehouse[0] = 0;
    A.inv_cash[0] = 0;
    A.pick_contact_id = 0;
    A.pick_warehouse_id = 0;
    A.pick_cash_id = 0;
    if (A.sel_contact_id > 0) {
        hl_named cs[64]; int nc = 0;
        hl_list_contacts(A.db, cs, 64, &nc);
        for (int i = 0; i < nc; i++)
            if (cs[i].id == A.sel_contact_id) {
                A.pick_contact_id = cs[i].id;
                snprintf(A.inv_contact, sizeof A.inv_contact, "%s", cs[i].name);
            }
    }
    A.inv_number[0] = 0;
    today_iso(A.inv_date, sizeof A.inv_date);
    A.inv_original[0] = 0;
    if (!strcmp(route, "return-edit") && A.sel_document_id > 0) {
        hl_document_info info;
        if (hl_document_info_get(A.db, A.sel_document_id, &info) == HL_OK)
            snprintf(A.inv_original, sizeof A.inv_original, "%.31s", info.number);
    }
    default_assignee(A.inv_assignee, sizeof A.inv_assignee);
    A.inv_reason[0] = 0;
    snprintf(A.inv_method, sizeof A.inv_method, "نسیه");
    A.inv_due[0] = 0;
    snprintf(A.inv_paid, sizeof A.inv_paid, "0");
    snprintf(A.discount_pct, sizeof A.discount_pct, "0");
    snprintf(A.tax_pct, sizeof A.tax_pct, "0");
    A.line_count = 0; /* lines are added explicitly via the picker */
    if (A.line_count == 0) {
        A.line_count = 1;
        memset(&A.lines[0], 0, sizeof A.lines[0]);
        snprintf(A.lines[0].qty, sizeof A.lines[0].qty, "1");
        snprintf(A.lines[0].price, sizeof A.lines[0].price, "0");
        snprintf(A.lines[0].discount, sizeof A.lines[0].discount, "0");
    }
    /* Dev/screenshot presets (--discount-pct/--line-price). */
    extern char hl_shot_discount_pct[32], hl_shot_line_price[32],
        hl_shot_line_discount[32];
    if (hl_shot_discount_pct[0])
        snprintf(A.discount_pct, sizeof A.discount_pct, "%s",
                 hl_shot_discount_pct);
    if (hl_shot_line_price[0])
        snprintf(A.lines[0].price, sizeof A.lines[0].price, "%s",
                 hl_shot_line_price);
    if (hl_shot_line_discount[0])
        snprintf(A.lines[0].discount, sizeof A.lines[0].discount, "%s",
                 hl_shot_line_discount);
}
static int parse_line_discount_pct(int i, int *out_bps) {
    if (!A.lines[i].discount[0]) { *out_bps = 0; return 1; }
    return hl_parse_percent_bps(A.lines[i].discount, out_bps) == HL_OK;
}
/* Live editor totals, same order as core: gross -> item discounts ->
 * subtotal. Returns 0 if any line discount percent is invalid. */
static int invoice_totals(hl_money *gross, hl_money *item_discount,
                          hl_money *subtotal) {
    *gross = 0; *item_discount = 0; *subtotal = 0;
    int ok = 1;
    for (int i = 0; i < A.line_count; i++) {
        hl_money q = 0, p = 0, lt = 0, disc = 0;
        int bps = 0;
        if (!parse_line_discount_pct(i, &bps)) { ok = 0; bps = 0; }
        hl_parse_money(A.lines[i].qty, &q);
        hl_parse_money(A.lines[i].price, &p);
        hl_mul_qty_price(q * 1000, p, &lt);
        hl_discount_amount(lt, bps, &disc);
        *gross += lt;
        *item_discount += disc;
        *subtotal += lt - disc;
    }
    return ok;
}
static hl_money editor_line_net(int i) {
    hl_money q = 0, p = 0, lt = 0, disc = 0;
    int bps = 0;
    parse_line_discount_pct(i, &bps);
    hl_parse_money(A.lines[i].qty, &q);
    hl_parse_money(A.lines[i].price, &p);
    hl_mul_qty_price(q * 1000, p, &lt);
    hl_discount_amount(lt, bps, &disc);
    return lt - disc;
}
static void invoice_post(const HlRoute *route, int draft) {
    char role[32] = "";
    current_role(role, sizeof role);
    if (!strcmp(role, "viewer")) {
        set_status_ok("نقش مشاهده‌گر اجازه ثبت ندارد.");
        return;
    }
    hl_product_info prods[16]; int nprods = 0;
    hl_list_products(A.db, prods, 16, &nprods);
    if (!nprods) { set_status_ok("ابتدا کالا تعریف کنید."); return; }
    hl_line lines[8];
    for (int i = 0; i < A.line_count; i++) {
        hl_money q = 0, p = 0;
        int line_bps = 0;
        if (!parse_line_discount_pct(i, &line_bps)) {
            set_status_ok("درصد تخفیف هر قلم باید بین ۰ تا ۱۰۰ باشد.");
            return;
        }
        hl_parse_money(A.lines[i].qty, &q);
        hl_parse_money(A.lines[i].price, &p);
        int idx = A.lines[i].product_index % nprods;
        lines[i].product_id = A.lines[i].product_id ? A.lines[i].product_id
                                                    : prods[idx].id;
        lines[i].qty_milli = q * 1000;
        lines[i].unit_price = p;
        lines[i].discount_bps = line_bps;
    }
    int kind = !strcmp(route->id, "purchase-edit") ? HL_DOC_PURCHASE :
               !strcmp(route->id, "return-edit") ? HL_DOC_RETURN_SALE :
               !strcmp(route->id, "quotation") ? HL_DOC_QUOTATION : HL_DOC_SALE;
    char today[32]; today_iso(today, sizeof today);
    int discount_bps = 0, tax_bps = 0;
    hl_money paid = 0;
    if (!parse_discount_pct(&discount_bps)) {
        set_status_ok("درصد تخفیف باید بین ۰ تا ۱۰۰ باشد.");
        return;
    }
    if (A.tax_pct[0] &&
        hl_parse_percent_bps(A.tax_pct, &tax_bps) != HL_OK) {
        set_status_ok("درصد مالیات نامعتبر است.");
        return;
    }
    hl_parse_money(A.inv_paid, &paid);
    if (strstr(A.inv_method, "نسیه") || kind == HL_DOC_QUOTATION) paid = 0;
    int64_t original = 0;
    if (kind == HL_DOC_RETURN_SALE) {
        /* Source document chosen by number in the form; fall back to the
         * latest sale recorded by this UI. */
        if (A.inv_original[0])
            hl_find_document_by_number(A.db, A.inv_original, &original, NULL);
        if (!original) {
            char buf[32] = "";
            if (hl_get_setting(A.db, "latest_sale_id", buf, sizeof buf) == HL_OK)
                original = atoll(buf);
        }
        if (!original) {
            set_status_ok("شماره فاکتور مبدأ را وارد کنید.");
            return;
        }
    }
    hl_invoice inv = {.kind = kind,
        .contact_id = A.pick_contact_id,
        .warehouse_id = A.pick_warehouse_id,
        .date = strlen(A.inv_date) == 10 ? A.inv_date : today,
        .due_date = strlen(A.inv_due) == 10 ? A.inv_due : NULL,
        .discount_bps = discount_bps, .tax_bps = tax_bps,
        .paid_amount = draft ? 0 : paid,
        .cash_account_id = A.pick_cash_id,
        .original_document_id = original,
        .assigned_user_id = A.pick_assignee_id,
        .idempotency_key = A.inv_idem, .note = A.inv_note,
        .lines = lines, .line_count = A.line_count};
    make_idem_key(A.inv_idem, sizeof A.inv_idem, "gui-inv");
    int64_t doc = 0;
    int rc = draft ? hl_create_draft(A.db, &inv, &doc) : hl_post_invoice(A.db, &inv, &doc);
    if (rc == HL_OK || rc == HL_OK_DUPLICATE) {
        A.inv_idem[0] = 0;
        if (kind == HL_DOC_SALE && !draft) {
            char buf[32]; snprintf(buf, sizeof buf, "%lld", (long long)doc);
            hl_set_setting(A.db, "latest_sale_id", buf);
        }
        set_status_ok(draft ? "پیش‌نویس ذخیره شد؛ اثر مالی ندارد." : "سند ثبت قطعی شد.");
        go(kind == HL_DOC_PURCHASE ? "purchases" : kind == HL_DOC_RETURN_SALE ? "returns" : "sales");
    } else set_status_err();
}
static void field_box(cui_ctx *ui, const char *label, const char *id, char *buf, size_t cap) {
    cui_column(ui, .gap = 5, .direction = CUI_DIRECTION_RTL) {
        text_r(ui, label, 12, C_MUTED, 0);
        rtl_input(ui, id, buf, cap, label, CUI_FILL, 40, 1, 0, 0);
    }
}
/* --- barcode/QR scanning (invoice editor) -------------------------
 * Camera (Linux V4L2 / Windows Media Foundation) or image file
 * decoded locally with ZXing-C++
 * when built in; manual/USB-scanner entry always works. Each scan
 * adds one unit, merging into the existing line (price and per-item
 * discount of that line are kept). */
static double scan_now(void) {
#if defined(_WIN32)
    return (double)GetTickCount64() / 1000.0;
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
#endif
}
static void scan_stop_camera(void) {
    if (A.scan.cam) {
        hl_camera_stop(A.scan.cam);
        A.scan.cam = NULL;
    }
}
static void scan_close(cui_ctx *ui) {
    scan_stop_camera();
    if (ui && A.scan.tex) {
        cui_image_destroy(ui, A.scan.tex);
        A.scan.tex = 0;
        A.scan.tex_w = A.scan.tex_h = 0;
    }
    A.scan.open = 0;
    A.scan.unknown_code[0] = 0;
}
/* Add one unit of the product for `code`. Returns 1 when added. */
static int scan_add_code(const char *code, const char *format) {
    hl_product_info info;
    if (hl_product_by_barcode(A.db, code, &info) != HL_OK) {
        snprintf(A.scan.unknown_code, sizeof A.scan.unknown_code, "%s", code);
        snprintf(A.scan.status, sizeof A.scan.status,
                 "بارکد «%s» برای هیچ کالایی ثبت نشده است.", code);
        return 0;
    }
    A.scan.unknown_code[0] = 0;
    const char *route = ROUTES[A.route].id;
    hl_money price = !strcmp(route, "purchase-edit")
                         ? info.purchase_price : info.sale_price;
    char price_text[32];
    snprintf(price_text, sizeof price_text, "%lld", (long long)price);
    /* product_index is display-only; find it in the editor list. */
    hl_product_info prods[64]; int n = 0, idx = 0;
    hl_list_products(A.db, prods, 64, &n);
    for (int i = 0; i < n; i++) if (prods[i].id == info.id) idx = i;
    int existing = hl_editor_line_find(A.lines, A.line_count, info.id);
    /* A fresh editor has one empty placeholder line: reuse it. */
    int added;
    if (existing < 0 && A.line_count == 1 && !A.lines[0].product_id) {
        added = hl_editor_line_set_product(A.lines, &A.line_count, 0,
                                           info.id, idx, price_text);
        snprintf(A.lines[added].qty, sizeof A.lines[added].qty, "1");
    } else {
        added = hl_editor_line_add(A.lines, &A.line_count, 8, info.id,
                                   idx, 1, price_text);
    }
    if (added < 0) {
        snprintf(A.scan.status, sizeof A.scan.status,
                 "حداکثر ۸ ردیف قابل ثبت است.");
        return 0;
    }
    if (existing < 0) return_prefill_line_discount(added, info.id);
    A.dirty = 1;
    A.scan.added_count++;
    snprintf(A.scan.last_code, sizeof A.scan.last_code, "%s", code);
    snprintf(A.scan.last_format, sizeof A.scan.last_format, "%s",
             format ? format : "");
    snprintf(A.scan.last_product, sizeof A.scan.last_product, "%s",
             info.name);
    snprintf(A.scan.status, sizeof A.scan.status,
             "«%s» به فاکتور افزوده شد (تعداد ردیف: %s).",
             info.name, A.lines[added].qty);
    return 1;
}
static void scan_handle_decoded(const char *code, const char *format,
                                int from_camera) {
    double now = scan_now();
    if (from_camera && !strcmp(code, A.scan.last_seen_code) &&
        now - A.scan.last_seen_at < 1.2) {
        A.scan.last_seen_at = now; /* still in view: keep debouncing */
        return;
    }
    snprintf(A.scan.last_seen_code, sizeof A.scan.last_seen_code, "%s", code);
    A.scan.last_seen_at = now;
    scan_add_code(code, format);
}
static void scan_open(void) {
    char role[32] = "";
    current_role(role, sizeof role);
    if (!strcmp(role, "viewer")) {
        set_status_ok("نقش مشاهده‌گر اجازه ثبت ندارد.");
        return;
    }
    A.scan.open = 1;
    A.scan.manual[0] = 0;
    A.scan.unknown_code[0] = 0;
    A.scan.last_seen_code[0] = 0;
    A.scan.last_code[0] = 0;
    A.scan.last_format[0] = 0;
    A.scan.last_product[0] = 0;
    A.scan.added_count = 0;
    A.scan.have_frame = 0;
    A.scan.frame_seq = 0;
    A.scan.ndevices = hl_camera_list(A.scan.devices,
                                     A.scan.device_labels, 8);
    if (A.scan.device_idx >= A.scan.ndevices) A.scan.device_idx = 0;
    if (!hl_barcode_decoder_available()) {
        snprintf(A.scan.status, sizeof A.scan.status,
                 "رمزگشای بارکد (ZXing) در این ساخت فعال نیست؛ کد را دستی یا با اسکنر USB وارد کنید.");
        return;
    }
    if (!hl_camera_supported()) {
        snprintf(A.scan.status, sizeof A.scan.status,
                 "دوربین در این سیستم‌عامل پشتیبانی نمی‌شود؛ از تصویر یا ورود دستی استفاده کنید.");
        return;
    }
    char err[256] = "";
    const char *dev = A.scan.ndevices
                          ? A.scan.devices[A.scan.device_idx] : NULL;
    A.scan.cam = hl_camera_start(dev, err, sizeof err);
    if (A.scan.cam)
        snprintf(A.scan.status, sizeof A.scan.status,
                 "بارکد یا QR کالا را جلوی دوربین نگه دارید.");
    else
        snprintf(A.scan.status, sizeof A.scan.status, "%s", err);
}
static void scan_from_image_path(const char *path) {
    unsigned char *gray = NULL;
    int w = 0, h = 0;
    if (hl_barcode_load_image_gray(path, &gray, &w, &h) != HL_OK) {
        snprintf(A.scan.status, sizeof A.scan.status,
                 "خواندن تصویر ممکن نشد؛ فایل PNG یا JPEG انتخاب کنید.");
        return;
    }
    /* Show the image as the preview frame. */
    size_t need_rgba = (size_t)w * h * 4, need_gray = (size_t)w * h;
    if (A.scan.rgba_cap < need_rgba) {
        unsigned char *n = realloc(A.scan.rgba, need_rgba);
        if (n) { A.scan.rgba = n; A.scan.rgba_cap = need_rgba; }
    }
    if (A.scan.gray_cap < need_gray) {
        unsigned char *n = realloc(A.scan.gray, need_gray);
        if (n) { A.scan.gray = n; A.scan.gray_cap = need_gray; }
    }
    if (A.scan.rgba_cap >= need_rgba && A.scan.gray_cap >= need_gray) {
        memcpy(A.scan.gray, gray, need_gray);
        for (int i = 0; i < w * h; i++) {
            A.scan.rgba[i * 4] = A.scan.rgba[i * 4 + 1] =
                A.scan.rgba[i * 4 + 2] = gray[i];
            A.scan.rgba[i * 4 + 3] = 255;
        }
        A.scan.frame_w = w;
        A.scan.frame_h = h;
        A.scan.have_frame = 1;
        A.scan.frame_seq++;
    }
    char code[128] = "", format[32] = "";
    int rc = hl_barcode_decode_gray(gray, w, h, w, code, sizeof code,
                                    format, sizeof format);
    hl_barcode_image_free(gray);
    if (rc != HL_OK) {
        snprintf(A.scan.status, sizeof A.scan.status,
                 hl_barcode_decoder_available()
                     ? "در این تصویر بارکد یا QR خوانایی یافت نشد."
                     : "رمزگشای بارکد (ZXing) در این ساخت فعال نیست.");
        return;
    }
    scan_handle_decoded(code, format, 0);
}
static void scan_poll_camera(cui_ctx *ui) {
    if (!A.scan.cam) return;
    cui_request_wakeup(ui, 0.05f);
    int w = 0, h = 0;
    if (!hl_camera_latest(A.scan.cam, &A.scan.frame_seq, &A.scan.rgba,
                          &A.scan.rgba_cap, &A.scan.gray, &A.scan.gray_cap,
                          &w, &h))
        return;
    A.scan.frame_w = w;
    A.scan.frame_h = h;
    A.scan.have_frame = 1;
    double now = scan_now();
    if (now - A.scan.last_decode_at < 0.15) return;
    A.scan.last_decode_at = now;
    char code[128] = "", format[32] = "";
    if (hl_barcode_decode_gray(A.scan.gray, w, h, w, code, sizeof code,
                               format, sizeof format) == HL_OK)
        scan_handle_decoded(code, format, 1);
    char st[256] = "";
    hl_camera_status(A.scan.cam, st, sizeof st);
    if (st[0]) snprintf(A.scan.status, sizeof A.scan.status, "%s", st);
}
static void scan_view(cui_ctx *ui) {
    if (!A.scan.open) return;
    /* Dev/screenshot presets: decode a test image / unknown code. */
    if (!A.scan.preset_done &&
        (A.scan.preset_image[0] || A.scan.preset_code[0])) {
        A.scan.preset_done = 1;
        if (!strcmp(ROUTES[A.route].kind, "invoice"))
            invoice_init(ROUTES[A.route].id);
        if (A.scan.preset_image[0]) scan_from_image_path(A.scan.preset_image);
        else scan_add_code(A.scan.preset_code, "QRCode");
    }
    scan_poll_camera(ui);
    bool open = true;
    cui_dialog(ui, "اسکن بارکد / QR", &open, .width = dialog_w(ui, 560)) {
        /* Preview with guide frame. */
        cui_box(ui, .dir = CUI_COLUMN, .width = CUI_FILL, .pad = 10,
                .gap = 8, .bg = C_SOFT, .border = 2,
                .border_color = C_ACCENT, .radius = 12,
                .direction = CUI_DIRECTION_RTL) {
            if (A.scan.have_frame && A.scan.rgba) {
                if (!A.scan.tex || A.scan.tex_w != A.scan.frame_w ||
                    A.scan.tex_h != A.scan.frame_h) {
                    if (A.scan.tex) cui_image_destroy(ui, A.scan.tex);
                    A.scan.tex = cui_image_create(ui, A.scan.frame_w,
                                                  A.scan.frame_h,
                                                  A.scan.rgba);
                    A.scan.tex_w = A.scan.frame_w;
                    A.scan.tex_h = A.scan.frame_h;
                } else {
                    cui_image_update(ui, A.scan.tex, 0, 0, A.scan.frame_w,
                                     A.scan.frame_h, A.scan.rgba,
                                     A.scan.frame_w * 4);
                }
                if (A.scan.tex)
                    cui_image(ui, A.scan.tex, .width = CUI_FILL,
                              .height = CUI_PX(300), .radius = 8);
            } else {
                cui_box(ui, .dir = CUI_COLUMN, .width = CUI_FILL,
                        .min_height = 180, .align = CUI_ALIGN_CENTER,
                        .direction = CUI_DIRECTION_RTL) {
                    text_r(ui, !hl_barcode_decoder_available()
                                   ? "رمزگشای بارکد در این ساخت فعال نیست."
                                   : A.scan.cam
                                         ? "در انتظار تصویر دوربین…"
                                         : "دوربین فعال نیست؛ از تصویر یا ورود دستی استفاده کنید.",
                           13, C_MUTED, 0);
                }
            }
            text_r(ui, "کد را داخل کادر نگه دارید؛ هر اسکن یک عدد به ردیف کالا اضافه می‌کند.",
                   12, C_MUTED, 0);
        }
        if (A.scan.status[0])
            text_r(ui, A.scan.status, 13, C_TEXT, 0);
        if (A.scan.last_product[0]) {
            char line[320];
            snprintf(line, sizeof line, "آخرین کالا: %.140s (%.110s%s%.20s)",
                     A.scan.last_product, A.scan.last_code,
                     A.scan.last_format[0] ? " · " : "",
                     A.scan.last_format);
            text_r(ui, line, 12, C_MUTED, 0);
        }
        if (A.scan.unknown_code[0]) {
            cui_row(ui, .width = CUI_FILL, .wrap = true, .gap = 8,
                    .direction = CUI_DIRECTION_RTL) {
                if (cui_button(ui, "ساخت کالای جدید با این بارکد",
                               .variant = CUI_BUTTON_OUTLINE,
                               .icon = CUI_ICON_PLUS)) {
                    char code[128];
                    snprintf(code, sizeof code, "%s", A.scan.unknown_code);
                    snprintf(A.scan.return_route,
                             sizeof A.scan.return_route, "%s",
                             ROUTES[A.route].id);
                    snprintf(A.scan.return_code,
                             sizeof A.scan.return_code, "%s", code);
                    scan_close(ui);
                    for (int k = 0; k < 12; k++) A.form[k][0] = 0;
                    snprintf(A.form[2], sizeof A.form[2], "%s", code);
                    snprintf(A.form_route, sizeof A.form_route,
                             "product-edit");
                    A.sel_product_id = 0;
                    go("product-edit");
                    return;
                }
                if (cui_button(ui, "اختصاص به کالای موجود…",
                               .variant = CUI_BUTTON_GHOST)) {
                    A.picker_kind = 2;
                    A.picker_target = -3; /* assign barcode, then add */
                    A.picker_search[0] = 0;
                }
            }
        }
        if (A.scan.ndevices > 1) {
            cui_row(ui, .width = CUI_FILL, .wrap = true, .gap = 8,
                    .align = CUI_ALIGN_CENTER,
                    .direction = CUI_DIRECTION_RTL) {
                text_r(ui, "دوربین:", 12, C_MUTED, 0);
                for (int i = 0; i < A.scan.ndevices; i++) {
                    char scope[64];
                    snprintf(scope, sizeof scope, "scan-dev-%d", i);
                    cui_push_id(ui, scope);
                    if (cui_button(ui, A.scan.device_labels[i],
                                   .variant = i == A.scan.device_idx
                                                  ? CUI_BUTTON_PRIMARY
                                                  : CUI_BUTTON_GHOST,
                                   .size = CUI_SIZE_SM) &&
                        i != A.scan.device_idx) {
                        A.scan.device_idx = i;
                        scan_stop_camera();
                        char err[256] = "";
                        A.scan.cam = hl_camera_start(A.scan.devices[i],
                                                     err, sizeof err);
                        A.scan.have_frame = 0;
                        A.scan.frame_seq = 0;
                        if (!A.scan.cam)
                            snprintf(A.scan.status,
                                     sizeof A.scan.status, "%s", err);
                    }
                    cui_pop_id(ui);
                }
            }
        }
        /* Manual / USB scanner wedge entry. */
        cui_row(ui, .width = CUI_FILL, .gap = 8, .align = CUI_ALIGN_CENTER,
                .direction = CUI_DIRECTION_RTL) {
            rtl_input(ui, "scan-manual", A.scan.manual,
                      sizeof A.scan.manual, "بارکد یا کد کالا…",
                      CUI_FILL, 40, 0, 0, 0);
            if (cui_button(ui, "افزودن", .variant = CUI_BUTTON_PRIMARY) &&
                A.scan.manual[0]) {
                scan_handle_decoded(A.scan.manual, "", 0);
                A.scan.manual[0] = 0;
                snprintf(A.focus_id, sizeof A.focus_id, "scan-manual");
            }
        }
        if (A.enter_pressed && A.scan.manual[0]) {
            A.enter_pressed = 0;
            scan_handle_decoded(A.scan.manual, "", 0);
            A.scan.manual[0] = 0;
            snprintf(A.focus_id, sizeof A.focus_id, "scan-manual");
            A.cursor = 0;
        }
        cui_dialog_footer(ui) {
            if (cui_button(ui, "افزودن از تصویر…",
                           .variant = CUI_BUTTON_OUTLINE,
                           .icon = CUI_ICON_IMAGE)) {
                if (have_file_dialog()) {
                    char path[1024] = "";
                    cui_file_dialog_opts opts = {
                        .kind = CUI_FILE_OPEN,
                        .title = "افزودن از تصویر بارکد",
                        .filter_name = "تصویر (PNG/JPEG)",
                        .filter = "png;jpg;jpeg"};
                    if (cui_app_file_dialog(NULL, &opts, path, sizeof path))
                        scan_from_image_path(path);
                } else {
                    snprintf(A.scan.status, sizeof A.scan.status,
                             "انتخاب فایل در این سیستم در دسترس نیست (zenity یا kdialog لازم است).");
                }
            }
            if (cui_button(ui, "بستن", .variant = CUI_BUTTON_PRIMARY))
                scan_close(ui);
        }
    }
    if (!open) scan_close(ui);
}

static void invoice_view(cui_ctx *ui, const HlRoute *route) {
    invoice_init(route->id);
    int is_return = !strcmp(route->id, "return-edit");
    int is_purchase = !strcmp(route->id, "purchase-edit");
    cui_box(ui, .width = CUI_FILL, .pad = 14, .bg = C_SOFT, .radius = 8,
            .direction = CUI_DIRECTION_RTL) {
        text_r(ui, is_return ? "مرجوعی مستقل است؛ مقدار قابل برگشت از سند اصلی کنترل می‌شود."
                             : "پیش‌نویس تا ثبت قطعی هیچ اثر مالی یا انبار ندارد.",
               13, C_ACCENT, 0);
    }
    card_begin(ui, "inv-head");
    cui_box(ui, .dir = CUI_GRID, .columns = 2,
            .min_column_width = zpx(bp_small(ui) ? 600 : 260),
            .width = CUI_FILL, .gap = 14, .direction = CUI_DIRECTION_RTL) {
        cui_column(ui, .gap = 5, .direction = CUI_DIRECTION_RTL) {
            field_box(ui, is_purchase ? "تأمین‌کننده" : "مشتری", "inv-contact", A.inv_contact, sizeof A.inv_contact);
            if (cui_button(ui, "انتخاب شخص…", .variant = CUI_BUTTON_GHOST, .size = CUI_SIZE_SM)) {
                A.picker_kind = 1; A.picker_target = -1; A.picker_search[0] = 0;
            }
        }
        field_box(ui, "شماره سند", "inv-number", A.inv_number, sizeof A.inv_number);
        field_box(ui, "تاریخ", "inv-date", A.inv_date, sizeof A.inv_date);
        cui_column(ui, .gap = 5, .direction = CUI_DIRECTION_RTL) {
            field_box(ui, "انبار", "inv-warehouse", A.inv_warehouse, sizeof A.inv_warehouse);
            if (cui_button(ui, "انتخاب انبار…", .variant = CUI_BUTTON_GHOST, .size = CUI_SIZE_SM)) {
                A.picker_kind = 3; A.picker_target = -1; A.picker_search[0] = 0;
            }
        }
        cui_column(ui, .gap = 5, .direction = CUI_DIRECTION_RTL) {
            field_box(ui, "مسئول سند", "inv-assignee", A.inv_assignee,
                      sizeof A.inv_assignee);
            if (cui_button(ui, "انتخاب مسئول…", .variant = CUI_BUTTON_GHOST,
                           .size = CUI_SIZE_SM)) {
                A.picker_kind = 5; A.picker_target = -1; A.picker_search[0] = 0;
            }
        }
        if (is_return) {
            field_box(ui, "فاکتور مبدأ", "inv-original", A.inv_original, sizeof A.inv_original);
            field_box(ui, "علت", "inv-reason", A.inv_reason, sizeof A.inv_reason);
        }
    }
    card_end(ui);
    hl_product_info prods[16]; int nprods = 0;
    hl_list_products(A.db, prods, 16, &nprods);
    card_begin(ui, "inv-lines");
    cui_row(ui, .width = CUI_FILL, .align = CUI_ALIGN_CENTER, .direction = CUI_DIRECTION_RTL) {
        section_title(ui, CUI_ICON_BOX, "اقلام سند");
        cui_spacer(ui);
        if (cui_button(ui, "اسکن بارکد", .variant = CUI_BUTTON_OUTLINE,
                       .icon = CUI_ICON_CAMERA))
            scan_open();
        if (cui_button(ui, "افزودن ردیف", .variant = CUI_BUTTON_OUTLINE, .icon = CUI_ICON_PLUS)) {
            if (!nprods) set_status_ok("ابتدا کالا تعریف کنید.");
            else {
                /* Pick the product to add; if it is already in the lines
                 * its quantity increases instead of a duplicate row. */
                A.picker_kind = 2; A.picker_target = -2; A.picker_search[0] = 0;
            }
        }
    }
    if (!bp_stacked(ui))
    cui_box(ui, .dir = CUI_ROW, .width = CUI_FILL, .pad_x = 12, .pad_y = 10, .gap = 8,
            .bg = C_SOFT, .radius = 12,
            .direction = CUI_DIRECTION_RTL) {
        const char *heads[6] = {"کالا", "موجودی / قابل برگشت", "تعداد",
                                "قیمت واحد (تومان)", "تخفیف ٪", "جمع خالص"};
        for (int c = 0; c < 6; c++)
            cui_box(ui, .width = CUI_FILL, .direction = CUI_DIRECTION_RTL) { cell_text(ui, heads[c], 1); }
    }
    for (int i = 0; i < A.line_count; i++) {
        int idx = nprods ? A.lines[i].product_index % nprods : 0;
        /* Per-line scope: product-name and حذف ردیف labels repeat per row. */
        cui_push_id_int(ui, i);
        if (bp_stacked(ui)) {
            /* Stacked line: product/remove, qty+price, stock+total. */
            cui_box(ui, .dir = CUI_COLUMN, .width = CUI_FILL,
                    .pad_x = 12, .pad_y = 10, .gap = 8,
                    .direction = CUI_DIRECTION_RTL) {
                cui_row(ui, .width = CUI_FILL, .wrap = true, .gap = 8,
                        .align = CUI_ALIGN_CENTER, .direction = CUI_DIRECTION_RTL) {
                    if (cui_button(ui, nprods ? prods[idx].name : "انتخاب کالا…",
                                   .variant = CUI_BUTTON_GHOST, .size = CUI_SIZE_SM)) {
                        A.picker_kind = 2; A.picker_target = 100 + i;
                        A.picker_search[0] = 0;
                    }
                    cui_spacer(ui);
                    if (A.line_count > 1 &&
                        cui_button(ui, "حذف ردیف", .variant = CUI_BUTTON_GHOST, .size = CUI_SIZE_SM))
                        hl_editor_line_remove(A.lines, &A.line_count, i);
                }
                cui_box(ui, .dir = CUI_GRID, .columns = 2,
                        .min_column_width = zpx(150),
                        .width = CUI_FILL, .gap = 10, .direction = CUI_DIRECTION_RTL) {
                    cui_column(ui, .gap = 4, .direction = CUI_DIRECTION_RTL) {
                        text_r(ui, "تعداد", 11, C_MUTED, 0);
                        char id[32]; snprintf(id, sizeof id, "qty-%d", i);
                        rtl_input(ui, id, A.lines[i].qty, sizeof A.lines[i].qty, "", CUI_FILL, 40, 0, 0, 0);
                    }
                    cui_column(ui, .gap = 4, .direction = CUI_DIRECTION_RTL) {
                        text_r(ui, "قیمت واحد (تومان)", 11, C_MUTED, 0);
                        char id[32]; snprintf(id, sizeof id, "price-%d", i);
                        rtl_input(ui, id, A.lines[i].price, sizeof A.lines[i].price, "", CUI_FILL, 40, 0, 0, 0);
                    }
                    cui_column(ui, .gap = 4, .direction = CUI_DIRECTION_RTL) {
                        text_r(ui, "تخفیف ٪", 11, C_MUTED, 0);
                        char id[32]; snprintf(id, sizeof id, "line-discount-%d", i);
                        rtl_input(ui, id, A.lines[i].discount,
                                  sizeof A.lines[i].discount, "۰", CUI_FILL, 40, 0, 0, 0);
                    }
                }
                cui_row(ui, .width = CUI_FILL, .wrap = true, .gap = 8,
                        .direction = CUI_DIRECTION_RTL) {
                    char buf[128], line[220];
                    hl_format_qty(buf, sizeof buf, nprods ? prods[idx].stock_milli : 0);
                    snprintf(line, sizeof line, "موجودی: %s", buf);
                    text_r(ui, line, 12, C_MUTED, 0);
                    cui_spacer(ui);
                    hl_format_money(buf, sizeof buf, editor_line_net(i));
                    snprintf(line, sizeof line, "جمع خالص: %s تومان", buf);
                    text_r(ui, line, 13, C_TEXT, 1);
                }
            }
            cui_separator(ui);
            cui_pop_id(ui);
            continue;
        }
        cui_box(ui, .dir = CUI_ROW, .width = CUI_FILL, .min_height = 56,
                .pad_x = 12, .pad_y = 8, .gap = 8, .align = CUI_ALIGN_CENTER,
                .direction = CUI_DIRECTION_RTL) {
            cui_box(ui, .width = CUI_FILL, .direction = CUI_DIRECTION_RTL) {
                if (cui_button(ui, nprods ? prods[idx].name : "انتخاب کالا…",
                               .variant = CUI_BUTTON_GHOST, .size = CUI_SIZE_SM)) {
                    A.picker_kind = 2; A.picker_target = 100 + i;
                    A.picker_search[0] = 0;
                }
                if (A.line_count > 1 &&
                    cui_button(ui, "حذف ردیف", .variant = CUI_BUTTON_GHOST, .size = CUI_SIZE_SM))
                    hl_editor_line_remove(A.lines, &A.line_count, i);
            }
            cui_box(ui, .width = CUI_FILL, .direction = CUI_DIRECTION_RTL) {
                char buf[64];
                hl_format_qty(buf, sizeof buf, nprods ? prods[idx].stock_milli : 0);
                cell_text(ui, buf, 0);
            }
            cui_box(ui, .width = CUI_FILL) {
                char id[32]; snprintf(id, sizeof id, "qty-%d", i);
                rtl_input(ui, id, A.lines[i].qty, sizeof A.lines[i].qty, "", CUI_FILL, 40, 0, 0, 0);
            }
            cui_box(ui, .width = CUI_FILL) {
                char id[32]; snprintf(id, sizeof id, "price-%d", i);
                rtl_input(ui, id, A.lines[i].price, sizeof A.lines[i].price, "", CUI_FILL, 40, 0, 0, 0);
            }
            cui_box(ui, .width = CUI_FILL) {
                char id[32]; snprintf(id, sizeof id, "line-discount-%d", i);
                rtl_input(ui, id, A.lines[i].discount,
                          sizeof A.lines[i].discount, "۰", CUI_FILL, 40, 0, 0, 0);
            }
            cui_box(ui, .width = CUI_FILL, .direction = CUI_DIRECTION_RTL) {
                char buf[128];
                hl_format_money(buf, sizeof buf, editor_line_net(i));
                cell_text(ui, buf, 0);
            }
        }
        cui_separator(ui);
        cui_pop_id(ui);
    }
    card_end(ui);
    hl_money gross = 0, item_discount = 0, sub = 0;
    int line_discount_ok = invoice_totals(&gross, &item_discount, &sub);
    int discount_bps = 0, tax_bps = 0;
    int discount_ok = parse_discount_pct(&discount_bps);
    if (A.tax_pct[0]) hl_parse_percent_bps(A.tax_pct, &tax_bps);
    hl_money discount = 0;
    if (discount_ok) hl_discount_amount(sub, discount_bps, &discount);
    hl_money net = sub - discount;
    hl_money tax = net / 10000 * tax_bps + (net % 10000) * tax_bps / 10000;
    cui_box(ui, .dir = bp_stacked(ui) ? CUI_COLUMN : CUI_ROW,
            .width = CUI_FILL, .gap = 16, .direction = CUI_DIRECTION_RTL) {
        cui_box(ui, .dir = CUI_COLUMN,
                .width = bp_stacked(ui) ? CUI_FILL : CUI_GROW(2),
                .pad = hl_card_pad(resp_bp(ui)), .gap = 12,
                .bg = C_SURFACE, .border = 1, .border_color = C_BORDER,
                .radius = P_.radius + 4, .elevation = CUI_ELEVATION_RESTING,
                .direction = CUI_DIRECTION_RTL) {
            int is_quote = !strcmp(route->id, "quotation");
            section_title(ui, CUI_ICON_WALLET, is_quote ? "اعتبار و توضیحات" : "تسویه و توضیحات");
            if (is_quote)
                text_r(ui, "پیش‌فاکتور اثر مالی یا انبار ندارد و قابل تسویه نیست.", 12, C_MUTED, 0);
            cui_box(ui, .dir = CUI_GRID, .columns = 2,
                    .min_column_width = zpx(bp_small(ui) ? 600 : 240),
                    .width = CUI_FILL, .gap = 14, .direction = CUI_DIRECTION_RTL) {
              if (is_quote) {
                field_box(ui, "اعتبار تا", "inv-due", A.inv_due, sizeof A.inv_due);
              } else {
                field_box(ui, "روش", "inv-method", A.inv_method, sizeof A.inv_method);
                cui_column(ui, .gap = 5, .direction = CUI_DIRECTION_RTL) {
                    field_box(ui, "حساب", "inv-cash", A.inv_cash, sizeof A.inv_cash);
                    if (cui_button(ui, "انتخاب حساب…", .variant = CUI_BUTTON_GHOST, .size = CUI_SIZE_SM)) {
                        A.picker_kind = 4; A.picker_target = -1; A.picker_search[0] = 0;
                    }
                }
                field_box(ui, "سررسید", "inv-due", A.inv_due, sizeof A.inv_due);
                field_box(ui, "مبلغ پرداخت / دریافت", "inv-paid", A.inv_paid, sizeof A.inv_paid);
              }
            }
            cui_column(ui, .gap = 5, .direction = CUI_DIRECTION_RTL) {
                text_r(ui, "توضیحات", 12, C_MUTED, 0);
                rtl_input(ui, "inv-note", A.inv_note, sizeof A.inv_note,
                          "", CUI_FILL, 64, 1, 0, 0);
            }
        }
        cui_box(ui, .dir = CUI_COLUMN,
                .width = bp_stacked(ui) ? CUI_FILL : CUI_GROW(1),
                .pad = hl_card_pad(resp_bp(ui)), .gap = 12,
                .bg = C_SURFACE, .border = 1, .border_color = C_BORDER,
                .radius = P_.radius + 4, .elevation = CUI_ELEVATION_RESTING,
                .direction = CUI_DIRECTION_RTL) {
            section_title(ui, CUI_ICON_WALLET, "خلاصه مبلغ");
            char buf[128];
            cui_row(ui, .width = CUI_FILL, .direction = CUI_DIRECTION_RTL) {
                text_r(ui, "جمع اقلام (بدون تخفیف قلم)", 13, C_TEXT, 0);
                cui_spacer(ui);
                hl_format_money(buf, sizeof buf, gross);
                text_r(ui, buf, 13, C_TEXT, 1);
            }
            cui_row(ui, .width = CUI_FILL, .direction = CUI_DIRECTION_RTL) {
                text_r(ui, "مجموع تخفیف اقلام", 13, C_TEXT, 0); cui_spacer(ui);
                hl_format_money(buf, sizeof buf, item_discount);
                text_r(ui, buf, 13, C_TEXT, 1);
            }
            if (!line_discount_ok)
                text_r(ui, "درصد تخفیف هر قلم باید بین ۰ تا ۱۰۰ باشد.",
                       12, C_MUTED, 0);
            cui_row(ui, .width = CUI_FILL, .direction = CUI_DIRECTION_RTL) {
                text_r(ui, "جمع پس از تخفیف اقلام", 13, C_TEXT, 0);
                cui_spacer(ui);
                hl_format_money(buf, sizeof buf, sub);
                text_r(ui, buf, 13, C_TEXT, 1);
            }
            cui_separator(ui);
            cui_row(ui, .width = CUI_FILL, .align = CUI_ALIGN_CENTER, .direction = CUI_DIRECTION_RTL) {
                text_r(ui, "تخفیف کل فاکتور ٪", 13, C_TEXT, 0); cui_spacer(ui);
                rtl_input(ui, "inv-discount-pct", A.discount_pct,
                          sizeof A.discount_pct, "۰", CUI_PX(90), 40, 0, 0, 0);
            }
            if (!discount_ok)
                text_r(ui, "درصد تخفیف نامعتبر است (۰ تا ۱۰۰).", 12, C_MUTED, 0);
            cui_row(ui, .width = CUI_FILL, .direction = CUI_DIRECTION_RTL) {
                char pct[48], label[96];
                hl_format_percent_bps(pct, sizeof pct, discount_bps);
                snprintf(label, sizeof label, "مبلغ تخفیف کل (%s)", pct);
                text_r(ui, label, 13, C_TEXT, 0); cui_spacer(ui);
                hl_format_money(buf, sizeof buf, discount);
                text_r(ui, buf, 13, C_TEXT, 1);
            }
            cui_separator(ui);
            cui_row(ui, .width = CUI_FILL, .align = CUI_ALIGN_CENTER, .direction = CUI_DIRECTION_RTL) {
                text_r(ui, "مالیات ٪ (پس از تخفیف‌ها)", 13, C_TEXT, 0);
                cui_spacer(ui);
                rtl_input(ui, "inv-tax", A.tax_pct, sizeof A.tax_pct, "", CUI_PX(90), 40, 0, 0, 0);
            }
            cui_separator(ui);
            cui_row(ui, .width = CUI_FILL, .direction = CUI_DIRECTION_RTL) {
                text_r(ui, "مبلغ نهایی", 14, C_TEXT, 1); cui_spacer(ui);
                hl_format_money(buf, sizeof buf, net + tax);
                cui_text(ui, buf, .size = 16, .color = C_ACCENT, .font = CUI_FONT_MEDIUM,
                         .align = CUI_TEXT_RIGHT, .direction = CUI_DIRECTION_RTL);
            }
        }
    }
}


/* --- scoped contact dossier + document detail --- */
static void render_grid(cui_ctx *ui, hl_table *t, const char *const *heads,
                        int nheads, const char *key) {
    HlBreakpoint bp = resp_bp(ui);
    if (nheads - hl_visible_col_count(key, nheads, bp) > 0)
        text_r(ui, "در این اندازه برخی ستون‌ها پنهان‌اند.", 11, C_MUTED, 0);
    cui_box(ui, .dir = CUI_ROW, .width = CUI_FILL, .pad_x = 12, .pad_y = 10,
            .gap = 8, .bg = C_SOFT, .radius = 12,
            .direction = CUI_DIRECTION_RTL) {
        for (int c = 0; c < nheads; c++) {
            if (!hl_col_visible(key, c, nheads, bp)) continue;
            cui_box(ui, .width = CUI_FILL, .direction = CUI_DIRECTION_RTL) {
                cell_text(ui, heads[c], 1);
            }
        }
    }
    for (int r = 0; r < t->rows; r++) {
        cui_box(ui, .dir = CUI_ROW, .width = CUI_FILL,
                .min_height = 44, .pad_x = 12, .pad_y = 8, .gap = 8,
                .align = CUI_ALIGN_CENTER,
                .bg = P_.zebra && r % 2 ? cui_mix(C_SURFACE, C_CANVAS, 0.55f)
                                        : C_SURFACE,
                .direction = CUI_DIRECTION_RTL) {
            for (int c = 0; c < t->cols && c < nheads; c++) {
                if (!hl_col_visible(key, c, nheads, bp)) continue;
                cui_box(ui, .width = CUI_FILL, .direction = CUI_DIRECTION_RTL) {
                    cell_text(ui, t->cells[r * t->cols + c], 0);
                }
            }
        }
        cui_separator(ui);
    }
    if (!t->rows) text_r(ui, "ردیفی یافت نشد.", 13, C_MUTED, 0);
}
/* --- payment screenshot attachments (buyer profile + invoice) --- */
static const char *doc_kind_fa(int kind);
static const char *doc_status_fa(const char *status);
static void profile_stat(cui_ctx *ui, const char *label, hl_money value,
                         int money);
static int attachment_can_write(void) {
    char role[32] = "";
    current_role(role, sizeof role);
    if (!strcmp(role, "viewer")) return 0;
    if (A.lic.loaded && !A.lic.status.can_write) return 0;
    return 1;
}
static int read_file_bytes_ui(const char *path, unsigned char **out,
                              size_t *size) {
    *out = NULL; *size = 0;
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n <= 0) { fclose(f); return -1; }
    if (n > HL_ATTACHMENT_MAX_BYTES) { fclose(f); return -2; }
    unsigned char *buf = malloc((size_t)n);
    if (!buf) { fclose(f); return -1; }
    if (fread(buf, 1, (size_t)n, f) != (size_t)n) {
        free(buf); fclose(f); return -1;
    }
    fclose(f);
    *out = buf; *size = (size_t)n;
    return 0;
}
static int attachment_add_from_path(int64_t document_id,
                                    int64_t payment_document_id,
                                    const char *path, const char *caption) {
    unsigned char *data = NULL;
    size_t size = 0;
    int frc = read_file_bytes_ui(path, &data, &size);
    if (frc == -2) {
        set_status_ok("خطا: حجم اسکرین‌شات پرداخت بیش از ۱۰ مگابایت است.");
        return 0;
    }
    if (frc != 0) {
        set_status_ok("خطا: خواندن فایل اسکرین‌شات پرداخت ممکن نشد.");
        return 0;
    }
    int64_t assigned = 0;
    hl_current_user_id(A.db, &assigned);
    int64_t att_id = 0;
    int rc = hl_attachment_add(A.db, document_id, payment_document_id, path,
                               data, size, caption, assigned, &att_id);
    free(data);
    if (rc != HL_OK) { set_status_err(); return 0; }
    set_status_ok("اسکرین‌شات پرداخت به فاکتور اختصاص یافت.");
    return 1;
}
static void attachment_pick_and_add(int64_t document_id) {
    if (!attachment_can_write()) {
        set_status_ok("نقش یا مجوز شما اجازه افزودن اسکرین‌شات پرداخت را ندارد؛ مشاهده ممکن است.");
        return;
    }
    char path[1024] = "";
    if (have_file_dialog()) {
        cui_file_dialog_opts opts = {.kind = CUI_FILE_OPEN,
            .title = "افزودن اسکرین‌شات پرداخت",
            .filter_name = "تصویر (PNG/JPEG/WebP)",
            .filter = "png;jpg;jpeg;webp"};
        if (!cui_app_file_dialog(NULL, &opts, path, sizeof path))
            return; /* user cancelled */
    } else {
        set_status_ok("انتخاب فایل در این سیستم در دسترس نیست (zenity یا kdialog لازم است).");
        return;
    }
    if (attachment_add_from_path(document_id, 0, path, A.att_caption))
        A.att_caption[0] = 0;
}
static cui_texture attachment_texture(cui_ctx *ui,
                                      const hl_attachment_info *info,
                                      int *w, int *h, int *failed) {
    *w = 0; *h = 0; *failed = 0;
    for (int i = 0; i < 64; i++) {
        if (A.att_tex[i].id == info->id &&
            !strcmp(A.att_tex[i].sha, info->sha256)) {
            *w = A.att_tex[i].w; *h = A.att_tex[i].h;
            *failed = A.att_tex[i].failed;
            return A.att_tex[i].tex;
        }
    }
    int slot = A.att_tex_next;
    A.att_tex_next = (A.att_tex_next + 1) % 64;
    if (A.att_tex[slot].tex) cui_image_destroy(ui, A.att_tex[slot].tex);
    memset(&A.att_tex[slot], 0, sizeof A.att_tex[slot]);
    A.att_tex[slot].id = info->id;
    snprintf(A.att_tex[slot].sha, sizeof A.att_tex[slot].sha, "%s",
             info->sha256);
    if (!strcmp(info->mime, "image/webp")) {
        /* CUI/stb_image cannot decode WebP: bytes stay stored and
         * downloadable via core/network; GUI shows a placeholder. */
        A.att_tex[slot].failed = 2;
        *failed = 2;
        return 0;
    }
    unsigned char *data = NULL;
    size_t size = 0;
    if (hl_attachment_get(A.db, info->id, NULL, &data, &size) != HL_OK) {
        A.att_tex[slot].failed = 1;
        *failed = 1;
        return 0;
    }
    char path[1024];
    FILE *f = hl_plat_temp_file("helium-att", path, sizeof path);
    if (f) {
        fwrite(data, 1, size, f);
        fclose(f);
        int iw = 0, ih = 0;
        A.att_tex[slot].tex = cui_image_load(ui, path, &iw, &ih);
        A.att_tex[slot].w = iw;
        A.att_tex[slot].h = ih;
        hl_plat_remove(path);
    }
    hl_attachment_free(data);
    if (!A.att_tex[slot].tex) A.att_tex[slot].failed = 1;
    *w = A.att_tex[slot].w; *h = A.att_tex[slot].h;
    *failed = A.att_tex[slot].failed;
    return A.att_tex[slot].tex;
}
static void attachment_strip(cui_ctx *ui, int64_t document_id,
                             const char *scope_prefix) {
    hl_attachment_info items[32];
    int n = 0;
    if (hl_attachment_list(A.db, document_id, items, 32, &n) != HL_OK)
        n = 0;
    cui_box(ui, .dir = CUI_COLUMN, .width = CUI_FILL, .gap = 8,
            .direction = CUI_DIRECTION_RTL) {
        cui_row(ui, .width = CUI_FILL, .wrap = true, .gap = 10,
                .align = CUI_ALIGN_CENTER, .direction = CUI_DIRECTION_RTL) {
            text_r(ui, "اسکرین‌شات‌های پرداخت", 13, C_TEXT, 1);
            if (n) {
                char cnt[64], num[32];
                hl_format_money(num, sizeof num, n);
                snprintf(cnt, sizeof cnt, "%s تصویر", num);
                text_r(ui, cnt, 12, C_MUTED, 0);
            }
            cui_spacer(ui);
            char scope[96];
            snprintf(scope, sizeof scope, "%s-add-%lld", scope_prefix,
                     (long long)document_id);
            cui_push_id(ui, scope);
            cui_push_disabled(ui, !attachment_can_write());
            if (cui_button(ui, "افزودن اسکرین‌شات پرداخت",
                           .variant = CUI_BUTTON_OUTLINE,
                           .size = CUI_SIZE_SM, .icon = CUI_ICON_PLUS))
                attachment_pick_and_add(document_id);
            cui_pop_disabled(ui);
            cui_pop_id(ui);
        }
        if (attachment_can_write()) {
            char cap_id[96];
            snprintf(cap_id, sizeof cap_id, "%s-caption-%lld", scope_prefix,
                     (long long)document_id);
            rtl_input(ui, cap_id, A.att_caption, sizeof A.att_caption,
                      "توضیح اسکرین‌شات بعدی (اختیاری)",
                      bp_small(ui) ? CUI_FILL : CUI_PX(320), 36, 1, 0, 0);
        }
        if (!n) {
            text_r(ui, "اسکرین‌شات پرداختی برای این فاکتور ثبت نشده است.",
                   12, C_MUTED, 0);
        } else {
            cui_row(ui, .width = CUI_FILL, .wrap = true, .gap = 12,
                    .direction = CUI_DIRECTION_RTL) {
                for (int i = 0; i < n; i++) {
                    const hl_attachment_info *a = &items[i];
                    char scope[96];
                    snprintf(scope, sizeof scope, "%s-att-%lld", scope_prefix,
                             (long long)a->id);
                    cui_push_id(ui, scope);
                    cui_box(ui, .dir = CUI_COLUMN,
                            .width = CUI_PX(zpx_min(168, 140)), .pad = 8,
                            .gap = 6, .bg = C_SURFACE, .border = 1,
                            .border_color = C_BORDER, .radius = 10,
                            .direction = CUI_DIRECTION_RTL) {
                        int iw = 0, ih = 0, failed = 0;
                        cui_texture tex = attachment_texture(ui, a, &iw, &ih,
                                                             &failed);
                        if (tex) {
                            cui_image(ui, tex,
                                      .width = CUI_FILL,
                                      .height = CUI_PX(zpx_min(96, 80)),
                                      .radius = 6);
                        } else {
                            cui_box(ui, .width = CUI_FILL,
                                    .height = CUI_PX(zpx_min(96, 80)),
                                    .pad = 8, .bg = C_SOFT, .radius = 6,
                                    .direction = CUI_DIRECTION_RTL) {
                                text_r(ui, failed == 2
                                           ? "WebP ذخیره شده است؛ پیش‌نمایش در این نسخه پشتیبانی نمی‌شود."
                                           : "پیش‌نمایش تصویر ممکن نشد.",
                                       11, C_MUTED, 0);
                            }
                        }
                        text_r(ui, a->filename[0] ? a->filename
                                                  : "اسکرین‌شات پرداخت",
                               11, C_TEXT, 1);
                        if (a->note[0]) text_r(ui, a->note, 11, C_MUTED, 0);
                        char ts_fa[64], meta[256], size_s[64];
                        hl_fmt_jalali_timestamp_fa(ts_fa, sizeof ts_fa,
                                                   a->created_at_jalali);
                        hl_format_money(size_s, sizeof size_s,
                                        (a->size + 1023) / 1024);
                        snprintf(meta, sizeof meta, "%.63s · %.31s کیلوبایت · %.100s",
                                 ts_fa, size_s, a->created_by);
                        text_r(ui, meta, 11, C_MUTED, 0);
                        cui_row(ui, .width = CUI_FILL, .wrap = true, .gap = 6,
                                .direction = CUI_DIRECTION_RTL) {
                            if (cui_button(ui, "مشاهده",
                                           .variant = CUI_BUTTON_OUTLINE,
                                           .size = CUI_SIZE_SM)) {
                                A.att_viewer_id = a->id;
                                memset(&A.att_viewer_view, 0,
                                       sizeof A.att_viewer_view);
                            }
                            cui_push_disabled(ui, !attachment_can_write());
                            if (cui_button(ui, "حذف",
                                           .variant = CUI_BUTTON_GHOST,
                                           .size = CUI_SIZE_SM)) {
                                A.confirm_kind = 4;
                                A.confirm_entity = a->id;
                            }
                            cui_pop_disabled(ui);
                        }
                    }
                    cui_pop_id(ui);
                }
            }
        }
    }
}
static void attachment_viewer_dialog(cui_ctx *ui) {
    if (!A.att_viewer_id) return;
    hl_attachment_info info;
    if (hl_attachment_get(A.db, A.att_viewer_id, &info, NULL, NULL) != HL_OK) {
        A.att_viewer_id = 0;
        return;
    }
    bool open = true;
    cui_dialog(ui, "اسکرین‌شات پرداخت", &open,
               .width = dialog_w(ui, 900)) {
        char ts_fa[64], meta[512];
        hl_fmt_jalali_timestamp_fa(ts_fa, sizeof ts_fa,
                                   info.created_at_jalali);
        snprintf(meta, sizeof meta, "%.120s · %.63s · ثبت‌کننده: %.100s%s%.150s",
                 info.filename, ts_fa, info.created_by,
                 info.note[0] ? " · " : "", info.note);
        text_r(ui, meta, 12, C_MUTED, 0);
        int iw = 0, ih = 0, failed = 0;
        cui_texture tex = attachment_texture(ui, &info, &iw, &ih, &failed);
        if (tex && iw > 0 && ih > 0) {
            float vh = cui_viewport_size(ui).y;
            float view_h = vh > 0 && vh * 0.62f < 560 ? vh * 0.62f : 560;
            if (view_h < 240) view_h = 240;
            cui_image_viewer(ui, "attachment-viewer", tex, iw, ih,
                             &A.att_viewer_view,
                             .width = CUI_FILL, .height = CUI_PX(view_h));
            text_r(ui, "بزرگ‌نمایی با چرخ موس یا دکمه‌های نمایشگر؛ دوبار کلیک: اندازه واقعی/برازش.",
                   11, C_MUTED, 0);
        } else {
            text_r(ui, failed == 2
                       ? "این تصویر WebP در پایگاه داده ذخیره شده است، اما نمایشگر فعلی امکان رمزگشایی WebP را ندارد."
                       : "نمایش این تصویر ممکن نشد.",
                   13, C_MUTED, 0);
        }
        cui_dialog_footer(ui) {
            cui_push_id(ui, "attachment-viewer-close");
            if (cui_button(ui, "بستن", .variant = CUI_BUTTON_PRIMARY))
                A.att_viewer_id = 0;
            cui_pop_id(ui);
        }
    }
    if (!open) A.att_viewer_id = 0;
}

/* Instagram-like invoice block: cover (first payment screenshot or
 * placeholder), status chip labeled on the block, totals and counts.
 * The whole hoverable card is clickable and opens invoice detail. */
static void buyer_invoice_block(cui_ctx *ui, const hl_buyer_event *e,
                                int index) {
    const char *chip;
    cui_tone tone;
    if (!strcmp(e->status, "voided")) {
        chip = "ابطال‌شده"; tone = CUI_TONE_DANGER;
    } else if (e->type == HL_PROFILE_EVENT_RETURN) {
        chip = "مرجوعی"; tone = CUI_TONE_WARNING;
    } else if (!strcmp(e->status, "draft")) {
        chip = e->kind == HL_DOC_QUOTATION ? "پیش‌فاکتور" : "پیش‌نویس";
        tone = CUI_TONE_INFO;
    } else if (e->remaining <= 0 && e->total > 0) {
        chip = "پرداخت‌شده"; tone = CUI_TONE_SUCCESS;
    } else if (e->paid > 0) {
        chip = "پرداخت جزئی"; tone = CUI_TONE_WARNING;
    } else {
        chip = "پرداخت‌نشده"; tone = CUI_TONE_DANGER;
    }
    char scope[80];
    snprintf(scope, sizeof scope, "buyer-block-%d-%lld", index,
             (long long)e->document_id);
    cui_push_id(ui, scope);
    bool clicked = cui_card_begin(ui, &(cui_card_opts){
        .id = scope, .width = CUI_FILL, .pad = 10, .gap = 8,
        .dir = CUI_COLUMN, .hoverable = true});
    /* Cover: first payment screenshot, else placeholder pattern. */
    cui_texture tex = 0;
    int iw = 0, ih = 0, failed = 0;
    if (e->first_attachment_id) {
        hl_attachment_info info;
        if (hl_attachment_get(A.db, e->first_attachment_id, &info,
                              NULL, NULL) == HL_OK)
            tex = attachment_texture(ui, &info, &iw, &ih, &failed);
    }
    if (tex) {
        cui_image(ui, tex, .width = CUI_FILL,
                  .height = CUI_PX(zpx_min(150, 120)), .radius = 8);
    } else {
        cui_box(ui, .dir = CUI_COLUMN, .width = CUI_FILL,
                .height = CUI_PX(zpx_min(150, 120)), .pad = 12, .gap = 6,
                .bg = C_SOFT, .radius = 8,
                .align = CUI_ALIGN_CENTER,
                .direction = CUI_DIRECTION_RTL) {
            cui_icon(ui, e->type == HL_PROFILE_EVENT_RETURN
                             ? CUI_ICON_ROTATE_CCW : CUI_ICON_FILE_TEXT,
                     36, C_ACCENT);
            text_r(ui, e->attachment_count
                           ? "اسکرین‌شات پرداخت ذخیره شده است؛ پیش‌نمایش ممکن نشد."
                           : "بدون اسکرین‌شات پرداخت",
                   11, C_MUTED, 0);
        }
    }
    cui_row(ui, .width = CUI_FILL, .wrap = true, .gap = 8,
            .align = CUI_ALIGN_CENTER, .direction = CUI_DIRECTION_RTL) {
        cui_badge(ui, chip, .tone = tone, .dot = true, .solid = true);
        if (!strcmp(e->status, "posted") &&
            e->type == HL_PROFILE_EVENT_INVOICE)
            cui_badge(ui, "قطعی", .tone = CUI_TONE_NEUTRAL);
        cui_spacer(ui);
        char num[96];
        snprintf(num, sizeof num, "%s %s", doc_kind_fa(e->kind), e->number);
        text_r(ui, num, 14, C_TEXT, 1);
    }
    char ts_fa[64], total[64], paid[64], rem[64], line[420];
    hl_fmt_jalali_timestamp_fa(ts_fa, sizeof ts_fa, e->created_at_jalali);
    hl_format_money(total, sizeof total, e->total);
    hl_format_money(paid, sizeof paid, e->paid);
    hl_format_money(rem, sizeof rem, e->remaining);
    text_r(ui, ts_fa, 12, C_MUTED, 0);
    snprintf(line, sizeof line, "مبلغ %s تومان", total);
    text_r(ui, line, 16, C_TEXT, 1);
    if (e->type == HL_PROFILE_EVENT_INVOICE &&
        !strcmp(e->status, "posted")) {
        snprintf(line, sizeof line, "پرداخت‌شده %s · مانده %s تومان",
                 paid, rem);
        text_r(ui, line, 12, C_MUTED, 0);
    }
    {
        char items[32], pays[32], shots[32];
        hl_format_money(items, sizeof items, e->item_count);
        hl_format_money(pays, sizeof pays, e->payment_count);
        hl_format_money(shots, sizeof shots, e->attachment_count);
        snprintf(line, sizeof line,
                 "%s قلم · %s پرداخت · %s اسکرین‌شات",
                 items, pays, shots);
        text_r(ui, line, 12, C_MUTED, 0);
    }
    cui_card_end(ui);
    cui_pop_id(ui);
    if (clicked) open_document_detail(e->document_id);
}

static void contact_view(cui_ctx *ui) {
    int64_t cid = A.sel_contact_id; /* explicit selection only */
    hl_buyer_profile prof;
    card_begin(ui, "buyer-profile-head");
    if (!cid || hl_buyer_profile_get(A.db, cid, &prof) != HL_OK) {
        text_r(ui, "خریدار/شخصی انتخاب نشده است.", 14, C_MUTED, 0);
        if (cui_button(ui, "بازگشت به اشخاص", .variant = CUI_BUTTON_OUTLINE))
            dispatch_action("contact.overview", HL_ENT_CONTACT, cid, "contact");
        card_end(ui);
        return;
    }
    int is_supplier = !strcmp(prof.kind, "supplier");
    cui_row(ui, .width = CUI_FILL, .wrap = true, .gap = 12,
            .align = CUI_ALIGN_CENTER, .direction = CUI_DIRECTION_RTL) {
        cui_icon(ui, CUI_ICON_CIRCLE_USER, 40, C_ACCENT);
        cui_column(ui, .gap = 2, .direction = CUI_DIRECTION_RTL) {
            char title[256];
            snprintf(title, sizeof title, "پروفایل %s: %s",
                     is_supplier ? "تأمین‌کننده" : "خریدار", prof.name);
            text_r(ui, title, 18, C_TEXT, 1);
            char line[640];
            snprintf(line, sizeof line,
                     "%s%s%s · کد %s%s%s",
                     prof.company[0] ? prof.company : "بدون شرکت",
                     prof.archived ? " · بایگانی" : "", "", prof.code,
                     prof.kind[0] ? " · " : "",
                     is_supplier ? "تأمین‌کننده" :
                     !strcmp(prof.kind, "both") ? "مشتری و تأمین‌کننده" :
                                                  "مشتری");
            text_r(ui, line, 13, C_MUTED, 0);
        }
        cui_spacer(ui);
        if (cui_button(ui, "بازگشت به اشخاص", .variant = CUI_BUTTON_OUTLINE))
            dispatch_action("contact.overview", HL_ENT_CONTACT, cid, "contact");
    }
    {
        char line[900];
        const char *phone = prof.mobile[0] ? prof.mobile : prof.phone;
        snprintf(line, sizeof line,
                 "تلفن: %s · شناسه ملی: %s · شناسه مالیاتی: %s · نشانی: %s",
                 phone[0] ? phone : "—",
                 prof.national_id[0] ? prof.national_id : "—",
                 prof.tax_id[0] ? prof.tax_id : "—",
                 prof.address[0] ? prof.address : "—");
        text_r(ui, line, 13, C_TEXT, 0);
    }
    cui_box(ui, .dir = CUI_GRID, .columns = 3,
            .min_column_width = zpx(bp_small(ui) ? 600 : 200),
            .width = CUI_FILL, .gap = 12, .direction = CUI_DIRECTION_RTL) {
        profile_stat(ui, "مانده حساب", prof.balance, 1);
        profile_stat(ui, is_supplier ? "مجموع خرید" : "مجموع فاکتورها",
                     prof.invoiced_total, 1);
        profile_stat(ui, is_supplier ? "پرداخت مرتبط با فاکتورها"
                                     : "دریافت مرتبط با فاکتورها",
                     prof.paid_total, 1);
        profile_stat(ui, "مانده باز فاکتورها", prof.open_amount, 1);
        profile_stat(ui, "مرجوعی‌ها", prof.returns_total, 1);
        profile_stat(ui, is_supplier ? "پرداخت‌های مستقل"
                                     : "دریافت‌های مستقل",
                     prof.standalone_total, 1);
    }
    cui_row(ui, .width = CUI_FILL, .wrap = true, .gap = 10,
            .direction = CUI_DIRECTION_RTL) {
        if (cui_button(ui, "فاکتور فروش", .variant = CUI_BUTTON_OUTLINE))
            dispatch_action("contact.new-sale", HL_ENT_CONTACT, cid, "contact");
        if (cui_button(ui, "فاکتور خرید", .variant = CUI_BUTTON_OUTLINE))
            dispatch_action("contact.new-purchase", HL_ENT_CONTACT, cid, "contact");
        if (cui_button(ui, "دریافت", .variant = CUI_BUTTON_OUTLINE))
            dispatch_action("contact.receive", HL_ENT_CONTACT, cid, "contact");
        if (cui_button(ui, "پرداخت", .variant = CUI_BUTTON_OUTLINE))
            dispatch_action("contact.pay", HL_ENT_CONTACT, cid, "contact");
        if (cui_button(ui, "مرجوعی", .variant = CUI_BUTTON_OUTLINE))
            dispatch_action("contact.return", HL_ENT_CONTACT, cid, "contact");
        if (cui_button(ui, "ویرایش شخص", .variant = CUI_BUTTON_GHOST))
            dispatch_action("contact.edit", HL_ENT_CONTACT, cid, "contact");
    }
    cui_row(ui, .width = CUI_FILL, .wrap = true, .gap = 10,
            .align = CUI_ALIGN_CENTER, .direction = CUI_DIRECTION_RTL) {
        static const char *filters[] = {"همه", "فاکتورها", "پرداخت‌ها"};
        choice_control(ui, "buyer-filter", filters, 3, &A.buyer_filter);
        cui_spacer(ui);
        if (cui_button(ui, A.buyer_desc ? "ترتیب: جدیدترین اول"
                                        : "ترتیب: قدیمی‌ترین اول",
                       .variant = CUI_BUTTON_OUTLINE, .size = CUI_SIZE_SM))
            A.buyer_desc = !A.buyer_desc;
    }
    card_end(ui);

    static hl_buyer_event events[512];
    int n = 0;
    card_begin(ui, "buyer-profile-timeline");
    text_r(ui, "فاکتورها — بلوک‌های وضعیت‌دار به ترتیب زمان ثبت؛ برای جزئیات روی بلوک بزنید",
           15, C_TEXT, 1);
    if (hl_buyer_profile_timeline(A.db, cid, A.buyer_filter, A.buyer_desc,
                                  events, 512, &n) != HL_OK) {
        text_r(ui, "فاکتورها قابل خواندن نیستند.", 13, C_MUTED, 0);
        card_end(ui);
        return;
    }
    int blocks = 0, payments = 0;
    for (int i = 0; i < n; i++) {
        if (events[i].type == HL_PROFILE_EVENT_INVOICE ||
            events[i].type == HL_PROFILE_EVENT_RETURN) blocks++;
        else payments++;
    }
    if (!n)
        text_r(ui, "فاکتور یا پرداختی برای این شخص ثبت نشده است.",
               13, C_MUTED, 0);
    if (blocks) {
        cui_box(ui, .dir = CUI_GRID, .columns = 3,
                .min_column_width = zpx(bp_small(ui) ? 600 : 300),
                .width = CUI_FILL, .gap = 14,
                .direction = CUI_DIRECTION_RTL) {
            for (int i = 0; i < n; i++) {
                const hl_buyer_event *e = &events[i];
                if (e->type != HL_PROFILE_EVENT_INVOICE &&
                    e->type != HL_PROFILE_EVENT_RETURN) continue;
                buyer_invoice_block(ui, e, i);
            }
        }
    }
    if (payments) {
        cui_gap(ui, 8);
        text_r(ui, "پرداخت‌ها و دریافت‌ها — به ترتیب زمان ثبت",
               14, C_ACCENT, 1);
        for (int i = 0; i < n; i++) {
            const hl_buyer_event *e = &events[i];
            if (e->type == HL_PROFILE_EVENT_INVOICE ||
                e->type == HL_PROFILE_EVENT_RETURN) continue;
            char ts_fa[64], amount[64];
            hl_fmt_jalali_timestamp_fa(ts_fa, sizeof ts_fa,
                                       e->created_at_jalali);
            hl_format_money(amount, sizeof amount, e->amount);
            char title[520], sub[640];
            snprintf(title, sizeof title, "%s %s%s · %s تومان · %s%s",
                     e->is_receipt ? "دریافت" : "پرداخت",
                     e->type == HL_PROFILE_EVENT_IMMEDIATE
                         ? "تسویه نقدی فاکتور " : "",
                     e->number, amount, e->cash_account,
                     e->related_document_id == 0 ? " · مستقل" : "");
            snprintf(sub, sizeof sub, "%s · ثبت‌کننده: %s · مسئول: %s",
                     ts_fa, e->created_by, e->assigned_to);
            char scope[80];
            snprintf(scope, sizeof scope, "buyer-pay-%d-%lld-%d", i,
                     (long long)e->document_id, e->type);
            cui_push_id(ui, scope);
            cui_box(ui, .dir = bp_small(ui) ? CUI_COLUMN : CUI_ROW,
                    .width = CUI_FILL, .pad_x = 12, .pad_y = 8, .gap = 8,
                    .align = bp_small(ui) ? CUI_ALIGN_STRETCH
                                          : CUI_ALIGN_CENTER,
                    .bg = C_SURFACE, .border = 1,
                    .border_color = C_BORDER, .radius = 8,
                    .direction = CUI_DIRECTION_RTL) {
                cui_box(ui, .dir = CUI_COLUMN, .width = CUI_FILL, .gap = 2,
                        .direction = CUI_DIRECTION_RTL) {
                    text_r(ui, title, 13, C_TEXT, 0);
                    text_r(ui, sub, 12, C_MUTED, 0);
                }
                if (cui_button(ui, "جزئیات", .variant = CUI_BUTTON_GHOST,
                               .size = CUI_SIZE_SM))
                    open_document_detail(e->related_document_id
                                             ? e->related_document_id
                                             : e->document_id);
            }
            cui_pop_id(ui);
        }
    }
    card_end(ui);
}

/* --- user profile: assigned invoices + related receipts/payments --- */
static const char *doc_kind_fa(int kind) {
    switch (kind) {
    case HL_DOC_SALE: return "فاکتور فروش";
    case HL_DOC_PURCHASE: return "فاکتور خرید";
    case HL_DOC_RETURN_SALE: return "مرجوعی فروش";
    case HL_DOC_RETURN_PURCHASE: return "مرجوعی خرید";
    case HL_DOC_QUOTATION: return "پیش‌فاکتور";
    case HL_DOC_PAYMENT: return "دریافت/پرداخت";
    default: return "سند";
    }
}
static const char *doc_status_fa(const char *status) {
    if (!strcmp(status, "posted")) return "قطعی";
    if (!strcmp(status, "draft")) return "پیش‌نویس";
    return "باطل";
}
static void profile_stat(cui_ctx *ui, const char *label, hl_money value,
                         int money) {
    cui_box(ui, .dir = CUI_COLUMN, .width = CUI_FILL, .pad = 12, .gap = 4,
            .bg = A.dark ? CUI_RGB(0x1b2f27) : CUI_RGB(0xf3f4f6),
            .border = 1, .border_color = C_BORDER, .radius = 10,
            .direction = CUI_DIRECTION_RTL) {
        text_r(ui, label, 12, C_MUTED, 0);
        char buf[96], line[128];
        hl_format_money(buf, sizeof buf, value);
        snprintf(line, sizeof line, "%s%s", buf, money ? " تومان" : "");
        text_r(ui, line, 16, C_TEXT, 1);
    }
}
static void user_profile_view(cui_ctx *ui) {
    hl_user_profile prof;
    card_begin(ui, "user-profile-head");
    if (hl_user_profile_get(A.db, A.sel_user_id, &prof) != HL_OK) {
        text_r(ui, "پروفایل این کاربر برای شما قابل مشاهده نیست.", 14,
               C_MUTED, 0);
        if (cui_button(ui, "بازگشت به کاربران",
                       .variant = CUI_BUTTON_OUTLINE))
            go("users");
        card_end(ui);
        return;
    }
    cui_row(ui, .width = CUI_FILL, .wrap = true, .gap = 12,
            .align = CUI_ALIGN_CENTER, .direction = CUI_DIRECTION_RTL) {
        cui_icon(ui, CUI_ICON_CIRCLE_USER, 40, C_ACCENT);
        cui_column(ui, .gap = 2, .direction = CUI_DIRECTION_RTL) {
            text_r(ui, prof.display_name, 18, C_TEXT, 1);
            char line[320];
            if (prof.id)
                snprintf(line, sizeof line, "%s · %s · %s · %s",
                         prof.username, role_fa(prof.role),
                         prof.active ? "فعال" : "غیرفعال",
                         prof.protected_account ? "محافظت‌شده" : "بدون رمز");
            else
                snprintf(line, sizeof line,
                         "اسناد قدیمی بدون مسئول مشخص (فقط مالک)");
            text_r(ui, line, 13, C_MUTED, 0);
        }
        cui_spacer(ui);
        if (cui_button(ui, "بازگشت به کاربران",
                       .variant = CUI_BUTTON_OUTLINE))
            go("users");
    }
    cui_box(ui, .dir = CUI_GRID, .columns = 3,
            .min_column_width = zpx(bp_small(ui) ? 600 : 200),
            .width = CUI_FILL, .gap = 12, .direction = CUI_DIRECTION_RTL) {
        profile_stat(ui, "فاکتورهای مسئول", prof.invoice_count, 0);
        profile_stat(ui, "دریافت‌ها", prof.receipt_count, 0);
        profile_stat(ui, "پرداخت‌ها", prof.payment_count, 0);
        profile_stat(ui, "مجموع فاکتورها", prof.invoice_total, 1);
        profile_stat(ui, "مجموع دریافت", prof.receipt_total, 1);
        profile_stat(ui, "مانده باز", prof.open_amount, 1);
    }
    cui_row(ui, .width = CUI_FILL, .wrap = true, .gap = 10,
            .align = CUI_ALIGN_CENTER, .direction = CUI_DIRECTION_RTL) {
        static const char *filters[] = {"همه", "فاکتورها", "دریافت/پرداخت"};
        choice_control(ui, "profile-filter", filters, 3, &A.profile_filter);
        cui_spacer(ui);
        if (cui_button(ui, A.profile_desc ? "ترتیب: جدیدترین اول"
                                          : "ترتیب: قدیمی‌ترین اول",
                       .variant = CUI_BUTTON_OUTLINE, .size = CUI_SIZE_SM))
            A.profile_desc = !A.profile_desc;
    }
    card_end(ui);

    static hl_profile_event events[512];
    int n = 0;
    if (hl_user_profile_timeline(A.db, A.sel_user_id, A.profile_filter,
                                 A.profile_desc, events, 512, &n) != HL_OK) {
        card_begin(ui, "user-profile-timeline");
        text_r(ui, "خط زمانی قابل خواندن نیست.", 13, C_MUTED, 0);
        card_end(ui);
        return;
    }
    card_begin(ui, "user-profile-timeline");
    text_r(ui, "خط زمانی اسناد مسئول — گروه‌بندی‌شده بر اساس فاکتور، به ترتیب زمان ثبت",
           15, C_TEXT, 1);
    if (!n)
        text_r(ui, "سندی به این کاربر اختصاص داده نشده است.", 13, C_MUTED, 0);
    int standalone_heading = 0;
    for (int i = 0; i < n; i++) {
        const hl_profile_event *e = &events[i];
        int standalone = e->related_document_id == 0;
        if (standalone && !standalone_heading) {
            standalone_heading = 1;
            cui_gap(ui, 6);
            text_r(ui, "دریافت/پرداخت‌های مستقل (بدون فاکتور مرتبط)",
                   14, C_ACCENT, 1);
        }
        if (e->type == HL_PROFILE_EVENT_INVOICE && i > 0)
            cui_separator(ui);
        char ts_fa[64], amount[64], total[64], rem[64];
        hl_fmt_jalali_timestamp_fa(ts_fa, sizeof ts_fa,
                                   e->created_at_jalali);
        hl_format_money(amount, sizeof amount, e->amount);
        hl_format_money(total, sizeof total, e->total);
        hl_format_money(rem, sizeof rem, e->remaining);
        char title[420], sub[640];
        if (e->type == HL_PROFILE_EVENT_INVOICE) {
            snprintf(title, sizeof title, "%s %s · %s · %s تومان · مانده %s · %s",
                     doc_kind_fa(e->kind), e->number, e->contact, total, rem,
                     doc_status_fa(e->status));
        } else if (e->type == HL_PROFILE_EVENT_RETURN) {
            snprintf(title, sizeof title, "↩ %s %s · %s · %s تومان · %s",
                     doc_kind_fa(e->kind), e->number, e->contact, amount,
                     doc_status_fa(e->status));
        } else {
            snprintf(title, sizeof title, "%s %s%s · %s تومان · %s · %s",
                     e->is_receipt ? "دریافت" : "پرداخت",
                     e->type == HL_PROFILE_EVENT_IMMEDIATE
                         ? "تسویه نقدی فاکتور " : "",
                     e->number, amount, e->contact, e->cash_account);
        }
        snprintf(sub, sizeof sub, "%s · ثبت‌کننده: %s · مسئول: %s",
                 ts_fa, e->created_by, e->assigned_to);
        char scope[80];
        snprintf(scope, sizeof scope, "profile-ev-%d-%lld-%d", i,
                 (long long)e->document_id, e->type);
        cui_push_id(ui, scope);
        cui_box(ui, .dir = bp_small(ui) ? CUI_COLUMN : CUI_ROW,
                .width = CUI_FILL, .pad_x = 12, .pad_y = 8, .gap = 8,
                .align = bp_small(ui) ? CUI_ALIGN_STRETCH : CUI_ALIGN_CENTER,
                .bg = e->type == HL_PROFILE_EVENT_INVOICE ? C_SOFT : C_SURFACE,
                .border = 1, .border_color = C_BORDER, .radius = 8,
                .direction = CUI_DIRECTION_RTL) {
            cui_box(ui, .dir = CUI_COLUMN, .width = CUI_FILL, .gap = 2,
                    .direction = CUI_DIRECTION_RTL) {
                text_r(ui, title, 13, C_TEXT,
                       e->type == HL_PROFILE_EVENT_INVOICE);
                text_r(ui, sub, 12, C_MUTED, 0);
            }
            if (cui_button(ui, "جزئیات", .variant = CUI_BUTTON_GHOST,
                           .size = CUI_SIZE_SM))
                open_document_detail(e->document_id);
        }
        cui_pop_id(ui);
    }
    card_end(ui);
}

static void journal_detail_view(cui_ctx *ui) {
    card_begin(ui, "journal-detail");
    text_r(ui, "سند حسابداری — مشاهده فقط‌خواندنی؛ اسناد تولیدشده مستقیم ویرایش نمی‌شوند.",
           13, C_MUTED, 0);
    hl_table t;
    if (A.sel_journal_id && hl_journal_lines_table(A.db, A.sel_journal_id, &t) == HL_OK) {
        static const char *heads[6] = {"کد حساب","حساب","بدهکار","بستانکار","شخص","حساب نقدی"};
        render_grid(ui, &t, heads, 6, "journal-detail");
        hl_table_free(&t);
    } else text_r(ui, "سندی انتخاب نشده است.", 13, C_MUTED, 0);
    if (cui_button(ui, "بازگشت به اسناد حسابداری", .variant = CUI_BUTTON_OUTLINE))
        dispatch_action("shell.nav-journal", HL_ENT_NONE, 0, "journal-detail");
    card_end(ui);
}
static void detail_view(cui_ctx *ui) {
    int64_t doc_id = A.sel_document_id;
    if (!doc_id) hl_latest_invoice_id(A.db, &doc_id);
    hl_document_info info;
    card_begin(ui, "detail");
    if (!doc_id || hl_document_info_get(A.db, doc_id, &info) != HL_OK) {
        empty_state(ui, CUI_ICON_FILE_TEXT, "سندی انتخاب نشده است.");
        card_end(ui);
        return;
    }
    A.sel_document_id = doc_id;
    invoice_brand_header(ui);
    char line[900], total[64], paid[64], rem[64], date_fa[64];
    hl_format_money(total, sizeof total, info.total);
    hl_format_money(paid, sizeof paid, info.paid);
    hl_format_money(rem, sizeof rem, info.remaining);
    hl_fmt_date_fa(date_fa, sizeof date_fa, info.date);
    snprintf(line, sizeof line, "سند %.40s · %.100s · %s · انبار %.80s",
             info.number, info.contact, date_fa, info.warehouse);
    text_r(ui, line, 16, C_TEXT, 1);
    snprintf(line, sizeof line,
             "وضعیت: %s · مبلغ نهایی %s · پرداخت‌شده %s · مانده %s تومان",
             !strcmp(info.status, "posted") ? "قطعی" :
             !strcmp(info.status, "draft") ? "پیش‌نویس" : "باطل",
             total, paid, rem);
    text_r(ui, line, 13, C_MUTED, 0);
    {
        char ts_fa[64];
        hl_fmt_jalali_timestamp_fa(ts_fa, sizeof ts_fa,
                                  info.created_at_jalali);
        snprintf(line, sizeof line,
                 "ثبت‌کننده: %.120s · مسئول: %.120s · زمان ثبت (شمسی): %.40s",
                 info.created_by, info.assigned_to, ts_fa);
        text_r(ui, line, 13, C_MUTED, 0);
    }
    {
        /* Full price breakdown: gross -> item discounts -> whole
         * discount -> tax -> total/paid/remaining. */
        char pct[48], disc[64], idisc[64], taxv[64], gross[64], sub[64];
        hl_format_percent_bps(pct, sizeof pct, info.discount_bps);
        hl_format_money(disc, sizeof disc, info.discount);
        hl_format_money(idisc, sizeof idisc, info.item_discount);
        hl_format_money(taxv, sizeof taxv, info.tax);
        hl_format_money(gross, sizeof gross,
                        info.total - info.tax + info.discount +
                            info.item_discount);
        hl_format_money(sub, sizeof sub,
                        info.total - info.tax + info.discount);
        snprintf(line, sizeof line,
                 "جمع اقلام (بدون تخفیف) %s · تخفیف اقلام %s · "
                 "جمع پس از تخفیف اقلام %s تومان",
                 gross, idisc, sub);
        text_r(ui, line, 13, C_MUTED, 0);
        snprintf(line, sizeof line,
                 "تخفیف کل فاکتور %s (%s تومان) · مالیات %s · "
                 "مبلغ نهایی %s · پرداخت‌شده %s · مانده %s تومان",
                 pct, disc, taxv, total, paid, rem);
        text_r(ui, line, 13, C_MUTED, 0);
    }
    if (info.note[0]) text_r(ui, info.note, 13, C_MUTED, 0);
    cui_row(ui, .width = CUI_FILL, .gap = 10, .wrap = true, .direction = CUI_DIRECTION_RTL) {
        if (cui_button(ui, "اصلاح سند", .variant = CUI_BUTTON_OUTLINE))
            dispatch_action("invoice-view.correct", HL_ENT_DOCUMENT, doc_id, "invoice-view");
        if (cui_button(ui, "تکثیر به پیش‌نویس", .variant = CUI_BUTTON_OUTLINE))
            dispatch_action("invoice-view.duplicate", HL_ENT_DOCUMENT, doc_id, "invoice-view");
        if (cui_button(ui, "ثبت مرجوعی", .variant = CUI_BUTTON_OUTLINE))
            dispatch_action("invoice-view.return", HL_ENT_DOCUMENT, doc_id, "invoice-view");
        if (cui_button(ui, "دریافت / پرداخت", .variant = CUI_BUTTON_OUTLINE))
            dispatch_action("invoice-view.settle", HL_ENT_DOCUMENT, doc_id, "invoice-view");
        if (info.contact_id &&
            cui_button(ui, "پروفایل خریدار", .variant = CUI_BUTTON_OUTLINE,
                       .icon = CUI_ICON_CIRCLE_USER)) {
            A.sel_contact_id = info.contact_id;
            A.buyer_filter = 0; A.buyer_desc = 0;
            go("contact");
        }
        if (info.original_document_id &&
            cui_button(ui, "سند مبدأ", .variant = CUI_BUTTON_GHOST))
            dispatch_action("invoice-view.source", HL_ENT_DOCUMENT,
                            info.original_document_id, "invoice-view");
        if (cui_button(ui, "تاریخچه", .variant = CUI_BUTTON_GHOST))
            dispatch_action("invoice-view.history", HL_ENT_DOCUMENT, doc_id, "invoice-view");
        if (cui_button(ui, "چاپ", .variant = CUI_BUTTON_GHOST))
            dispatch_action("invoice-view.print", HL_ENT_DOCUMENT, doc_id, "invoice-view");
        cui_push_disabled(ui, strcmp(info.status, "posted") != 0);
        if (cui_button(ui, "باطل کردن", .variant = CUI_BUTTON_OUTLINE))
            dispatch_action("invoice-view.void", HL_ENT_DOCUMENT, doc_id, "invoice-view");
        cui_pop_disabled(ui);
        cui_push_disabled(ui, strcmp(info.status, "draft") != 0);
        if (cui_button(ui, "حذف پیش‌نویس", .variant = CUI_BUTTON_GHOST))
            dispatch_action("invoice-view.delete", HL_ENT_DOCUMENT, doc_id, "invoice-view");
        cui_pop_disabled(ui);
    }
    pdf_controls(ui);
    if (info.kind == HL_DOC_SALE || info.kind == HL_DOC_PURCHASE)
        attachment_strip(ui, doc_id, "detail");
    section_title(ui, CUI_ICON_BOX, "اقلام سند");
    hl_table t;
    if (hl_document_lines_table(A.db, doc_id, &t) == HL_OK) {
        static const char *heads[6] = {"کالا","تعداد","قیمت واحد",
                                       "تخفیف ٪","مبلغ تخفیف","جمع خالص"};
        render_grid(ui, &t, heads, 6, "doc-lines");
        hl_table_free(&t);
    }
    section_title(ui, CUI_ICON_WALLET, "پرداخت‌های مرتبط با این فاکتور");
    {
        static hl_profile_event pays[128];
        int np = 0;
        if (hl_document_payments(A.db, doc_id, pays, 128, &np) != HL_OK)
            np = 0;
        if (!np)
            empty_state(ui, CUI_ICON_WALLET, "پرداختی برای این فاکتور ثبت نشده است.");
        for (int i = 0; i < np; i++) {
            const hl_profile_event *e = &pays[i];
            char ts_fa[64], amount[64], pline[640];
            hl_fmt_jalali_timestamp_fa(ts_fa, sizeof ts_fa,
                                       e->created_at_jalali);
            hl_format_money(amount, sizeof amount, e->amount);
            snprintf(pline, sizeof pline,
                     "%s %s%.63s · %s تومان · %.100s · %s · ثبت‌کننده: %.100s · مسئول: %.100s",
                     e->is_receipt ? "دریافت" : "پرداخت",
                     e->type == HL_PROFILE_EVENT_IMMEDIATE
                         ? "تسویه نقدی فاکتور " : "",
                     e->number, amount, e->cash_account, ts_fa,
                     e->created_by, e->assigned_to);
            char scope[64];
            snprintf(scope, sizeof scope, "detail-pay-%d-%lld", i,
                     (long long)e->document_id);
            cui_push_id(ui, scope);
            cui_box(ui, .dir = CUI_COLUMN, .width = CUI_FILL,
                    .pad_x = 12, .pad_y = 8, .gap = 2,
                    .bg = C_SURFACE, .border = 1,
                    .border_color = C_BORDER, .radius = 8,
                    .direction = CUI_DIRECTION_RTL) {
                text_r(ui, pline, 13, C_TEXT, 0);
            }
            cui_pop_id(ui);
        }
    }
    card_end(ui);
}

/* --- appearance (per-user visual preferences, live preview) --- */
static double rel_luminance(unsigned rgb) {
    double c[3] = {((rgb >> 16) & 255) / 255.0, ((rgb >> 8) & 255) / 255.0,
                   (rgb & 255) / 255.0};
    for (int i = 0; i < 3; i++)
        c[i] = c[i] <= 0.03928 ? c[i] / 12.92 : pow((c[i] + 0.055) / 1.055, 2.4);
    return 0.2126 * c[0] + 0.7152 * c[1] + 0.0722 * c[2];
}
static int appearance_apply(cui_ctx *ui) {
    snprintf(A.prefs_draft.accent_hex, sizeof A.prefs_draft.accent_hex, "%s",
             A.accent_hex_input);
    if (A.prefs_draft.accent_hex[0]) {
        const char *h = A.prefs_draft.accent_hex;
        int ok = strlen(h) == 7 && h[0] == '#';
        for (int i = 1; ok && i < 7; i++)
            if (!((h[i] >= '0' && h[i] <= '9') || (h[i] >= 'a' && h[i] <= 'f') ||
                  (h[i] >= 'A' && h[i] <= 'F'))) ok = 0;
        if (!ok) {
            set_status_ok("رنگ سفارشی باید به شکل #RRGGBB باشد.");
            return 0;
        }
        unsigned rgb = (unsigned)strtoul(h + 1, NULL, 16);
        double ratio = 1.05 / (rel_luminance(rgb) + 0.05);
        if (ratio < 3.0) {
            set_status_ok("کنتراست رنگ سفارشی با سفید کافی نیست (حداقل ۳:۱).");
            return 0;
        }
    }
    A.prefs_draft.scale = hl_zoom_clamp(A.prefs_draft.scale);
    A.prefs = A.prefs_draft;
    prefs_save();
    if (A.prefs.theme_mode != 2) {
        A.dark = A.prefs.theme_mode == 1;
        cui_set_theme(ui, A.dark ? CUI_THEME_DARK : CUI_THEME_LIGHT);
    }
    set_status_ok("ظاهر برنامه ذخیره شد.");
    return 1;
}
static void appearance_view(cui_ctx *ui) {
    if (!A.appearance_editing) {
        A.appearance_editing = 1;
        A.prefs_draft = A.prefs;
        snprintf(A.accent_hex_input, sizeof A.accent_hex_input, "%s",
                 A.prefs.accent_hex);
        if (!A.theme_path[0])
            snprintf(A.theme_path, sizeof A.theme_path, "helium-theme.json");
    }
    if (A.prefs_draft.theme_mode != 2)
        A.dark = A.prefs_draft.theme_mode == 1;
    card_begin(ui, "appearance-card");
    text_r(ui, "پیش‌نمایش زنده: تغییرات بلافاصله روی رابط اعمال می‌شوند؛ «اعمال» آن‌ها را ذخیره می‌کند.",
           13, C_MUTED, 0);
    static const char *themes[3] = {"روشن", "تیره", "سیستم"};
    cui_row(ui, .width = CUI_FILL, .gap = 12, .wrap = true, .align = CUI_ALIGN_CENTER,
            .direction = CUI_DIRECTION_RTL) {
        text_r(ui, "تم", 13, C_TEXT, 1);
        choice_control(ui, "ap-theme", themes, 3, &A.prefs_draft.theme_mode);
        static const char *accents[6] = {"فیروزه‌ای", "آبی", "بنفش",
                                         "صورتی", "نارنجی", "سبز تیره"};
        text_r(ui, "رنگ تأکیدی", 13, C_TEXT, 1);
choice_control(ui, "ap-accent", accents, 6, &A.prefs_draft.accent);
    }
    cui_row(ui, .width = CUI_FILL, .gap = 12, .wrap = true, .align = CUI_ALIGN_CENTER,
            .direction = CUI_DIRECTION_RTL) {
        text_r(ui, "رنگ سفارشی #RRGGBB (خالی = پیش‌فرض)", 12, C_MUTED, 0);
        rtl_input(ui, "ap-hex", A.accent_hex_input, sizeof A.accent_hex_input,
                  "#16a34a", CUI_PX(160), 40, 0, 0, 0);
        static const char *densities[3] = {"معمولی", "فشرده", "راحت"};
        text_r(ui, "تراکم", 13, C_TEXT, 1);
        choice_control(ui, "ap-density", densities, 3, &A.prefs_draft.density);
    }
    /* Zoom (بزرگ‌نمایی): explicit 50-200% control. Draft value drives
     * the live preview; Apply persists, Cancel discards, Reset
     * returns the draft to 100%. Ctrl+Plus/Minus/0 anywhere. */
    A.prefs_draft.scale = hl_zoom_clamp(A.prefs_draft.scale);
    cui_box(ui, .dir = CUI_COLUMN, .width = CUI_FILL, .pad = 14, .gap = 10,
            .bg = A.dark ? CUI_RGB(0x1b2f27) : CUI_RGB(0xf3f4f6),
            .border = 1, .border_color = C_BORDER, .radius = P_.radius,
            .direction = CUI_DIRECTION_RTL) {
        cui_row(ui, .width = CUI_FILL, .gap = 12, .wrap = true, .align = CUI_ALIGN_CENTER,
                .direction = CUI_DIRECTION_RTL) {
            text_r(ui, "بزرگ‌نمایی (Zoom)", 14, C_TEXT, 1);
            char pct[32], pct_label[64];
            hl_format_money(pct, sizeof pct, A.prefs_draft.scale);
            snprintf(pct_label, sizeof pct_label, "%s٪", pct);
            text_r(ui, pct_label, 14, C_ACCENT, 1);
                text_r(ui, "میان‌بر: Ctrl+Plus / Ctrl+Minus / Ctrl+0", 11, C_MUTED, 0);
        }
        cui_row(ui, .width = CUI_FILL, .gap = 10, .wrap = true, .align = CUI_ALIGN_CENTER,
                .direction = CUI_DIRECTION_RTL) {
            cui_push_id(ui, "appearance-zoom-plus");
            if (cui_button(ui, "+", .variant = CUI_BUTTON_OUTLINE))
                A.prefs_draft.scale = hl_zoom_step(A.prefs_draft.scale, +1);
            cui_pop_id(ui);
            float zv = (float)A.prefs_draft.scale;
            cui_box(ui, .width = CUI_FILL) {
                if (cui_slider(ui, "بزرگ‌نمایی", &zv, HL_ZOOM_MIN, HL_ZOOM_MAX,
                               .step = 5))
                    A.prefs_draft.scale = hl_zoom_clamp((int)(zv + 0.5f));
            }
            cui_push_id(ui, "appearance-zoom-minus");
            if (cui_button(ui, "−", .variant = CUI_BUTTON_OUTLINE))
                A.prefs_draft.scale = hl_zoom_step(A.prefs_draft.scale, -1);
            cui_pop_id(ui);
        }
        cui_row(ui, .width = CUI_FILL, .gap = 8, .wrap = true, .align = CUI_ALIGN_CENTER,
                .direction = CUI_DIRECTION_RTL) {
            for (int i = 0; i < HL_ZOOM_PRESET_COUNT; i++) {
                int preset = HL_ZOOM_PRESETS[i];
                char pct[32], chip[64];
                hl_format_money(pct, sizeof pct, preset);
                snprintf(chip, sizeof chip, "%s٪", pct);
                cui_push_id_int(ui, preset);
                if (cui_button(ui, chip,
                               .variant = A.prefs_draft.scale == preset
                                              ? CUI_BUTTON_PRIMARY
                                              : CUI_BUTTON_OUTLINE,
                               .size = CUI_SIZE_SM))
                    A.prefs_draft.scale = preset;
                cui_pop_id(ui);
            }
        }
    }
    struct { const char *label; int *v; float lo, hi; } sliders[] = {
        {"اندازه فونت", &A.prefs_draft.font_size, 11, 20},
        {"فونت جدول", &A.prefs_draft.table_font_size, 11, 18},
        {"اندازه آیکن", &A.prefs_draft.icon_size, 14, 28},
        {"شعاع گوشه‌ها", &A.prefs_draft.radius, 0, 16},
        {"عرض نوار کناری", &A.prefs_draft.sidebar_width, 180, 320},
        {"حرکت ٪ (۰ = کاهش‌یافته)", &A.prefs_draft.motion, 0, 150},
    };
    cui_box(ui, .dir = CUI_GRID, .columns = 2,
            .min_column_width = zpx(300),
            .width = CUI_FILL, .gap = 14, .direction = CUI_DIRECTION_RTL) {
        for (size_t i = 0; i < sizeof sliders / sizeof sliders[0]; i++) {
            float v = (float)*sliders[i].v;
            cui_push_id_int(ui, (int)i);
            cui_column(ui, .gap = 4, .direction = CUI_DIRECTION_RTL) {
                text_r(ui, sliders[i].label, 12, C_MUTED, 0);
                if (cui_slider(ui, sliders[i].label, &v, sliders[i].lo,
                               sliders[i].hi, .step = 1, .show_value = true))
                    *sliders[i].v = (int)(v + 0.5f);
            }
            cui_pop_id(ui);
        }
    }
    bool zebra = A.prefs_draft.zebra, grid = A.prefs_draft.grid;
    bool contrast = A.prefs_draft.contrast, collapsed = A.prefs_draft.sidebar_collapsed;
    cui_row(ui, .width = CUI_FILL, .gap = 20, .wrap = true, .direction = CUI_DIRECTION_RTL) {
        if (cui_switch(ui, "ردیف‌های راه‌راه", &zebra)) A.prefs_draft.zebra = zebra;
        if (cui_switch(ui, "خطوط جدول", &grid)) A.prefs_draft.grid = grid;
        if (cui_switch(ui, "کنتراست بالا", &contrast)) A.prefs_draft.contrast = contrast;
        if (cui_switch(ui, "نوار کناری جمع‌شده", &collapsed))
            A.prefs_draft.sidebar_collapsed = collapsed;
    }
    cui_row(ui, .width = CUI_FILL, .gap = 12, .wrap = true, .align = CUI_ALIGN_CENTER,
            .direction = CUI_DIRECTION_RTL) {
        static const char *digits[2] = {"اعداد فارسی", "اعداد لاتین"};
        text_r(ui, "نمایش اعداد", 13, C_TEXT, 1);
        choice_control(ui, "ap-digits", digits, 2, &A.prefs_draft.digits);
        static const char *langs[2] = {"فارسی (راست‌چین)", "English (نام برند/جهت)"};
        text_r(ui, "زبان", 13, C_TEXT, 1);
        choice_control(ui, "ap-lang", langs, 2, &A.prefs_draft.language);
    }
    if (A.prefs_draft.digits == 1)
        text_r(ui, "توجه: قالب اعداد هسته فارسی است؛ گزینه لاتین در این نسخه فقط ذخیره می‌شود.",
               11, C_WARN, 0);
    /* Live preview */
    cui_box(ui, .dir = CUI_COLUMN, .width = CUI_FILL, .pad = 16, .gap = 8,
            .bg = C_SOFT, .radius = P_.radius, .direction = CUI_DIRECTION_RTL) {
        text_r(ui, "پیش‌نمایش: هلیوم — مدیریت کسب‌وکار", P_.font_size + 2, C_TEXT, 1);
        text_r(ui, "پیش‌نمایش متن با فونت وزیرمتن و حروف چسبیده فارسی.", P_.font_size, C_MUTED, 0);
        if (cui_button(ui, "دکمه پیش‌نمایش", .variant = CUI_BUTTON_PRIMARY)) {}
    }
    cui_row(ui, .width = CUI_FILL, .gap = 10, .wrap = true, .direction = CUI_DIRECTION_RTL) {
        if (cui_button(ui, "اعمال", .variant = CUI_BUTTON_PRIMARY))
            appearance_apply(ui);
        if (cui_button(ui, "ذخیره و بستن", .variant = CUI_BUTTON_OUTLINE)) {
            if (appearance_apply(ui)) { A.appearance_editing = 0; go("settings"); }
        }
        if (cui_button(ui, "انصراف", .variant = CUI_BUTTON_GHOST)) {
            A.prefs_draft = A.prefs;
            A.dark = A.prefs.theme_mode == 1;
            A.appearance_editing = 0;
            go("settings");
        }
        if (cui_button(ui, "بازنشانی به پیش‌فرض", .variant = CUI_BUTTON_GHOST)) {
            int keep_mode = A.prefs_draft.theme_mode;
            /* Reset the draft only (zoom back to 100%); saved prefs
             * stay untouched until Apply. */
            char saved[sizeof A.prefs];
            memcpy(saved, &A.prefs, sizeof saved);
            prefs_defaults();
            memcpy(&A.prefs, saved, sizeof saved);
            A.prefs_draft.theme_mode = keep_mode;
            A.accent_hex_input[0] = 0;
            set_status_ok("پیش‌نویس ظاهر بازنشانی شد؛ برای ذخیره «اعمال» را بزنید.");
        }
    }
    cui_separator(ui);
    cui_row(ui, .width = CUI_FILL, .gap = 10, .wrap = true, .align = CUI_ALIGN_CENTER,
            .direction = CUI_DIRECTION_RTL) {
        text_r(ui, "فایل تم (JSON)", 12, C_MUTED, 0);
        rtl_input(ui, "ap-theme-path", A.theme_path, sizeof A.theme_path,
                  "helium-theme.json", bp_small(ui) ? CUI_FILL : CUI_PX(280), 40, 0, 0, 0);
        if (cui_button(ui, "خروجی تم", .variant = CUI_BUTTON_OUTLINE)) {
            if (appearance_apply(ui)) {
                if (hl_theme_export(A.db, A.theme_path) == HL_OK)
                    set_status_ok("تم صادر شد.");
                else set_status_err();
            }
        }
        if (cui_button(ui, "ورود تم", .variant = CUI_BUTTON_OUTLINE)) {
            if (hl_theme_import(A.db, A.theme_path) == HL_OK) {
                A.prefs_loaded = 0;
                prefs_load();
                A.prefs_draft = A.prefs;
                snprintf(A.accent_hex_input, sizeof A.accent_hex_input, "%s",
                         A.prefs.accent_hex);
                set_status_ok("تم وارد و اعمال شد.");
            } else set_status_err();
        }
    }
    card_end(ui);
}

static void reports_view(cui_ctx *ui) {
    static const char *ids[] = {"report-contacts","report-sales","report-stock",
        "report-profit","report-balance","report-trial","report-ledger",
        "report-cash","report-returns",NULL};
    cui_box(ui, .dir = CUI_COLUMN, .width = CUI_FILL,
            .pad = hl_card_pad(resp_bp(ui)), .gap = 10, .bg = C_SURFACE,
            .border = 1, .border_color = C_BORDER,
            .radius = P_.radius + 4, .elevation = CUI_ELEVATION_RESTING,
            .direction = CUI_DIRECTION_RTL) {
        section_title(ui, CUI_ICON_CALENDAR, "بازه گزارش");
        report_range_controls(ui, "report-hub", NULL);
        text_r(ui, "بازه انتخاب‌شده روی گزارشی که باز می‌کنید اعمال می‌شود؛ خالی یعنی همه دوره‌ها. گزارش‌های وضعیت (بدهکاران، موجودی، ترازنامه، تراز آزمایشی) تا تاریخ پایان را نشان می‌دهند.",
               12, C_MUTED, 0);
    }
    cui_box(ui, .dir = CUI_GRID, .columns = 3,
            .min_column_width = zpx(240),
            .width = CUI_FILL, .gap = 16, .direction = CUI_DIRECTION_RTL) {
        for (int i = 0; ids[i]; i++) {
            const HlRoute *r = route_by_id(ids[i]);
            cui_box(ui, .dir = CUI_COLUMN, .pad = hl_card_pad(resp_bp(ui)), .gap = 10, .bg = C_SURFACE,
                    .border = 1, .border_color = C_BORDER,
                    .radius = P_.radius + 4, .elevation = CUI_ELEVATION_RESTING,
                    .direction = CUI_DIRECTION_RTL) {
                icon_tile(ui, CUI_ICON_CHART_BAR, 44);
                text_r(ui, r->title, 16, C_TEXT, 1);
                text_r(ui, hl_report_is_snapshot(r->id)
                               ? "وضعیت تا تاریخ پایان بازه"
                               : "تراکنش‌های بازه انتخاب‌شده",
                       12, C_MUTED, 0);
                cui_push_id(ui, r->id);
                if (cui_button(ui, "مشاهده گزارش", .variant = CUI_BUTTON_OUTLINE))
                    go(r->id);
                cui_pop_id(ui);
            }
        }
    }
}
static void print_view(cui_ctx *ui) {
    card_begin(ui, "print-card");
    invoice_brand_header(ui);
    char line[420];
    int64_t doc_id = A.sel_document_id;
    if (!doc_id) hl_latest_invoice_id(A.db, &doc_id);
    hl_document_info info;
    if (doc_id && hl_document_info_get(A.db, doc_id, &info) == HL_OK) {
        A.sel_document_id = doc_id;
        char date_fa[64];
        hl_fmt_date_fa(date_fa, sizeof date_fa, info.date);
        snprintf(line, sizeof line, "سند %s · %s · %s%s", info.number,
                 info.contact, date_fa,
                 !strcmp(info.status, "draft") ? " · پیش‌نویس" : "");
    } else snprintf(line, sizeof line, "سندی برای چاپ انتخاب نشده است.");
    text_r(ui, line, 13, C_MUTED, 0);
    if (doc_id && hl_document_info_get(A.db, doc_id, &info) == HL_OK &&
        (info.item_discount > 0 || info.discount > 0 || info.tax > 0)) {
        char pct[48], disc[64], idisc[64], taxv[64];
        hl_format_percent_bps(pct, sizeof pct, info.discount_bps);
        hl_format_money(disc, sizeof disc, info.discount);
        hl_format_money(idisc, sizeof idisc, info.item_discount);
        hl_format_money(taxv, sizeof taxv, info.tax);
        snprintf(line, sizeof line,
                 "تخفیف اقلام %s تومان · تخفیف کل %s (%s تومان) · مالیات %s تومان",
                 idisc, pct, disc, taxv);
        text_r(ui, line, 13, C_MUTED, 0);
    }
    cui_separator(ui);
    hl_table lt;
    if (doc_id && hl_document_lines_table(A.db, doc_id, &lt) == HL_OK) {
        static const char *heads[6] = {"کالا","تعداد","قیمت واحد",
                                       "تخفیف ٪","مبلغ تخفیف","جمع خالص"};
        render_grid(ui, &lt, heads, 6, "doc-lines");
        hl_table_free(&lt);
    }
    cui_separator(ui);
    text_r(ui, "مبلغ نهایی از اسناد ثبت‌شده محاسبه می‌شود. خروجی PDF با فونت وزیرمتن جاسازی‌شده ساخته می‌شود.",
           12, C_MUTED, 0);
    pdf_controls(ui);
    card_end(ui);
}
static const char *next_route(const char *id) {
    if (!strcmp(id, "dashboard")) return "sale-edit";
    if (!strcmp(id, "contacts")) return "contact-edit";
    if (!strcmp(id, "contact")) return "sale-edit";
    if (!strcmp(id, "sales")) return "sale-edit";
    if (!strcmp(id, "purchases")) return "purchase-edit";
    if (!strcmp(id, "returns")) return "return-edit";
    if (!strcmp(id, "products")) return "product-edit";
    if (!strcmp(id, "inventory")) return "stock-adjust";
    if (!strcmp(id, "payments")) return "payment-edit";
    if (!strcmp(id, "cash")) return "cash-edit"; /* cash.new != transfer */
    if (!strcmp(id, "expenses")) return "expense-edit";
    if (!strcmp(id, "cheques")) return "cheque-edit";
    if (!strcmp(id, "journal")) return "journal-edit";
    if (!strcmp(id, "invoice-view")) return NULL; /* correct dispatched by kind */
    if (!strcmp(id, "warehouses")) return "warehouses-new";
    if (!strcmp(id, "accounts")) return "account-edit";
    if (!strcmp(id, "users")) return "user-edit";
    return NULL;
}
static void page_action(const HlRoute *route) {
    if (!strcmp(route->id, "appearance")) return; /* handled in appearance view */
    if (A.locked && strcmp(route->id, "login")) { go("login"); return; }
    {
        char role[32] = "";
        current_role(role, sizeof role);
        if (!strcmp(role, "viewer") &&
            (!strcmp(route->kind, "invoice") || !strcmp(route->kind, "form") ||
             !strcmp(route->kind, "stock") || !strcmp(route->kind, "journal") ||
             !strcmp(route->id, "backup"))) {
            set_status_ok("نقش مشاهده‌گر اجازه ثبت ندارد.");
            return;
        }
        if (!strcmp(role, "accountant") &&
            (!strcmp(route->id, "users") || !strcmp(route->id, "fiscal") ||
             !strcmp(route->id, "backup") || !strcmp(route->id, "settings"))) {
            set_status_ok("حسابدار اجازه مدیریت کاربران، شبکه میزبان، پشتیبان، دوره مالی یا تنظیمات کسب‌وکار را ندارد.");
            return;
        }
    }
    if (!strcmp(route->id, "networking")) {
        A.net.lan_loaded = 0;
        set_status_ok("وضعیت شبکه بازخوانی شد.");
        return;
    }
    if (!strcmp(route->kind, "invoice")) { invoice_post(route, 0); return; }
    if (!strcmp(route->kind, "form") || !strcmp(route->kind, "stock") ||
        !strcmp(route->kind, "journal") || !strcmp(route->kind, "settings")) {
        form_save(route->id);
        return;
    }
    if (!strcmp(route->id, "backup")) {
        if (net_is_remote()) {
            set_status_ok("پشتیبان‌گیری و بازیابی فقط روی سیستم میزبان انجام می‌شود.");
            return;
        }
        char path[256], today[32];
        today_iso(today, sizeof today);
        snprintf(path, sizeof path, "helium-%s.db", today);
        if (hl_backup(A.db, path) == HL_OK) {
            char msg[240];
            snprintf(msg, sizeof msg, "پشتیبان ساخته شد: %.180s", path);
            set_status_ok(msg);
        } else set_status_err();
        return;
    }
    if (!strcmp(route->id, "print")) {
        export_invoice_pdf_ui();
        return;
    }
    if (!strcmp(route->kind, "report")) {
        export_report_pdf_ui(route);
        return;
    }
    if (!strcmp(route->kind, "reports")) {
        set_status_ok("یک گزارش را باز کنید؛ خروجی PDF و CSV داخل صفحه گزارش است.");
        return;
    }
    if (!strcmp(route->id, "invoice-view")) {
        dispatch_action("invoice-view.correct", HL_ENT_DOCUMENT,
                        A.sel_document_id, "invoice-view");
        return;
    }
    const char *next = next_route(route->id);
    if (next) request_nav(next);
}

/* --- route.action dispatch (contract v2 §0) --- */
static void request_nav(const char *route_id) {
    if (A.dirty && strcmp(ROUTES[A.route].id, route_id) != 0 &&
        strcmp(route_id, "login") != 0) {
        snprintf(A.pending_nav, sizeof A.pending_nav, "%s", route_id);
        return;
    }
    go(route_id);
}
static void open_document_detail(int64_t doc_id) {
    hl_document_info info;
    if (hl_document_info_get(A.db, doc_id, &info) != HL_OK) { set_status_err(); return; }
    A.sel_document_id = doc_id;
    const char *dest = hl_detail_route_for_doc_kind(info.kind);
    if (!strcmp(dest, "journal-detail")) {
        int64_t jid = 0;
        if (hl_find_journal_by_number(A.db, info.number, &jid) == HL_OK)
            A.sel_journal_id = jid;
    }
    go(dest);
}
static void dispatch_action(const char *action_id, int entity_kind,
                            int64_t entity_id, const char *origin_route) {
    int handler = HL_ACT_NONE;
    if (!hl_action_resolve(action_id, &handler)) {
        /* Missing handler = development assertion / release blocker. */
        assert(0 && "unregistered route.action");
        set_status_ok("این عملیات ثبت نشده است.");
        return;
    }
    HlActionPayload pl = {action_id, entity_kind, entity_id, origin_route, 0};
    (void)pl;
    const char *origin = origin_route ? origin_route : ROUTES[A.route].id;
    switch (handler) {
    case HL_ACT_NAV: {
        const char *target = !strcmp(action_id, "shell.overview") ||
                             strstr(action_id, ".overview") ? "dashboard"
                             : action_id + strlen("shell.nav-");
        request_nav(target);
        return;
    }
    case HL_ACT_SHELL:
        if (!strcmp(action_id, "shell.lock")) lock_session_ui();
        else if (!strcmp(action_id, "shell.logout")) logout_session_ui();
        else if (!strcmp(action_id, "shell.backup")) request_nav("backup");
        else if (!strcmp(action_id, "shell.notifications"))
            A.show_notifications = !A.show_notifications;
        else if (!strcmp(action_id, "shell.avatar"))
            A.profile_menu_req = 1;
        else if (!strcmp(action_id, "shell.profile")) {
            int64_t id = 0;
            if (hl_current_user_id(A.db, &id) == HL_OK && id) {
                A.sel_user_id = id;
                A.profile_filter = 0; A.profile_desc = 0;
                go("user-profile");
            } else set_status_ok("کاربر جاری مشخص نیست.");
        }
        else if (!strcmp(action_id, "shell.sidebar-toggle")) {
            A.prefs.sidebar_collapsed = !A.prefs.sidebar_collapsed;
            A.prefs_draft.sidebar_collapsed = A.prefs.sidebar_collapsed;
            prefs_save();
        } else if (!strcmp(action_id, "shell.theme")) {
            A.prefs.theme_mode = A.dark ? 0 : 1;
            A.dark = A.prefs.theme_mode == 1;
            A.prefs_draft.theme_mode = A.prefs.theme_mode;
            prefs_save();
        } else if (!strcmp(action_id, "shell.search")) {
            snprintf(A.focus_id, sizeof A.focus_id, "global-search");
            A.search_open = 1;
        }
        return;
    case HL_ACT_DASHBOARD:
        if (!strcmp(action_id, "dashboard.new-sale")) request_nav("sale-edit");
        else if (!strcmp(action_id, "dashboard.new-purchase")) request_nav("purchase-edit");
        else if (!strcmp(action_id, "dashboard.receipt")) {
            A.form_route[0] = 0; request_nav("payment-edit");
        } else if (!strcmp(action_id, "dashboard.return")) request_nav("return-edit");
        else if (!strcmp(action_id, "dashboard.new-product")) request_nav("product-edit");
        else if (!strcmp(action_id, "dashboard.net-sales")) request_nav("report-sales");
        else if (!strcmp(action_id, "dashboard.stock-value") ||
                 !strcmp(action_id, "dashboard.low-stock")) request_nav("inventory");
        else if (!strcmp(action_id, "dashboard.refresh"))
            set_status_ok("داده‌های داشبورد از دفتر ثبت‌شده بازخوانی شد.");
        else request_nav("report-contacts"); /* receivables/payables/overdue */
        return;
    case HL_ACT_PRIMARY: {
        if (!strcmp(action_id, "cash.transfer")) {
            if (entity_id) A.pick_cash_id = entity_id;
            A.form_route[0] = 0;
            request_nav("cash-transfer");
            return;
        }
        const HlRoute *r = route_by_id(origin);
        page_action(r);
        return;
    }
    case HL_ACT_ROW_DETAIL: {
        if (!strcmp(origin, "contacts")) { A.sel_contact_id = entity_id; A.contact_tab = 0; A.buyer_filter = 0; A.buyer_desc = 0; go("contact"); }
        else if (!strcmp(origin, "products")) {
            /* Product detail is distinct from Kardex. */
            dispatch_action("products.edit", HL_ENT_PRODUCT, entity_id, origin);
        } else if (!strcmp(origin, "journal")) {
            A.sel_journal_id = entity_id; go("journal-detail");
        } else if (!strcmp(origin, "cash")) {
            A.sel_cash_id = entity_id;
            hl_named accts[64]; int na = 0; hl_list_cash_accounts(A.db, accts, 64, &na);
            for (int i = 0; i < na; i++) if (accts[i].id == entity_id) {
                char buf[64], msg[300];
                hl_format_money(buf, sizeof buf, accts[i].balance);
                snprintf(msg, sizeof msg, "حساب %s — موجودی %s تومان. برای جابه‌جایی «انتقال» را بزنید.",
                         accts[i].name, buf);
                set_status_ok(msg);
            }
        } else if (!strcmp(origin, "cheques")) {
            A.sel_cheque_id = entity_id;
            set_status_ok("چک انتخاب شد؛ وضعیت از چرخه عمر آن می‌آید و با «وصول» تغییر می‌کند.");
        } else if (!strcmp(origin, "warehouses")) {
            set_status_ok("انبار انتخاب شد؛ موجودی آن در «موجودی انبار» دیده می‌شود.");
            go("inventory");
        } else if (!strcmp(origin, "accounts")) go("report-ledger");
        else if (!strcmp(origin, "inventory") || !strcmp(origin, "report-stock") ||
                 !strcmp(origin, "report-returns")) {
            A.sel_product_id = entity_id; go("stock-ledger");
        } else if (!strcmp(origin, "report-contacts")) {
            /* entity resolution by name happens in table; fallback list */
            go("contacts");
        } else if (!strcmp(origin, "backup"))
            set_status_ok("آخرین پشتیبان در جدول بالا از تنظیمات خوانده شده است.");
        else if (!strcmp(origin, "users")) {
            /* entity_id 0 is the unassigned bucket only when the row
             * resolved to it; unresolved rows are other users a
             * non-owner may not open (core enforces this too). */
            hl_user_profile prof;
            if (hl_user_profile_get(A.db, entity_id, &prof) == HL_OK) {
                A.sel_user_id = entity_id;
                A.profile_filter = 0; A.profile_desc = 0;
                go("user-profile");
            } else set_status_ok("فقط مالک می‌تواند پروفایل کاربران دیگر را ببیند؛ پروفایل خودتان از منوی بالا در دسترس است.");
        }
        else if (entity_id) open_document_detail(entity_id);
        else set_status_ok("رکوردی برای نمایش جزئیات انتخاب نشده است.");
        return;
    }
    case HL_ACT_ROW_KARDEX:
        A.sel_product_id = entity_id; go("stock-ledger"); return;
    case HL_ACT_ROW_EDIT: {
        if (!strcmp(origin, "contacts")) {
            A.sel_contact_id = entity_id;
            snprintf(A.form_route, sizeof A.form_route, "contact-edit");
            for (int k = 0; k < 12; k++) A.form[k][0] = 0;
            hl_buyer_profile bp;
            if (hl_buyer_profile_get(A.db, entity_id, &bp) == HL_OK) {
                snprintf(A.form[0], sizeof A.form[0], "%s", bp.name);
                snprintf(A.form[1], sizeof A.form[1], "%s",
                         !strcmp(bp.kind, "supplier") ? "تأمین‌کننده" :
                         !strcmp(bp.kind, "both") ? "هر دو" : "مشتری");
                snprintf(A.form[2], sizeof A.form[2], "%s",
                         bp.mobile[0] ? bp.mobile : bp.phone);
                snprintf(A.form[3], sizeof A.form[3], "%s", bp.national_id);
                snprintf(A.form[4], sizeof A.form[4], "%s", bp.company);
                snprintf(A.form[5], sizeof A.form[5], "%s", bp.phone);
                snprintf(A.form[9], sizeof A.form[9], "%s", bp.address);
                snprintf(A.form[10], sizeof A.form[10], "%s", bp.tax_id);
            }
            go("contact-edit");
        } else if (!strcmp(origin, "products")) {
            A.sel_product_id = entity_id;
            snprintf(A.form_route, sizeof A.form_route, "product-edit");
            for (int k = 0; k < 12; k++) A.form[k][0] = 0;
            hl_product_info ps[64]; int np = 0; hl_list_products(A.db, ps, 64, &np);
            for (int i = 0; i < np; i++) if (ps[i].id == entity_id) {
                snprintf(A.form[0], sizeof A.form[0], "%s", ps[i].name);
                snprintf(A.form[1], sizeof A.form[1], "%s", ps[i].sku);
                snprintf(A.form[2], sizeof A.form[2], "%s", ps[i].barcode);
                snprintf(A.form[6], sizeof A.form[6], "%lld", (long long)ps[i].purchase_price);
                snprintf(A.form[7], sizeof A.form[7], "%lld", (long long)ps[i].sale_price);
            }
            go("product-edit");
        }
        return;
    }
    case HL_ACT_ROW_ARCHIVE: {
        char role[32] = ""; current_role(role, sizeof role);
        if (!strcmp(role, "viewer")) {
            set_status_ok("نقش مشاهده‌گر اجازه ثبت ندارد.");
            return;
        }
        int reactivate = strstr(action_id, ".reactivate") != NULL;
        int rc = !strcmp(origin, "contacts")
            ? hl_set_contact_archived(A.db, entity_id, !reactivate)
            : hl_set_product_active(A.db, entity_id, reactivate);
        if (rc == HL_OK) set_status_ok(reactivate ? "رکورد فعال شد." : "رکورد بایگانی شد.");
        else set_status_err();
        return;
    }
    case HL_ACT_ROW_DUPLICATE: {
        char role[32] = ""; current_role(role, sizeof role);
        if (!strcmp(role, "viewer")) {
            set_status_ok("نقش مشاهده‌گر اجازه ثبت ندارد.");
            return;
        }
        int64_t draft = 0;
        if (hl_duplicate_document(A.db, entity_id, &draft) == HL_OK)
            set_status_ok("پیش‌نویس جدید از روی سند ساخته شد (بدون پیوند پرداخت/مرجوعی).");
        else set_status_err();
        return;
    }
    case HL_ACT_ROW_VOID:
    case HL_ACT_ROW_DELETE:
    case HL_ACT_ROW_SETTLE: {
        char role[32] = ""; current_role(role, sizeof role);
        if (!strcmp(role, "viewer")) {
            set_status_ok("نقش مشاهده‌گر اجازه ثبت ندارد.");
            return;
        }
        A.confirm_kind = handler == HL_ACT_ROW_VOID ? 1 :
                         handler == HL_ACT_ROW_DELETE ? 2 : 3;
        A.confirm_entity = entity_id;
        return;
    }
    case HL_ACT_CONTACT: {
        A.sel_contact_id = entity_id;
        if (!strcmp(action_id, "contact.new-sale")) go("sale-edit");
        else if (!strcmp(action_id, "contact.new-purchase")) go("purchase-edit");
        else if (!strcmp(action_id, "contact.receive") ||
                 !strcmp(action_id, "contact.pay")) {
            A.pick_contact_id = entity_id; A.form_route[0] = 0;
            go("payment-edit");
            /* direction preset after form_init on next frame via form[0] */
            snprintf(A.form[0], sizeof A.form[0], "%s",
                     !strcmp(action_id, "contact.receive") ? "دریافت" : "پرداخت");
            snprintf(A.form_route, sizeof A.form_route, "payment-edit");
        } else if (!strcmp(action_id, "contact.return")) go("return-edit");
        else if (!strcmp(action_id, "contact.edit"))
            dispatch_action("contacts.edit", HL_ENT_CONTACT, entity_id, "contacts");
        else if (!strcmp(action_id, "contact.overview")) go("contacts");
        else if (!strcmp(action_id, "contact.detail")) open_document_detail(entity_id);
        else if (!strcmp(action_id, "contact.ledger-tab")) A.contact_tab = 0;
        else if (!strcmp(action_id, "contact.invoices-tab")) A.contact_tab = 1;
        else if (!strcmp(action_id, "contact.payments-tab")) A.contact_tab = 2;
        else if (!strcmp(action_id, "contact.returns-tab")) A.contact_tab = 3;
        else if (!strcmp(action_id, "contact.info-tab")) A.contact_tab = 4;
        return;
    }
    case HL_ACT_DETAIL: {
        hl_document_info info;
        if (hl_document_info_get(A.db, entity_id, &info) != HL_OK) {
            set_status_err(); return;
        }
        A.sel_document_id = entity_id;
        if (!strcmp(action_id, "invoice-view.correct")) {
            const char *editor = hl_editor_route_for_doc_kind(info.kind);
            if (!editor)
                set_status_ok("این نوع سند ویرایشگر اصلاح ندارد؛ از ابطال/سند برگشتی استفاده کنید.");
            else if (!strcmp(info.status, "posted"))
                set_status_ok("اصلاح سند قطعی نیازمند نسخه اصلاحی است که هنوز پیاده نشده؛ سند قطعی مستقیم ویرایش نمی‌شود.");
            else { A.sel_contact_id = info.contact_id; go(editor); }
        } else if (!strcmp(action_id, "invoice-view.duplicate")) {
            int64_t draft = 0;
            if (hl_duplicate_document(A.db, entity_id, &draft) == HL_OK)
                set_status_ok("پیش‌نویس جدید ساخته شد.");
            else set_status_err();
        } else if (!strcmp(action_id, "invoice-view.return")) {
            A.sel_contact_id = info.contact_id; go("return-edit");
        } else if (!strcmp(action_id, "invoice-view.settle")) {
            A.sel_contact_id = info.contact_id;
            A.pick_contact_id = info.contact_id;
            A.form_route[0] = 0; go("payment-edit");
            snprintf(A.form[0], sizeof A.form[0], "%s",
                     info.kind == HL_DOC_PURCHASE ? "پرداخت" : "دریافت");
            snprintf(A.form_route, sizeof A.form_route, "payment-edit");
        } else if (!strcmp(action_id, "invoice-view.source"))
            open_document_detail(entity_id);
        else if (!strcmp(action_id, "invoice-view.history")) go("audit");
        else if (!strcmp(action_id, "invoice-view.print")) go("print");
        else if (!strcmp(action_id, "invoice-view.void")) {
            A.confirm_kind = 1; A.confirm_entity = entity_id;
        } else if (!strcmp(action_id, "invoice-view.delete")) {
            A.confirm_kind = 2; A.confirm_entity = entity_id;
        }
        return;
    }
    case HL_ACT_FORM_SAVE:
        form_save(origin); return;
    case HL_ACT_INVOICE_POST:
        invoice_post(route_by_id(origin), 0); return;
    case HL_ACT_INVOICE_DRAFT:
        invoice_post(route_by_id(origin), 1); return;
    case HL_ACT_PICKER:
        if (!strcmp(action_id, "picker.cancel")) A.picker_kind = 0;
        return;
    case HL_ACT_APPEARANCE:
        if (!strcmp(action_id, "shell.zoom-in"))
            zoom_set_persisted(hl_zoom_step(P_.scale, +1));
        else if (!strcmp(action_id, "shell.zoom-out"))
            zoom_set_persisted(hl_zoom_step(P_.scale, -1));
        else if (!strcmp(action_id, "shell.zoom-reset"))
            zoom_set_persisted(HL_ZOOM_DEFAULT);
        /* other appearance actions handled in appearance_view */
        return;
    case HL_ACT_CONFIRM: {
        if (!strcmp(action_id, "dirty-dialog.discard")) {
            char target[48];
            snprintf(target, sizeof target, "%s", A.pending_nav);
            A.pending_nav[0] = 0; A.dirty = 0;
            if (target[0]) go(target);
            return;
        }
        int kind = A.confirm_kind; int64_t eid = A.confirm_entity;
        A.confirm_kind = 0; A.confirm_entity = 0;
        if (kind == 1) {
            if (hl_void_document(A.db, eid, "ابطال با تأیید کاربر") == HL_OK)
                set_status_ok("سند باطل و برگشت آن ثبت شد.");
            else set_status_err();
        } else if (kind == 2) {
            if (hl_delete_draft(A.db, eid) == HL_OK) {
                set_status_ok("پیش‌نویس حذف شد.");
                if (A.sel_document_id == eid) A.sel_document_id = 0;
            } else set_status_err();
        } else if (kind == 4) {
            if (hl_attachment_delete(A.db, eid) == HL_OK) {
                set_status_ok("اسکرین‌شات پرداخت حذف شد.");
                if (A.att_viewer_id == eid) A.att_viewer_id = 0;
                for (int i = 0; i < 64; i++)
                    if (A.att_tex[i].id == eid) A.att_tex[i].id = 0;
            } else set_status_err();
        } else if (kind == 3) {
            char today[32]; today_iso(today, sizeof today);
            int64_t cash = A.pick_cash_id;
            if (hl_settle_cheque(A.db, eid, cash, today) == HL_OK)
                set_status_ok("چک وصول و سند آن ثبت شد.");
            else set_status_err();
        }
        return;
    }
    case HL_ACT_CANCEL:
        A.confirm_kind = 0; A.confirm_entity = 0; A.pending_nav[0] = 0;
        return;
    case HL_ACT_ONBOARDING:
        ob_action(action_id);
        return;
    case HL_ACT_NETWORKING:
        net_action(action_id, entity_id);
        return;
    default:
        assert(0 && "handler without implementation");
        set_status_ok("این عملیات پیاده نشده است.");
        return;
    }
}


/* --- Networking GUI: host server + client connect -------------------
 * Config (non-secret) lives in the app data dir, separate from the
 * business DB. The client password is never persisted and is wiped
 * after every connect attempt. Fingerprint confirmation happens
 * after a password-free probe and before any password is sent. */
static int net_is_remote(void) { return A.db && hl_db_is_remote(A.db); }
static void net_wipe_pw(void) {
    volatile char *v = A.net.client_pw;
    for (size_t i = 0; i < sizeof A.net.client_pw; i++) v[i] = 0;
}
static const char *net_error_fa(const char *err) {
    if (!err) return "عملیات شبکه انجام نشد.";
    if (strstr(err, "fingerprint"))
        return "اثر انگشت میزبان با مقدار تأییدشده یکسان نیست؛ اتصال متوقف شد و رمز عبور ارسال نشد.";
    if (strstr(err, "invalid credentials"))
        return "نام کاربری یا رمز عبور صحیح نیست. حساب شبکه‌ای باید روی میزبان رمز عبور داشته باشد؛ از مالک بخواهید در «کاربران و دسترسی» برای حساب رمز تعیین کند.";
    if (strstr(err, "port in use"))
        return "درگاه میزبان در حال استفاده است یا در دسترس نیست؛ درگاه دیگری انتخاب کنید.";
    if (strstr(err, "OpenSSL"))
        return "شبکه در این ساخت فعال نیست، چون OpenSSL یافت نشد؛ اتصال ناامن جایگزین نمی‌شود.";
    if (strstr(err, "certificate"))
        return "گواهی میزبان خراب، ناقص یا ناسازگار است و خودکار جایگزین نمی‌شود.";
    if (strstr(err, "permission"))
        return "نقش شما اجازه این عملیات را ندارد.";
    if (strstr(err, "unreachable") || strstr(err, "lost"))
        return "میزبان در دسترس نیست؛ نشانی، درگاه، روشن بودن سیستم میزبان، شبکه محلی و دیوار آتش را بررسی کنید.";
    return "عملیات شبکه انجام نشد؛ تنظیمات را بررسی و دوباره تلاش کنید.";
}
static void net_set_error(const char *err) {
    snprintf(A.net.error, sizeof A.net.error, "%s", net_error_fa(err));
    snprintf(A.ob.error, sizeof A.ob.error, "%.250s", A.net.error);
    set_status_ok(A.net.error);
}
static int net_parse_port(const char *text, int fallback) {
    if (!text || !*text) return fallback;
    char *end = NULL;
    long v = strtol(text, &end, 10);
    if (!end || *end || v < 1 || v > 65535) return 0;
    return (int)v;
}
static void net_paths_init(void) {
    if (A.net.loaded) return;
    A.net.loaded = 1;
    hl_plat_user_data_dir(A.net.data_dir, sizeof A.net.data_dir);
    hl_plat_ensure_parents(A.net.data_dir);
    hl_plat_mkdir(A.net.data_dir);
    snprintf(A.net.config_path, sizeof A.net.config_path, "%s/network.conf",
             A.net.data_dir);
    snprintf(A.net.cert_dir, sizeof A.net.cert_dir, "%s/network-host",
             A.net.data_dir);
    snprintf(A.net.client_settings_path,
             sizeof A.net.client_settings_path, "%s/client-settings.conf",
             A.net.data_dir);
    hl_net_config_load(A.net.config_path, &A.net.cfg);
    snprintf(A.net.host_port, sizeof A.net.host_port, "%d",
             A.net.cfg.host_port);
    snprintf(A.net.client_host, sizeof A.net.client_host, "%s",
             A.net.cfg.client_host);
    snprintf(A.net.client_port, sizeof A.net.client_port, "%d",
             A.net.cfg.client_port);
    snprintf(A.net.client_user, sizeof A.net.client_user, "%s",
             A.net.cfg.client_username);
    snprintf(A.net.device, sizeof A.net.device, "%s",
             A.net.cfg.device_name);
    if (!A.net.device[0]) {
        const char *host = getenv("HOSTNAME");
        if (!host || !*host) host = getenv("COMPUTERNAME");
        snprintf(A.net.device, sizeof A.net.device, "%s",
                 host && *host ? host : "Helium");
    }
}
static int net_save_cfg(void) {
    net_paths_init();
    int hp = net_parse_port(A.net.host_port, HL_NET_DEFAULT_PORT);
    int cp = net_parse_port(A.net.client_port, HL_NET_DEFAULT_PORT);
    if (hp) A.net.cfg.host_port = hp;
    if (cp) A.net.cfg.client_port = cp;
    snprintf(A.net.cfg.client_host, sizeof A.net.cfg.client_host, "%s",
             A.net.client_host);
    snprintf(A.net.cfg.client_username, sizeof A.net.cfg.client_username,
             "%s", A.net.client_user);
    snprintf(A.net.cfg.device_name, sizeof A.net.cfg.device_name, "%s",
             A.net.device);
    return hl_net_config_save(A.net.config_path, &A.net.cfg);
}
static void net_probe_invalidate_if_stale(void) {
    if (!A.net.probe_ok) return;
    int port = net_parse_port(A.net.client_port, 0);
    if (strcmp(A.net.probe_host, A.net.client_host) || port != A.net.probe_port) {
        A.net.probe_ok = 0;
        A.net.fp_confirmed = 0;
        A.net.fp_mismatch = 0;
        A.net.probe_fp[0] = 0;
        A.net.probe_biz[0] = 0;
    }
}
static int net_probe(void) {
    net_paths_init();
    A.net.error[0] = 0;
    A.ob.error[0] = 0;
    if (!hl_net_available()) {
        net_set_error("networking not built: OpenSSL not found");
        return 0;
    }
    int port = net_parse_port(A.net.client_port, 0);
    if (!A.net.client_host[0] || !port) {
        snprintf(A.net.error, sizeof A.net.error,
                 "نشانی میزبان و درگاه معتبر (۱ تا ۶۵۵۳۵) را وارد کنید.");
        snprintf(A.ob.error, sizeof A.ob.error, "%.250s", A.net.error);
        return 0;
    }
    hl_net_host_info info;
    char err[256] = "";
    if (hl_net_probe(A.net.client_host, port, 8000, &info, err,
                     sizeof err) != HL_OK) {
        A.net.probe_ok = 0;
        net_set_error(err);
        return 0;
    }
    snprintf(A.net.probe_host, sizeof A.net.probe_host, "%s",
             A.net.client_host);
    A.net.probe_port = port;
    snprintf(A.net.probe_fp, sizeof A.net.probe_fp, "%s", info.fingerprint);
    snprintf(A.net.probe_biz, sizeof A.net.probe_biz, "%s",
             info.business_name);
    A.net.probe_ok = 1;
    A.net.fp_mismatch = 0;
    A.net.fp_confirmed = 0;
    if (A.net.cfg.pinned_fingerprint[0]) {
        if (!strcmp(A.net.cfg.pinned_fingerprint, info.fingerprint))
            A.net.fp_confirmed = 1;
        else
            A.net.fp_mismatch = 1;
    }
    net_save_cfg();
    if (A.net.fp_mismatch)
        snprintf(A.net.error, sizeof A.net.error,
                 "هشدار: اثر انگشت این میزبان با اثر انگشت ذخیره‌شده یکسان نیست. فقط اگر از تغییر گواهی میزبان مطمئن هستید آن را تأیید کنید.");
    else if (A.net.fp_confirmed)
        set_status_ok("میزبان پیدا شد و اثر انگشت آن با مقدار ذخیره‌شده یکسان است.");
    else
        set_status_ok("میزبان پیدا شد؛ اثر انگشت را با صفحه میزبان مقایسه و تأیید کنید.");
    return 1;
}
static void net_confirm_fingerprint(void) {
    net_probe_invalidate_if_stale();
    if (!A.net.probe_ok) {
        if (!net_probe()) return;
    }
    snprintf(A.net.cfg.pinned_fingerprint,
             sizeof A.net.cfg.pinned_fingerprint, "%s", A.net.probe_fp);
    A.net.fp_confirmed = 1;
    A.net.fp_mismatch = 0;
    A.net.error[0] = 0;
    A.ob.error[0] = 0;
    net_save_cfg();
    set_status_ok("اثر انگشت میزبان تأیید و ذخیره شد.");
}
static void net_connect(void) {
    net_paths_init();
    net_probe_invalidate_if_stale();
    if (!A.net.probe_ok) {
        /* Probe first; never send the password before confirmation. */
        if (net_probe() && !A.net.fp_confirmed)
            snprintf(A.net.error, sizeof A.net.error,
                     "ابتدا اثر انگشت میزبان را با صفحه سیستم میزبان مقایسه و تأیید کنید؛ رمز عبور هنوز ارسال نشده است.");
        return;
    }
    if (A.net.fp_mismatch || !A.net.fp_confirmed) {
        snprintf(A.net.error, sizeof A.net.error,
                 "اثر انگشت میزبان تأیید نشده است؛ رمز عبور ارسال نشد.");
        snprintf(A.ob.error, sizeof A.ob.error, "%.250s", A.net.error);
        return;
    }
    if (!A.net.client_user[0] || !A.net.client_pw[0]) {
        snprintf(A.net.error, sizeof A.net.error,
                 "نام کاربری و رمز عبور حساب روی میزبان را وارد کنید. حساب شبکه‌ای باید رمز عبور داشته باشد.");
        snprintf(A.ob.error, sizeof A.ob.error, "%.250s", A.net.error);
        return;
    }
    if (A.net.server) {
        snprintf(A.net.error, sizeof A.net.error,
                 "این سیستم هم‌اکنون میزبان است؛ پیش از اتصال به میزبان دیگر، سرور میزبان را خاموش کنید.");
        return;
    }
    hl_net_connect_opts opts;
    memset(&opts, 0, sizeof opts);
    opts.host = A.net.client_host;
    opts.port = A.net.probe_port;
    opts.username = A.net.client_user;
    opts.password = A.net.client_pw;
    opts.device_name = A.net.device;
    opts.expected_fingerprint = A.net.probe_fp;
    opts.local_settings_path = A.net.client_settings_path;
    opts.timeout_ms = 8000;
    hl_db *remote = NULL;
    char err[256] = "";
    int rc = hl_net_connect(&opts, &remote, err, sizeof err);
    net_wipe_pw();
    if (rc != HL_OK || !remote) {
        net_set_error(err);
        return;
    }
    if (A.db) hl_close(A.db);
    A.db = remote;
    hl_net_client_info ci;
    memset(&ci, 0, sizeof ci);
    hl_net_client_info_get(A.db, &ci);
    snprintf(A.auth_user, sizeof A.auth_user, "%s", ci.username);
    A.authenticated = 1;
    A.locked = 0;
    A.net.cfg.mode = 1;
    snprintf(A.net.cfg.pinned_fingerprint,
             sizeof A.net.cfg.pinned_fingerprint, "%s", A.net.probe_fp);
    net_save_cfg();
    A.prefs_loaded = 0;
    prefs_load();
    A.net.error[0] = 0;
    A.ob.error[0] = 0;
    char msg[384];
    snprintf(msg, sizeof msg, "به میزبان «%s» با نقش %s متصل شدید.",
             ci.business_name, role_fa(ci.role));
    set_status_ok(msg);
    go("dashboard");
}
static void net_disconnect_to_connect(const char *msg) {
    if (A.db && hl_db_is_remote(A.db)) {
        hl_close(A.db);
        A.db = NULL;
    }
    net_wipe_pw();
    A.authenticated = 0;
    A.locked = 1;
    A.profile_menu_req = 2;
    A.net.probe_ok = 0;
    A.net.fp_confirmed = 0;
    if (msg) {
        snprintf(A.net.error, sizeof A.net.error, "%s", msg);
        set_status_ok(msg);
    }
    go("connect-host");
}
static void net_enter_local(void) {
    net_paths_init();
    if (A.db && hl_db_is_remote(A.db)) {
        hl_close(A.db);
        A.db = NULL;
    }
    net_wipe_pw();
    A.net.cfg.mode = 0;
    net_save_cfg();
    A.authenticated = 0;
    A.locked = 0;
    hl_workspace_info ws;
    hl_workspace_inspect(A.db_path, &ws);
    if (ws.state == HL_START_ERROR) {
        if (A.db) { hl_close(A.db); A.db = NULL; }
        go("startup-error");
        return;
    }
    if (ws.state == HL_START_WELCOME || !ws.configured) {
        if (A.db) { hl_close(A.db); A.db = NULL; }
        go("welcome");
        set_status_ok("حالت محلی فعال است؛ فضای کاری محلی حذف نشده است.");
        return;
    }
    if (!A.db) {
        char err[256] = "";
        A.db = hl_open(A.db_path, err, sizeof err);
        if (!A.db) {
            go("startup-error");
            return;
        }
        A.prefs_loaded = 0;
        prefs_load();
        manifest_write(A.db_path);
    }
    hl_workspace_info st;
    hl_startup_state(A.db, &st);
    snprintf(A.ob.login_business, sizeof A.ob.login_business, "%s",
             st.business_name);
    snprintf(A.ob.login_user, sizeof A.ob.login_user, "%s", st.username);
    if (st.state == HL_START_LOGIN) {
        A.locked = 1;
        go("login");
    } else if (st.state == HL_START_ACCOUNT_SELECT) {
        go("no-password");
    } else {
        snprintf(A.auth_user, sizeof A.auth_user, "%s", st.username);
        A.authenticated = 1;
        if (st.username[0]) hl_session_start(A.db, st.username);
        go("dashboard");
    }
    set_status_ok("حالت محلی فعال است؛ فضای کاری محلی حذف نشده است.");
    /* Resume host autostart if it was configured. */
    if (A.net.cfg.host_enabled && A.net.cfg.host_autostart && !A.net.server) {
        char err[256] = "";
        hl_net_server_opts sopts = {A.db_path, A.net.cert_dir,
                                    A.net.cfg.host_port};
        if (hl_net_server_start(&sopts, &A.net.server, err,
                                sizeof err) != HL_OK)
            net_set_error(err);
    }
}
static int net_host_start_as(int check_role) {
    net_paths_init();
    A.net.error[0] = 0;
    if (!hl_net_available()) {
        net_set_error("networking not built: OpenSSL not found");
        return 0;
    }
    if (net_is_remote() || !A.db || !hl_is_configured(A.db)) {
        snprintf(A.net.error, sizeof A.net.error,
                 "میزبان فقط روی سیستم دارای فضای کاری محلی فعال می‌شود.");
        return 0;
    }
    if (check_role) {
        char role[32] = "";
        current_role(role, sizeof role);
        if (strcmp(role, "owner")) {
            snprintf(A.net.error, sizeof A.net.error,
                     "فقط مالک می‌تواند میزبان شبکه را مدیریت کند.");
            return 0;
        }
    }
    int port = net_parse_port(A.net.host_port, 0);
    if (!port) {
        snprintf(A.net.error, sizeof A.net.error,
                 "درگاه میزبان باید بین ۱ تا ۶۵۵۳۵ باشد.");
        return 0;
    }
    if (A.net.server) {
        if (hl_net_server_port(A.net.server) == port) return 1;
        hl_net_server_stop(A.net.server);
        A.net.server = NULL;
    }
    hl_net_server_opts sopts = {A.db_path, A.net.cert_dir, port};
    char err[256] = "";
    if (hl_net_server_start(&sopts, &A.net.server, err, sizeof err) != HL_OK) {
        A.net.server = NULL;
        net_set_error(err);
        return 0;
    }
    A.net.cfg.host_enabled = 1;
    A.net.cfg.host_port = port;
    A.net.cfg.mode = 0;
    net_save_cfg();
    hl_net_server_fingerprint(A.net.server, A.net.host_fp,
                              sizeof A.net.host_fp);
    A.net.lan_loaded = 0;
    set_status_ok("میزبان شبکه فعال شد؛ حسابداران می‌توانند از شبکه محلی وصل شوند.");
    return 1;
}
static int net_host_start(void) { return net_host_start_as(1); }
static void net_host_stop(void) {
    if (A.net.server) {
        hl_net_server_stop(A.net.server);
        A.net.server = NULL;
    }
    A.net.cfg.host_enabled = 0;
    net_save_cfg();
    set_status_ok("میزبان شبکه خاموش شد؛ حسابداران متصل قطع شدند.");
}
static void net_action(const char *action_id, int64_t entity_id) {
    net_paths_init();
    if (!strcmp(action_id, "networking.host-toggle")) {
        if (A.net.server) net_host_stop();
        else net_host_start();
    } else if (!strcmp(action_id, "networking.host-apply")) {
        net_host_start();
    } else if (!strcmp(action_id, "networking.probe") ||
               !strcmp(action_id, "connect-host.probe")) {
        net_probe();
    } else if (!strcmp(action_id, "networking.confirm-fingerprint") ||
               !strcmp(action_id, "connect-host.confirm-fingerprint")) {
        net_confirm_fingerprint();
    } else if (!strcmp(action_id, "networking.connect") ||
               !strcmp(action_id, "connect-host.connect")) {
        net_connect();
    } else if (!strcmp(action_id, "networking.disconnect")) {
        net_disconnect_to_connect("از میزبان جدا شدید.");
    } else if (!strcmp(action_id, "networking.local-mode") ||
               !strcmp(action_id, "connect-host.local-mode")) {
        net_enter_local();
    } else if (!strcmp(action_id, "networking.disconnect-client")) {
        if (A.net.server &&
            hl_net_server_disconnect(A.net.server, entity_id) == HL_OK)
            set_status_ok("حسابدار انتخاب‌شده از میزبان قطع شد.");
        else
            set_status_ok("آن اتصال دیگر فعال نیست.");
    } else if (!strcmp(action_id, "connect-host.exit")) {
        cui_app_quit(NULL);
    }
}
static void net_field(cui_ctx *ui, const char *label, const char *id,
                      char *buf, size_t cap, int rtl, int password) {
    cui_column(ui, .gap = 5, .direction = CUI_DIRECTION_RTL) {
        text_r(ui, label, 12, C_MUTED, 0);
        rtl_input(ui, id, buf, cap, label, CUI_FILL, 40, rtl, password, 0);
    }
}
static void net_fingerprint_text(cui_ctx *ui, const char *fp) {
    /* Two LTR lines so the full fingerprint is readable/comparable. */
    char first[64] = "", second[64] = "";
    size_t n = strlen(fp);
    size_t cut = n / 2;
    while (cut > 0 && fp[cut] != ':') cut--;
    if (cut == 0 || cut >= sizeof first) cut = n < sizeof first ? n : sizeof first - 1;
    memcpy(first, fp, cut);
    snprintf(second, sizeof second, "%s", fp[cut] == ':' ? fp + cut + 1 : fp + cut);
    cui_text(ui, first, .size = 12, .color = C_TEXT,
             .align = CUI_TEXT_RIGHT, .direction = CUI_DIRECTION_LTR);
    if (second[0])
        cui_text(ui, second, .size = 12, .color = C_TEXT,
                 .align = CUI_TEXT_RIGHT, .direction = CUI_DIRECTION_LTR);
}
static void net_client_fields(cui_ctx *ui, const char *prefix) {
    char id[80];
    int stacked = bp_stacked(ui);
    cui_box(ui, .dir = CUI_GRID, .columns = 2,
            .min_column_width = zpx(stacked ? 600 : 240),
            .width = CUI_FILL, .gap = 12, .direction = CUI_DIRECTION_RTL) {
        snprintf(id, sizeof id, "%s-host", prefix);
        net_field(ui, "نشانی یا نام میزبان", id, A.net.client_host,
                  sizeof A.net.client_host, 0, 0);
        snprintf(id, sizeof id, "%s-port", prefix);
        net_field(ui, "درگاه میزبان", id, A.net.client_port,
                  sizeof A.net.client_port, 0, 0);
        snprintf(id, sizeof id, "%s-user", prefix);
        net_field(ui, "نام کاربری روی میزبان", id, A.net.client_user,
                  sizeof A.net.client_user, 0, 0);
        snprintf(id, sizeof id, "%s-device", prefix);
        net_field(ui, "نام این دستگاه", id, A.net.device,
                  sizeof A.net.device, 1, 0);
    }
    snprintf(id, sizeof id, "%s-password", prefix);
    net_field(ui, "رمز عبور (ذخیره نمی‌شود)", id, A.net.client_pw,
              sizeof A.net.client_pw, 0, 1);
    net_probe_invalidate_if_stale();
    if (A.net.probe_ok) {
        char line[256];
        snprintf(line, sizeof line, "کسب‌وکار میزبان: %s",
                 A.net.probe_biz[0] ? A.net.probe_biz : "—");
        text_r(ui, line, 13, C_TEXT, 1);
        text_r(ui, "اثر انگشت گواهی میزبان (با صفحه میزبان مقایسه کنید):",
               12, C_MUTED, 0);
        net_fingerprint_text(ui, A.net.probe_fp);
        if (A.net.fp_mismatch)
            text_r(ui, "هشدار: این اثر انگشت با مقدار ذخیره‌شده قبلی یکسان نیست.",
                   13, C_DANGER, 1);
        else if (A.net.fp_confirmed)
            text_r(ui, "اثر انگشت تأیید و ذخیره شده است.", 13, C_ACCENT, 1);
    }
}

/* --- Licensing: Settings -> License --- */
static void lic_reload(void) {
    if (!A.db) return;
    hl_license_status_get(A.db, &A.lic.status);
    A.lic.loaded = 1;
    if (!A.lic.endpoint_loaded) {
        A.lic.endpoint_loaded = 1;
        snprintf(A.lic.endpoint, sizeof A.lic.endpoint, "%s",
                 A.lic.status.endpoint[0] ? A.lic.status.endpoint
                                           : HL_LICENSE_DEFAULT_ENDPOINT);
    }
    A.lic.share = A.lic.status.share_business;
    if (!A.lic.affiliate[0])
        snprintf(A.lic.affiliate, sizeof A.lic.affiliate, "%s",
                 A.lic.status.affiliate_code);
    A.lic.nnotes = 0;
    A.lic.unread = 0;
    hl_license_notifications(A.db, A.lic.notes, 64, &A.lic.nnotes,
                             &A.lic.unread);
    A.lic.notes_loaded = 1;
}
static const char *lic_state_fa(int state) {
    switch (state) {
    case HL_LIC_TRIAL: return "دوره آزمایشی ۱۴ روزه فعال";
    case HL_LIC_PAID: return "اشتراک فعال";
    case HL_LIC_PROVISIONAL: return "مهلت موقت ۷۲ ساعته (در انتظار ثبت روی سرور)";
    case HL_LIC_EXPIRED: return "تمام‌شده — فقط‌خواندنی";
    case HL_LIC_REVOKED: return "لغوشده — فقط‌خواندنی";
    case HL_LIC_TAMPERED: return "فایل مجوز آسیب‌دیده — فقط‌خواندنی";
    case HL_LIC_UNAVAILABLE: return "مجوز در این ساخت در دسترس نیست";
    default: return "فعال نشده — فقط‌خواندنی";
    }
}
static void license_view(cui_ctx *ui) {
    if (!A.lic.loaded) lic_reload();
    hl_license_status *ls = &A.lic.status;
    card_begin(ui, "license-status");
    section_title(ui, CUI_ICON_SHIELD, "وضعیت مجوز");
    {
        char line[640], days[24], exp_fa[64] = "—";
        hl_format_money(days, sizeof days, ls->days_left);
        if (ls->expires_at > 0) {
            time_t t = (time_t)ls->expires_at;
            struct tm tmv;
            hl_plat_localtime(&t, &tmv);
            char iso[32];
            strftime(iso, sizeof iso, "%Y-%m-%d", &tmv);
            hl_fmt_date_fa(exp_fa, sizeof exp_fa, iso);
        }
        snprintf(line, sizeof line, "%s · طرح: %s · %s روز مانده · پایان: %s",
                 lic_state_fa(ls->state),
                 ls->plan[0] ? ls->plan : "—", days, exp_fa);
        text_r(ui, line, 14, ls->can_write ? C_ACCENT : C_TEXT, 1);
    }
    if (!ls->can_write)
        text_r(ui, "برنامه فقط‌خواندنی است: مشاهده، جست‌وجو، گزارش، خروجی PDF/CSV و پشتیبان‌گیری ممکن است؛ ثبت و ویرایش ممکن نیست. برای ادامه هلیوم را بخرید و کد مجوز را فعال کنید.",
               13, C_TEXT, 0);
    else if (ls->state == HL_LIC_PROVISIONAL)
        text_r(ui, "مهلت موقت فقط برای رسیدن به سرور مجوز است. دوره آزمایشی کامل ۱۴ روزه پس از ثبت آنلاین روی سرور شروع می‌شود و برای هر دستگاه/کسب‌وکار فقط یک بار است.",
               13, C_TEXT, 0);
    else if (ls->days_left < 4)
        text_r(ui, "کمتر از ۴ روز تا پایان مانده است؛ برای ادامه هلیوم را بخرید و کد مجوز جدید را فعال کنید.",
               13, C_TEXT, 0);
    if (net_is_remote())
        text_r(ui, "این سیستم حسابدار شبکه است و مجوز سیستم میزبان را به ارث می‌برد؛ فعال‌سازی باید روی میزبان انجام شود.",
               12, C_MUTED, 0);
    card_end(ui);
    card_begin(ui, "license-activate");
    section_title(ui, CUI_ICON_BADGE_CHECK, "فعال‌سازی");
    text_r(ui, "نشانی سرور مجوز (API)", 12, C_MUTED, 0);
    rtl_input(ui, "license-endpoint", A.lic.endpoint,
              sizeof A.lic.endpoint, HL_LICENSE_DEFAULT_ENDPOINT,
              CUI_FILL, 40, 0, 0, 0);
    text_r(ui, "کد آزمایشی Helium یا کد مجوز خریداری‌شده", 12, C_MUTED, 0);
    rtl_input(ui, "license-code", A.lic.code, sizeof A.lic.code,
              "Helium", CUI_FILL, 40, 0, 0, 0);
    text_r(ui, "کد معرف (اختیاری)", 12, C_MUTED, 0);
    rtl_input(ui, "license-affiliate", A.lic.affiliate,
              sizeof A.lic.affiliate, "", CUI_FILL, 40, 0, 0, 0);
    {
        bool share = A.lic.share != 0;
        if (cui_checkbox(ui,
            "ارسال اطلاعات کسب‌وکار به سرور مجوز (نام کسب‌وکار، مالک، تلفن، شناسه مالیاتی و نشانی، فقط برای شناسایی و پشتیبانی)",
            &share))
            A.lic.share = share;
    }
    text_r(ui, "برای جلوگیری از استفاده تکراری از دوره آزمایشی، شناسه‌های هش‌شده دستگاه و کسب‌وکار (بدون شماره سریال یا داده مالی) به سرور ارسال می‌شود. نشانی سفارشی باید HTTPS باشد؛ HTTP فقط برای localhost مجاز است. تغییر نشانی، کلید سرور را دوباره ثبت می‌کند.",
           12, C_MUTED, 0);
    cui_row(ui, .width = CUI_FILL, .gap = 10, .wrap = true,
            .direction = CUI_DIRECTION_RTL) {
        cui_push_disabled(ui, net_is_remote() || !A.lic.code[0]);
        cui_push_id(ui, "license-activate");
        if (cui_button(ui, "فعال‌سازی", .variant = CUI_BUTTON_PRIMARY,
                       .icon = CUI_ICON_SHIELD)) {
            hl_license_set_affiliate_code(A.db, A.lic.affiliate);
            if (hl_license_activate(A.db, A.lic.code, A.lic.endpoint,
                                    A.lic.share) == HL_OK) {
                A.lic.code[0] = 0;
                lic_reload();
                set_status_ok(A.lic.status.state == HL_LIC_PROVISIONAL
                    ? "مهلت موقت ۷۲ ساعته فعال شد؛ برای ثبت دوره آزمایشی ۱۴ روزه به سرور مجوز وصل شوید."
                    : "مجوز فعال شد.");
            } else set_status_err();
        }
        cui_pop_id(ui);
        cui_pop_disabled(ui);
        cui_push_id(ui, "license-test");
        if (cui_button(ui, "آزمایش سرور", .variant = CUI_BUTTON_OUTLINE)) {
            if (hl_license_test_endpoint(A.db, A.lic.endpoint) == HL_OK)
                set_status_ok("سرور مجوز در دسترس است.");
            else set_status_err();
        }
        cui_pop_id(ui);
        cui_push_disabled(ui, net_is_remote());
        cui_push_id(ui, "license-save-endpoint");
        if (cui_button(ui, "ذخیره نشانی و رضایت",
                       .variant = CUI_BUTTON_OUTLINE)) {
            hl_license_set_affiliate_code(A.db, A.lic.affiliate);
            if (hl_license_configure(A.db, A.lic.endpoint,
                                     A.lic.share) == HL_OK) {
                lic_reload();
                set_status_ok("تنظیمات مجوز ذخیره شد.");
            } else set_status_err();
        }
        cui_pop_id(ui);
        cui_push_id(ui, "license-refresh");
        if (cui_button(ui, "بازخوانی از سرور",
                       .variant = CUI_BUTTON_OUTLINE,
                       .icon = CUI_ICON_REFRESH_CW)) {
            if (hl_license_refresh(A.db) == HL_OK) {
                lic_reload();
                set_status_ok("وضعیت مجوز و اعلان‌ها بازخوانی شد.");
            } else set_status_err();
        }
        cui_pop_id(ui);
        cui_pop_disabled(ui);
    }
    card_end(ui);
}

static void networking_view(cui_ctx *ui) {
    net_paths_init();
    if (!hl_net_available()) {
        card_begin(ui, "net-unavailable");
        text_r(ui, "شبکه در این ساخت فعال نیست", 16, C_TEXT, 1);
        text_r(ui, "OpenSSL در این ساخت یافت نشد، بنابراین میزبان و اتصال شبکه‌ای غیرفعال است. برای امنیت، اتصال بدون رمزنگاری جایگزین نمی‌شود؛ نسخه دارای OpenSSL را نصب کنید.",
               13, C_MUTED, 0);
        card_end(ui);
        return;
    }
    if (A.net.error[0]) {
        cui_box(ui, .width = CUI_FILL, .pad = 12, .bg = C_SOFT, .radius = 8,
                .direction = CUI_DIRECTION_RTL) {
            text_r(ui, A.net.error, 13, C_DANGER, 0);
        }
    }
    /* --- host card --- */
    card_begin(ui, "net-host");
    section_title(ui, CUI_ICON_WIFI, "میزبان شبکه محلی");
    if (net_is_remote()) {
        text_r(ui, "مدیریت میزبان فقط روی خود سیستم میزبان انجام می‌شود؛ حسابدار و مشاهده‌گر نمی‌توانند تنظیمات شبکه میزبان را تغییر دهند.",
               13, C_MUTED, 0);
    } else {
        char role[32] = "";
        current_role(role, sizeof role);
        int is_owner = !strcmp(role, "owner");
        char line[320];
        if (A.net.server) {
            hl_net_client_entry one;
            int total = 0;
            hl_net_server_clients(A.net.server, &one, 1, &total);
            char total_fa[32], port_fa[32];
            hl_format_money(total_fa, sizeof total_fa, total);
            hl_format_money(port_fa, sizeof port_fa,
                            hl_net_server_port(A.net.server));
            snprintf(line, sizeof line,
                     "وضعیت: فعال روی درگاه %s · %s حسابدار متصل (بدون محدودیت مصنوعی)",
                     port_fa, total_fa);
        } else {
            snprintf(line, sizeof line, "وضعیت: خاموش");
        }
        text_r(ui, line, 13, A.net.server ? C_ACCENT : C_MUTED, 1);
        cui_box(ui, .dir = CUI_GRID, .columns = 2,
                .min_column_width = zpx(bp_stacked(ui) ? 600 : 240),
                .width = CUI_FILL, .gap = 12,
                .direction = CUI_DIRECTION_RTL) {
            net_field(ui, "درگاه میزبان", "net-host-port", A.net.host_port,
                      sizeof A.net.host_port, 0, 0);
            cui_column(ui, .gap = 5, .direction = CUI_DIRECTION_RTL) {
                text_r(ui, "شروع خودکار", 12, C_MUTED, 0);
                bool autostart = A.net.cfg.host_autostart;
                cui_push_disabled(ui, !is_owner);
                if (cui_checkbox(ui, "هنگام اجرای هلیوم میزبان فعال شود",
                                 &autostart)) {
                    A.net.cfg.host_autostart = autostart;
                    net_save_cfg();
                }
                cui_pop_disabled(ui);
            }
        }
        cui_row(ui, .width = CUI_FILL, .gap = 10, .wrap = true,
                .direction = CUI_DIRECTION_RTL) {
            cui_push_disabled(ui, !is_owner);
            cui_push_id(ui, "networking.host-toggle");
            if (cui_button(ui, A.net.server ? "خاموش کردن میزبان"
                                            : "فعال کردن میزبان",
                           .variant = A.net.server ? CUI_BUTTON_OUTLINE
                                                   : CUI_BUTTON_PRIMARY,
                           .icon = CUI_ICON_WIFI))
                dispatch_action("networking.host-toggle", HL_ENT_NONE, 0,
                                "networking");
            cui_pop_id(ui);
            if (A.net.server) {
                cui_push_id(ui, "networking.host-apply");
                if (cui_button(ui, "اعمال درگاه",
                               .variant = CUI_BUTTON_OUTLINE))
                    dispatch_action("networking.host-apply", HL_ENT_NONE, 0,
                                    "networking");
                cui_pop_id(ui);
            }
            cui_pop_disabled(ui);
        }
        if (!is_owner)
            text_r(ui, "فقط مالک می‌تواند میزبان را فعال یا خاموش کند.",
                   12, C_MUTED, 0);
        if (!A.net.lan_loaded) {
            A.net.lan_count = 0;
            hl_net_lan_addresses(A.net.lan, 8, &A.net.lan_count);
            A.net.lan_loaded = 1;
        }
        text_r(ui, "نشانی‌های این سیستم در شبکه محلی (به حسابداران بدهید):",
               13, C_TEXT, 1);
        if (!A.net.lan_count)
            text_r(ui, "نشانی شبکه محلی یافت نشد؛ اتصال شبکه این سیستم را بررسی کنید.",
                   12, C_MUTED, 0);
        for (int i = 0; i < A.net.lan_count; i++) {
            char addr[128];
            snprintf(addr, sizeof addr, "%s:%s", A.net.lan[i],
                     A.net.host_port);
            cui_text(ui, addr, .size = 13, .color = C_TEXT,
                     .align = CUI_TEXT_RIGHT,
                     .direction = CUI_DIRECTION_LTR);
        }
        if (!A.net.host_fp[0] && is_owner) {
            char err[128] = "";
            hl_net_host_fingerprint(A.net.cert_dir, A.net.host_fp,
                                    sizeof A.net.host_fp, err, sizeof err);
        }
        if (A.net.host_fp[0]) {
            text_r(ui, "اثر انگشت گواهی این میزبان:", 13, C_TEXT, 1);
            net_fingerprint_text(ui, A.net.host_fp);
        }
        text_r(ui, "فقط در شبکه محلی (LAN) استفاده کنید و درگاه میزبان را به اینترنت باز نکنید. سیستم میزبان باید روشن و هلیوم روی آن در حال اجرا باشد. اگر دیوار آتش پرسید، اجازه دسترسی هلیوم در شبکه خصوصی را بدهید.",
               12, C_MUTED, 0);
        text_r(ui, "حساب‌های شبکه‌ای باید رمز عبور داشته باشند؛ در «کاربران و دسترسی» برای هر حسابدار نقش «حسابدار» و رمز عبور تعیین کنید. پشتیبان‌گیری مسئولیت میزبان است.",
               12, C_MUTED, 0);
        if (A.net.server) {
            hl_net_client_entry one;
            int total = 0;
            hl_net_server_clients(A.net.server, &one, 1, &total);
            char total_fa[32], heading[160];
            hl_format_money(total_fa, sizeof total_fa, total);
            snprintf(heading, sizeof heading, "حسابداران متصل: %s", total_fa);
            text_r(ui, heading, 14, C_TEXT, 1);
            if (!total)
                text_r(ui, "هنوز حسابی متصل نشده است.", 12, C_MUTED, 0);
            hl_net_client_entry *entries = NULL;
            if (total > 0)
                entries = malloc((size_t)total * sizeof *entries);
            if (entries) {
                int listed = 0;
                hl_net_server_clients(A.net.server, entries, total, &listed);
                int show = listed < total ? listed : total;
                for (int i = 0; i < show; i++) {
                    cui_row(ui, .width = CUI_FILL, .gap = 10, .wrap = true,
                            .align = CUI_ALIGN_CENTER,
                            .direction = CUI_DIRECTION_RTL) {
                        char who[420];
                        snprintf(who, sizeof who, "%s · %s · %s · از %s",
                                 entries[i].username, entries[i].device,
                                 entries[i].ip, entries[i].since);
                        text_r(ui, who, 12, C_TEXT, 0);
                        cui_spacer(ui);
                        char scope[64];
                        snprintf(scope, sizeof scope, "net-disconnect-%lld",
                                 (long long)entries[i].id);
                        cui_push_id(ui, scope);
                        cui_push_disabled(ui, !is_owner);
                        if (cui_button(ui, "قطع اتصال",
                                       .variant = CUI_BUTTON_OUTLINE,
                                       .size = CUI_SIZE_SM))
                            dispatch_action("networking.disconnect-client",
                                            HL_ENT_NONE, entries[i].id,
                                            "networking");
                        cui_pop_disabled(ui);
                        cui_pop_id(ui);
                    }
                }
                free(entries);
            }
        }
    }
    card_end(ui);
    /* --- client card --- */
    card_begin(ui, "net-client");
    section_title(ui, CUI_ICON_WIFI, "اتصال به میزبان");
    if (net_is_remote()) {
        hl_net_client_info ci;
        memset(&ci, 0, sizeof ci);
        hl_net_client_info_get(A.db, &ci);
        char line[640];
        snprintf(line, sizeof line,
                 "متصل به «%.100s» روی %.100s:%d با کاربر %.100s و نقش %s. داده‌ها روی میزبان ذخیره می‌شوند.",
                 ci.business_name, ci.host, ci.port, ci.username,
                 role_fa(ci.role));
        text_r(ui, line, 13, C_ACCENT, 1);
        cui_row(ui, .width = CUI_FILL, .gap = 10, .wrap = true,
                .direction = CUI_DIRECTION_RTL) {
            cui_push_id(ui, "networking.disconnect");
            if (cui_button(ui, "قطع اتصال از میزبان",
                           .variant = CUI_BUTTON_OUTLINE))
                dispatch_action("networking.disconnect", HL_ENT_NONE, 0,
                                "networking");
            cui_pop_id(ui);
            cui_push_id(ui, "networking.local-mode");
            if (cui_button(ui, "بازگشت به حالت محلی",
                           .variant = CUI_BUTTON_GHOST))
                dispatch_action("networking.local-mode", HL_ENT_NONE, 0,
                                "networking");
            cui_pop_id(ui);
        }
        text_r(ui, "بازگشت به حالت محلی فضای کاری محلی این سیستم را حذف نمی‌کند.",
               12, C_MUTED, 0);
    } else {
        text_r(ui, "به‌عنوان حسابدار به سیستم میزبان وصل شوید. ابتدا میزبان را بررسی کنید، اثر انگشت را با صفحه میزبان مقایسه و تأیید کنید، سپس رمز عبور ارسال می‌شود.",
               12, C_MUTED, 0);
        net_client_fields(ui, "net-client");
        cui_row(ui, .width = CUI_FILL, .gap = 10, .wrap = true,
                .direction = CUI_DIRECTION_RTL) {
            cui_push_id(ui, "networking.probe");
            if (cui_button(ui, "بررسی میزبان",
                           .variant = CUI_BUTTON_OUTLINE,
                           .icon = CUI_ICON_SEARCH))
                dispatch_action("networking.probe", HL_ENT_NONE, 0,
                                "networking");
            cui_pop_id(ui);
            if (A.net.probe_ok && !A.net.fp_confirmed) {
                cui_push_id(ui, "networking.confirm-fingerprint");
                if (cui_button(ui, A.net.fp_mismatch
                                       ? "تأیید اثر انگشت جدید"
                                       : "تأیید اثر انگشت",
                               .variant = CUI_BUTTON_OUTLINE))
                    dispatch_action("networking.confirm-fingerprint",
                                    HL_ENT_NONE, 0, "networking");
                cui_pop_id(ui);
            }
            cui_push_disabled(ui, !A.net.probe_ok || !A.net.fp_confirmed ||
                                      !A.net.client_user[0] ||
                                      !A.net.client_pw[0]);
            cui_push_id(ui, "networking.connect");
            if (cui_button(ui, "اتصال", .variant = CUI_BUTTON_PRIMARY,
                           .icon = CUI_ICON_WIFI))
                dispatch_action("networking.connect", HL_ENT_NONE, 0,
                                "networking");
            cui_pop_id(ui);
            cui_pop_disabled(ui);
        }
    }
    card_end(ui);
}

/* --- Offline onboarding / login / security (split-card design) --- */
static int is_onboarding_route(const char *id) {
    static const char *ids[] = {
        "welcome", "connect-host", "setup-business", "setup-fiscal",
        "setup-warehouse",
        "admin", "recovery-key", "setup-backup", "review", "success",
        "login", "login-error", "security", "set-password",
        "change-password", "remove-password", "confirm-remove",
        "removed", "no-password", "restore", "restore-review",
        "cancel-setup", "startup-error", "setup", NULL};
    for (int i = 0; ids[i]; i++) if (!strcmp(id, ids[i])) return 1;
    return 0;
}
static void ob_wipe_buf(char *buf, size_t cap) {
    volatile char *v = buf;
    for (size_t i = 0; i < cap; i++) v[i] = 0;
}
static void ob_wipe_secrets(void) {
    ob_wipe_buf(A.ob.pw, sizeof A.ob.pw);
    ob_wipe_buf(A.ob.pw2, sizeof A.ob.pw2);
    ob_wipe_buf(A.ob.login_pw, sizeof A.ob.login_pw);
    ob_wipe_buf(A.ob.remove_secret, sizeof A.ob.remove_secret);
    ob_wipe_buf(A.ob.set_pw, sizeof A.ob.set_pw);
    ob_wipe_buf(A.ob.set_pw2, sizeof A.ob.set_pw2);
    ob_wipe_buf(A.ob.change_cur, sizeof A.ob.change_cur);
    ob_wipe_buf(A.ob.change_new, sizeof A.ob.change_new);
    ob_wipe_buf(A.ob.change_confirm, sizeof A.ob.change_confirm);
    ob_wipe_buf(A.ob.rotate_pw, sizeof A.ob.rotate_pw);
    ob_wipe_buf(A.ob.restore_secret, sizeof A.ob.restore_secret);
    memset(A.ob.show_pw, 0, sizeof A.ob.show_pw);
}
static void ob_error(const char *msg) {
    snprintf(A.ob.error, sizeof A.ob.error, "%s", msg);
}
static void ob_go(const char *id) {
    /* Secrets never survive navigation; staged verifiers/recovery key
     * survive only into recovery-key / confirm-remove. */
    ob_wipe_secrets();
    if (strcmp(id, "recovery-key") && strcmp(id, "setup-backup") &&
        strcmp(id, "review")) {
        /* keep staged credential through backup/review for setup */
    }
    A.ob.error[0] = 0;
    go(id);
}
static void manifest_write(const char *path) {
    char dir[512], file[640];
    hl_plat_user_data_dir(dir, sizeof dir);
    hl_plat_ensure_parents(dir);
    hl_plat_mkdir(dir);
    snprintf(file, sizeof file, "%s/workspace.txt", dir);
    FILE *f = fopen(file, "w");
    if (f) { fprintf(f, "%s\n", path); fclose(f); }
}
static int ob_open_workspace(const char *path) {
    char err[256] = "";
    hl_db *db = hl_open(path, err, sizeof err);
    if (!db) return 0;
    if (A.db) hl_close(A.db);
    A.db = db;
    snprintf(A.db_path, sizeof A.db_path, "%s", path);
    A.prefs_loaded = 0;
    prefs_load();
    manifest_write(path);
    return 1;
}
static void ob_enter_dashboard(const char *username) {
    snprintf(A.auth_user, sizeof A.auth_user, "%s", username);
    A.authenticated = 1;
    A.locked = 0;
    ob_wipe_secrets();
    go("dashboard");
}
static int ob_nonempty(const char *s) {
    while (s && *s == ' ') s++;
    return s && *s;
}
static int ob_valid_date(const char *s) {
    if (!s || strlen(s) != 10 || s[4] != '-' || s[7] != '-') return 0;
    for (int i = 0; i < 10; i++) {
        if (i == 4 || i == 7) continue;
        if (s[i] < '0' || s[i] > '9') return 0;
    }
    int mo = atoi(s + 5), day = atoi(s + 8);
    return mo >= 1 && mo <= 12 && day >= 1 && day <= 31;
}
static void ob_cancel_setup(const char *from) {
    snprintf(A.ob.cancel_from, sizeof A.ob.cancel_from, "%s", from);
    ob_wipe_secrets();
    go("cancel-setup");
}
static void ob_action(const char *id) {
    A.ob.error[0] = 0;
    if (!strcmp(id, "welcome.connect")) {
        net_paths_init();
        A.net.error[0] = 0;
        ob_go("connect-host");
    } else if (!strcmp(id, "welcome.new")) {
        char keep_user[128], keep_biz[128];
        snprintf(keep_user, sizeof keep_user, "%s", A.ob.login_user);
        snprintf(keep_biz, sizeof keep_biz, "%s", A.ob.login_business);
        memset(&A.ob, 0, sizeof A.ob);
        snprintf(A.ob.login_user, sizeof A.ob.login_user, "%s", keep_user);
        snprintf(A.ob.login_business, sizeof A.ob.login_business, "%s", keep_biz);
        A.ob.remember = 1;
        ob_go("setup-business");
    } else if (!strcmp(id, "welcome.restore")) {
        snprintf(A.ob.restore_origin, sizeof A.ob.restore_origin, "welcome");
        ob_go("restore");
    } else if (!strcmp(id, "welcome.exit") || !strcmp(id, "login.exit") ||
               !strcmp(id, "no-password.exit") ||
               !strcmp(id, "startup-error.exit") ||
               !strcmp(id, "shell.window-close")) {
        cui_app_quit(NULL);
    } else if (!strcmp(id, "business.next")) {
        if (!ob_nonempty(A.ob.biz_name)) ob_error("نام کسب‌وکار الزامی است.");
        else ob_go("setup-fiscal");
    } else if (!strcmp(id, "business.back")) ob_go("welcome");
    else if (!strcmp(id, "business.cancel")) ob_cancel_setup("setup-business");
    else if (!strcmp(id, "fiscal.next")) {
        if (!ob_valid_date(A.ob.fiscal_start) || !ob_valid_date(A.ob.fiscal_end))
            ob_error("تاریخ شروع و پایان سال مالی را با قالب YYYY-MM-DD وارد کنید.");
        else if (strcmp(A.ob.fiscal_end, A.ob.fiscal_start) < 0)
            ob_error("پایان سال مالی نمی‌تواند پیش از شروع آن باشد.");
        else ob_go("setup-warehouse");
    } else if (!strcmp(id, "fiscal.back")) ob_go("setup-business");
    else if (!strcmp(id, "fiscal.cancel")) ob_cancel_setup("setup-fiscal");
    else if (!strcmp(id, "warehouse.next")) {
        if (!ob_nonempty(A.ob.warehouse) || !ob_nonempty(A.ob.cash))
            ob_error("نام انبار و نام صندوق الزامی است.");
        else ob_go("admin");
    } else if (!strcmp(id, "warehouse.back")) ob_go("setup-fiscal");
    else if (!strcmp(id, "warehouse.cancel")) ob_cancel_setup("setup-warehouse");
    else if (!strcmp(id, "admin.next")) {
        if (!ob_nonempty(A.ob.admin_name) || !ob_nonempty(A.ob.admin_user))
            ob_error("نام نمایشی و نام کاربری مدیر الزامی است.");
        else if (A.ob.protected_mode) {
            if (strlen(A.ob.pw) < 12 || strlen(A.ob.pw) > 128)
                ob_error("رمز عبور باید ۱۲ تا ۱۲۸ نویسه باشد.");
            else if (strcmp(A.ob.pw, A.ob.pw2) != 0)
                ob_error("رمز عبور و تکرار آن یکسان نیست.");
            else if (hl_credential_prepare(A.ob.pw, &A.ob.staged,
                                           A.ob.recovery_key,
                                           sizeof A.ob.recovery_key) != HL_OK)
                ob_error("ساخت کلید اضطراری انجام نشد. دوباره تلاش کنید.");
            else {
                A.ob.staged_context = 0;
                A.ob.recovery_ack = 0;
                ob_go("recovery-key");
            }
        } else {
            memset(&A.ob.staged, 0, sizeof A.ob.staged);
            ob_wipe_buf(A.ob.recovery_key, sizeof A.ob.recovery_key);
            ob_go("setup-backup");
        }
    } else if (!strcmp(id, "admin.back")) ob_go("setup-warehouse");
    else if (!strcmp(id, "admin.cancel")) ob_cancel_setup("admin");
    else if (!strcmp(id, "admin.mode")) {
        if (!A.ob.protected_mode) {
            ob_wipe_buf(A.ob.pw, sizeof A.ob.pw);
            ob_wipe_buf(A.ob.pw2, sizeof A.ob.pw2);
        }
    } else if (!strcmp(id, "recovery-key.copy")) {
        if (!A.ob.recovery_key[0])
            ob_error("کلیدی برای کپی وجود ندارد.");
        else
            set_status_ok("کلید کپی شد؛ مراقب دسترسی دیگران به حافظه موقت باشید.");
        /* actual clipboard write happens in the view (needs cui_ctx) */
        extern int ob_clipboard_pending;
        ob_clipboard_pending = A.ob.recovery_key[0] != 0;
    } else if (!strcmp(id, "recovery-key.save")) {
        if (!A.ob.recovery_key[0]) {
            ob_error("کلیدی برای ذخیره وجود ندارد.");
        } else {
            char path[512] = "helium-recovery-key.txt";
            cui_file_dialog_opts opts = {.kind = CUI_FILE_SAVE,
                .title = "ذخیره کلید اضطراری", .filter_name = "Text",
                .filter = "txt", .default_name = path};
            if (cui_app_file_dialog(NULL, &opts, path, sizeof path)) {
                FILE *f = fopen(path, "w");
                if (f) {
                    fprintf(f, "Helium offline recovery key\n%s\n"
                               "Keep this file outside the device.\n",
                            A.ob.recovery_key);
                    fclose(f);
                    hl_plat_chmod_private(path);
                    set_status_ok("کلید در فایل انتخابی ذخیره شد.");
                } else ob_error("نوشتن فایل کلید انجام نشد.");
            }
        }
    } else if (!strcmp(id, "recovery-key.next")) {
        if (!A.ob.recovery_key[0]) ob_error("کلید اضطراری تولید نشده است.");
        else if (!A.ob.recovery_ack)
            ob_error("ابتدا تأیید کنید کلید را در جای امن ذخیره کرده‌اید.");
        else if (A.ob.staged_context == 0) ob_go("setup-backup");
        else if (A.ob.staged_context == 1) {
            if (hl_credential_commit(A.db, A.auth_user, &A.ob.staged) == HL_OK) {
                hl_session_start(A.db, A.auth_user); /* fresh current session */
                ob_wipe_buf(A.ob.recovery_key, sizeof A.ob.recovery_key);
                memset(&A.ob.staged, 0, sizeof A.ob.staged);
                set_status_ok("رمز عبور تعریف شد. از این پس ورود با رمز است.");
                ob_go("security");
            } else ob_error("ذخیره رمز انجام نشد.");
        } else {
            if (hl_recovery_replace_granted(A.db, A.auth_user,
                                            A.ob.grant_token,
                                            &A.ob.staged) == HL_OK) {
                ob_wipe_buf(A.ob.recovery_key, sizeof A.ob.recovery_key);
                ob_wipe_buf(A.ob.grant_token, sizeof A.ob.grant_token);
                memset(&A.ob.staged, 0, sizeof A.ob.staged);
                set_status_ok("کلید اضطراری جدید فعال شد؛ کلید قبلی باطل است.");
                ob_go("security");
            } else ob_error("تولید کلید جدید انجام نشد؛ دوباره تأیید مالکیت کنید.");
        }
    } else if (!strcmp(id, "recovery-key.back")) {
        ob_wipe_buf(A.ob.recovery_key, sizeof A.ob.recovery_key);
        memset(&A.ob.staged, 0, sizeof A.ob.staged);
        A.ob.recovery_ack = 0;
        ob_go(A.ob.staged_context == 0 ? "admin" :
              A.ob.staged_context == 1 ? "set-password" : "security");
    } else if (!strcmp(id, "backup.browse")) {
        char path[512] = "";
        cui_file_dialog_opts opts = {.kind = CUI_FILE_FOLDER,
            .title = "انتخاب پوشه پشتیبان"};
        if (cui_app_file_dialog(NULL, &opts, path, sizeof path))
            snprintf(A.ob.backup_path, sizeof A.ob.backup_path, "%s", path);
    } else if (!strcmp(id, "backup.next")) {
        if (A.ob.backup_path[0]) {
            if (!hl_plat_is_dir(A.ob.backup_path)) {
                ob_error("مسیر پشتیبان یک پوشه موجود نیست.");
                return;
            }
        }
        ob_go("review");
    } else if (!strcmp(id, "backup.back"))
        ob_go(A.ob.protected_mode ? "recovery-key" : "admin");
    else if (!strcmp(id, "backup.cancel")) ob_cancel_setup("setup-backup");
    else if (!strcmp(id, "review.create")) {
        if (!A.ob.review_ack) {
            ob_error("ابتدا تأیید کنید اطلاعات را بررسی کرده‌اید.");
            return;
        }
        static const char *currencies[] = {"IRR", "USD", "EUR"};
        static const char *displays[] = {"تومان", "ریال"};
        static const char *calendars[] = {"jalali", "gregorian"};
        static const char *themes[] = {"light", "dark", "system"};
        static const char *langs[] = {"fa", "en"};
        hl_setup2 setup = {
            .business_name = A.ob.biz_name, .owner_name = A.ob.owner,
            .tax_id = A.ob.tax, .phone = A.ob.phone, .address = A.ob.address,
            .currency = currencies[A.ob.currency_idx],
            .currency_display = A.ob.currency_idx == 0
                                    ? displays[A.ob.display_idx]
                                    : currencies[A.ob.currency_idx],
            .calendar = calendars[A.ob.calendar_idx],
            .fiscal_name = A.ob.fiscal_start,
            .fiscal_start = A.ob.fiscal_start, .fiscal_end = A.ob.fiscal_end,
            .warehouse_name = A.ob.warehouse,
            .cash_account_name = A.ob.cash,
            .admin_display_name = A.ob.admin_name,
            .admin_username = A.ob.admin_user,
            .protected_account = A.ob.protected_mode,
            .credential = A.ob.protected_mode ? &A.ob.staged : NULL,
            .backup_path = A.ob.backup_path, .backup_auto = A.ob.backup_auto,
            .theme = themes[A.ob.theme_idx], .language = langs[A.ob.lang_idx],
        };
        if (hl_create_workspace(A.db_path, &setup) != HL_OK) {
            ob_error("ایجاد کسب‌وکار انجام نشد؛ فضای کاری موجود دست نخورده است. داده‌ها را بررسی و دوباره تلاش کنید.");
            return;
        }
        ob_wipe_buf(A.ob.recovery_key, sizeof A.ob.recovery_key);
        memset(&A.ob.staged, 0, sizeof A.ob.staged);
        if (!ob_open_workspace(A.db_path)) {
            ob_error("کسب‌وکار ساخته شد اما باز کردن آن انجام نشد.");
            return;
        }
        snprintf(A.auth_user, sizeof A.auth_user, "%s", A.ob.admin_user);
        A.authenticated = 1;
        A.locked = 0;
        hl_license_set_affiliate_code(A.db, A.ob.lic_affiliate);
        if (A.ob.lic_code[0]) {
            if (hl_license_activate(A.db, A.ob.lic_code,
                                    A.ob.lic_endpoint[0]
                                        ? A.ob.lic_endpoint : NULL,
                                    A.ob.lic_share) == HL_OK) {
                lic_reload();
                set_status_ok(A.lic.status.state == HL_LIC_PROVISIONAL
                    ? "مهلت موقت ۷۲ ساعته فعال شد؛ برای ثبت دوره آزمایشی به سرور مجوز وصل شوید."
                    : "مجوز فعال شد.");
            } else set_status_err();
            ob_wipe_buf(A.ob.lic_code, sizeof A.ob.lic_code);
        } else {
            hl_license_configure(A.db,
                                 A.ob.lic_endpoint[0]
                                     ? A.ob.lic_endpoint : NULL,
                                 A.ob.lic_share);
            lic_reload();
        }
        ob_go("success");
    } else if (!strcmp(id, "review.back")) ob_go("setup-backup");
    else if (!strcmp(id, "review.cancel")) ob_cancel_setup("review");
    else if (!strcmp(id, "success.start")) {
        if (A.authenticated) go("dashboard");
        else ob_go("login");
    } else if (!strcmp(id, "login.submit")) {
        int wait = 0;
        if (!A.db) { ob_error("فضای کاری باز نیست."); return; }
        if (hl_authenticate(A.db, A.ob.login_user, A.ob.login_pw,
                            A.ob.remember, &wait) == HL_OK) {
            char user[128];
            snprintf(user, sizeof user, "%s", A.ob.login_user);
            ob_enter_dashboard(user);
            set_status_ok("ورود انجام شد.");
        } else {
            ob_wipe_buf(A.ob.login_pw, sizeof A.ob.login_pw);
            if (wait > 0) {
                char msg[160];
                snprintf(msg, sizeof msg,
                         "تلاش‌های ناموفق زیاد است؛ %d ثانیه صبر کنید.", wait);
                ob_error(msg);
            } else ob_error("نام کاربری یا رمز عبور صحیح نیست.");
            go("login-error");
        }
    } else if (!strcmp(id, "login.remove") ||
               !strcmp(id, "login-error.remove")) {
        snprintf(A.ob.remove_origin, sizeof A.ob.remove_origin, "login");
        A.ob.remove_method = 0;
        ob_go("remove-password");
    } else if (!strcmp(id, "login-error.retry")) ob_go("login");
    else if (!strcmp(id, "remove-password.method")) {
        ob_wipe_buf(A.ob.remove_secret, sizeof A.ob.remove_secret);
    } else if (!strcmp(id, "remove-password.verify")) {
        const char *user = !strcmp(A.ob.remove_origin, "security")
                               ? A.auth_user : A.ob.login_user;
        if (hl_auth_grant(A.db, user, "remove", A.ob.remove_method,
                          A.ob.remove_secret, A.ob.grant_token,
                          sizeof A.ob.grant_token) == HL_OK) {
            A.ob.confirm_ack = 0;
            ob_go("confirm-remove");
        } else ob_error("نام کاربری یا رمز عبور صحیح نیست.");
    } else if (!strcmp(id, "remove-password.cancel")) {
        ob_wipe_buf(A.ob.grant_token, sizeof A.ob.grant_token);
        ob_go(!strcmp(A.ob.remove_origin, "security") ? "security" : "login");
    } else if (!strcmp(id, "confirm-remove.remove")) {
        const char *user = !strcmp(A.ob.remove_origin, "security")
                               ? A.auth_user : A.ob.login_user;
        if (!A.ob.confirm_ack) {
            ob_error("ابتدا پیامد حذف رمز را تأیید کنید.");
            return;
        }
        if (hl_password_remove(A.db, user, A.ob.grant_token) == HL_OK) {
            ob_wipe_buf(A.ob.grant_token, sizeof A.ob.grant_token);
            A.authenticated = 0;
            ob_go("removed");
        } else ob_error("حذف رمز انجام نشد؛ دوباره تأیید مالکیت کنید.");
    } else if (!strcmp(id, "confirm-remove.cancel")) {
        ob_wipe_buf(A.ob.grant_token, sizeof A.ob.grant_token);
        ob_go(!strcmp(A.ob.remove_origin, "security") ? "security" : "login");
    } else if (!strcmp(id, "removed.continue")) {
        hl_workspace_info info;
        if (A.db && hl_startup_state(A.db, &info) == HL_OK &&
            info.state == HL_START_DASHBOARD && info.username[0]) {
            hl_session_start(A.db, info.username);
            ob_enter_dashboard(info.username);
        } else ob_go("no-password");
    } else if (!strcmp(id, "no-password.continue")) {
        if (!A.ob.selected_user[0])
            ob_error("یک حساب محلی انتخاب کنید.");
        else if (hl_user_protection(A.db, A.ob.selected_user) != 0)
            ob_error("این حساب برای ورود به رمز عبور نیاز دارد.");
        else if (hl_session_start(A.db, A.ob.selected_user) == HL_OK)
            ob_enter_dashboard(A.ob.selected_user);
        else ob_error("ورود انجام نشد.");
    } else if (!strcmp(id, "security.set")) {
        if (net_is_remote())
            ob_error("تعریف یا حذف رمز و کلید اضطراری فقط روی سیستم میزبان انجام می‌شود.");
        else ob_go("set-password");
    }
    else if (!strcmp(id, "security.change")) ob_go("change-password");
    else if (!strcmp(id, "security.remove")) {
        if (net_is_remote()) {
            ob_error("تعریف یا حذف رمز و کلید اضطراری فقط روی سیستم میزبان انجام می‌شود.");
            return;
        }
        snprintf(A.ob.remove_origin, sizeof A.ob.remove_origin, "security");
        A.ob.remove_method = 0;
        ob_go("remove-password");
    } else if (!strcmp(id, "security.rotate")) {
        if (net_is_remote())
            ob_error("تعریف یا حذف رمز و کلید اضطراری فقط روی سیستم میزبان انجام می‌شود.");
        else A.ob.rotate_auth_open = 1;
    } else if (!strcmp(id, "security.rotate-auth.verify")) {
        if (hl_auth_grant(A.db, A.auth_user, "rotate", 0, A.ob.rotate_pw,
                          A.ob.grant_token, sizeof A.ob.grant_token) == HL_OK) {
            memset(&A.ob.staged, 0, sizeof A.ob.staged);
            if (hl_recovery_prepare(&A.ob.staged, A.ob.recovery_key,
                                    sizeof A.ob.recovery_key) == HL_OK) {
                A.ob.staged_context = 2;
                A.ob.recovery_ack = 0;
                A.ob.rotate_auth_open = 0;
                ob_go("recovery-key");
            } else ob_error("ساخت کلید جدید انجام نشد.");
        } else ob_error("نام کاربری یا رمز عبور صحیح نیست.");
    } else if (!strcmp(id, "security.rotate-auth.cancel")) {
        A.ob.rotate_auth_open = 0;
        ob_wipe_buf(A.ob.rotate_pw, sizeof A.ob.rotate_pw);
    } else if (!strcmp(id, "security.lock")) lock_session_ui();
    else if (!strcmp(id, "security.back")) go("dashboard");
    else if (!strcmp(id, "set-password.save")) {
        if (strlen(A.ob.set_pw) < 12 || strlen(A.ob.set_pw) > 128)
            ob_error("رمز عبور باید ۱۲ تا ۱۲۸ نویسه باشد.");
        else if (strcmp(A.ob.set_pw, A.ob.set_pw2) != 0)
            ob_error("رمز عبور و تکرار آن یکسان نیست.");
        else if (hl_credential_prepare(A.ob.set_pw, &A.ob.staged,
                                       A.ob.recovery_key,
                                       sizeof A.ob.recovery_key) != HL_OK)
            ob_error("ساخت کلید اضطراری انجام نشد.");
        else {
            A.ob.staged_context = 1;
            A.ob.recovery_ack = 0;
            ob_go("recovery-key");
        }
    } else if (!strcmp(id, "set-password.cancel")) ob_go("security");
    else if (!strcmp(id, "change-password.save")) {
        if (strcmp(A.ob.change_new, A.ob.change_confirm) != 0)
            ob_error("رمز جدید و تکرار آن یکسان نیست.");
        else if (hl_password_change(A.db, A.auth_user, A.ob.change_cur,
                                    A.ob.change_new) == HL_OK) {
            if (net_is_remote()) {
                net_disconnect_to_connect(
                    "رمز عبور روی میزبان تغییر کرد؛ با رمز جدید دوباره وصل شوید.");
                return;
            }
            hl_session_start(A.db, A.auth_user); /* fresh current session */
            set_status_ok("رمز عبور تغییر کرد؛ نشست‌های قبلی باطل شدند.");
            ob_go("security");
        } else ob_error("نام کاربری یا رمز عبور صحیح نیست.");
    } else if (!strcmp(id, "change-password.cancel")) ob_go("security");
    else if (!strcmp(id, "restore.file")) {
        char path[512] = "";
        cui_file_dialog_opts opts = {.kind = CUI_FILE_OPEN,
            .title = "انتخاب فایل پشتیبان", .filter_name = "Helium backup",
            .filter = "db"};
        if (cui_app_file_dialog(NULL, &opts, path, sizeof path)) {
            snprintf(A.ob.restore_path, sizeof A.ob.restore_path, "%s", path);
            A.ob.restore_inspected = 0;
        }
    } else if (!strcmp(id, "restore.inspect")) {
        if (!A.ob.restore_path[0]) {
            ob_error("ابتدا فایل پشتیبان را انتخاب کنید.");
            return;
        }
        hl_workspace_info info;
        if (hl_restore_inspect(A.ob.restore_path, &info) != HL_OK ||
            info.state == HL_START_ERROR || !info.configured) {
            ob_error("این فایل پشتیبان معتبر یا سازگار نیست؛ فایل اصلی دست نخورده است.");
            return;
        }
        snprintf(A.ob.restore_summary, sizeof A.ob.restore_summary,
                 "کسب‌وکار: %s — کاربران فعال: %d — حساب محافظت‌شده: %d",
                 info.business_name[0] ? info.business_name : "—",
                 info.user_count, info.protected_count);
        /* Destination: a brand-new workspace beside the current one. */
        char dir[640];
        snprintf(dir, sizeof dir, "%s", A.db_path);
        char *slash = strrchr(dir, '/');
        char *bslash = strrchr(dir, '\\');
        if (bslash && (!slash || bslash > slash)) slash = bslash;
        if (slash) *slash = 0; else snprintf(dir, sizeof dir, ".");
        char stamp[32];
        time_t t = time(NULL);
        struct tm tmv;
        hl_plat_localtime(&t, &tmv);
        strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", &tmv);
        if (snprintf(A.ob.restore_dest, sizeof A.ob.restore_dest,
                     "%s/helium-restored-%s.db", dir, stamp) >=
            (int)sizeof A.ob.restore_dest) {
            ob_error("مسیر مقصد بازیابی بیش از حد طولانی است.");
            return;
        }
        A.ob.restore_inspected = 1;
        A.ob.restore_ack = 0;
        ob_go("restore-review");
    } else if (!strcmp(id, "restore.back"))
        ob_go(!strcmp(A.ob.restore_origin, "startup-error")
                  ? "startup-error" : "welcome");
    else if (!strcmp(id, "restore-review.restore")) {
        if (!A.ob.restore_ack) {
            ob_error("ابتدا بازیابی به محل جدید را تأیید کنید.");
            return;
        }
        hl_workspace_info info;
        if (hl_restore_to_new(A.ob.restore_path, A.ob.restore_dest,
                              &info) != HL_OK) {
            ob_error("بازیابی انجام نشد؛ فضای کاری فعلی و فایل پشتیبان دست نخورده‌اند.");
            return;
        }
        if (!ob_open_workspace(A.ob.restore_dest)) {
            ob_error("نسخه بازیابی شد اما باز کردن آن انجام نشد.");
            return;
        }
        snprintf(A.ob.login_business, sizeof A.ob.login_business, "%s",
                 info.business_name);
        snprintf(A.ob.login_user, sizeof A.ob.login_user, "%s", info.username);
        if (info.state == HL_START_LOGIN) {
            A.authenticated = 0;
            set_status_ok("بازیابی انجام شد؛ برای ورود رمز عبور را وارد کنید.");
            ob_go("login");
        } else {
            hl_session_start(A.db, info.username);
            ob_enter_dashboard(info.username);
            set_status_ok("بازیابی انجام شد.");
        }
    } else if (!strcmp(id, "restore-review.back")) ob_go("restore");
    else if (!strcmp(id, "cancel-setup.stay"))
        ob_go(A.ob.cancel_from[0] ? A.ob.cancel_from : "setup-business");
    else if (!strcmp(id, "cancel-setup.discard")) {
        char keep_user[128];
        snprintf(keep_user, sizeof keep_user, "%s", A.ob.login_user);
        memset(&A.ob, 0, sizeof A.ob);
        snprintf(A.ob.login_user, sizeof A.ob.login_user, "%s", keep_user);
        A.ob.remember = 1;
        ob_go("welcome");
    } else if (!strcmp(id, "startup-error.retry")) {
        hl_workspace_info info;
        hl_workspace_inspect(A.db_path, &info);
        if (info.state == HL_START_ERROR)
            ob_error("فضای کاری هنوز آسیب دیده یا در دسترس نیست.");
        else if (info.state == HL_START_WELCOME) ob_go("welcome");
        else if (ob_open_workspace(A.db_path)) {
            hl_workspace_info st;
            hl_startup_state(A.db, &st);
            snprintf(A.ob.login_business, sizeof A.ob.login_business, "%s",
                     st.business_name);
            snprintf(A.ob.login_user, sizeof A.ob.login_user, "%s",
                     st.username);
            if (st.state == HL_START_LOGIN) ob_go("login");
            else if (st.state == HL_START_ACCOUNT_SELECT) ob_go("no-password");
            else {
                hl_session_start(A.db, st.username);
                ob_enter_dashboard(st.username);
            }
        } else ob_error("باز کردن فضای کاری انجام نشد.");
    } else if (!strcmp(id, "startup-error.choose")) {
        char path[512] = "";
        cui_file_dialog_opts opts = {.kind = CUI_FILE_OPEN,
            .title = "انتخاب فضای کاری", .filter_name = "Helium workspace",
            .filter = "db"};
        if (cui_app_file_dialog(NULL, &opts, path, sizeof path)) {
            hl_workspace_info info;
            hl_workspace_inspect(path, &info);
            if (info.state == HL_START_ERROR || !info.configured)
                ob_error("این فایل فضای کاری معتبر هلیوم نیست.");
            else {
                snprintf(A.db_path, sizeof A.db_path, "%s", path);
                dispatch_action("startup-error.retry", HL_ENT_NONE, 0,
                                "startup-error");
            }
        }
    } else if (!strcmp(id, "startup-error.restore")) {
        snprintf(A.ob.restore_origin, sizeof A.ob.restore_origin,
                 "startup-error");
        ob_go("restore");
    } else if (!strcmp(id, "dashboard.security")) go("security");
    else if (!strcmp(id, "dashboard.logout")) logout_session_ui();
    else if (!strcmp(id, "operation-error.dismiss")) A.ob.error[0] = 0;
    else if (!strcmp(id, "operation-error.retry")) A.ob.error[0] = 0;
    else if (strstr(id, ".visibility")) {
        /* handled in view via show_pw index; no value change */
    }
    /* Field/choice controls are staged in the view; no commit here. */
}
int ob_clipboard_pending = 0;

/* --- Onboarding visuals: New Layouts v2 design system ---
 * Card: width min(1160,100%) setup / 990 login-class, min-height 680,
 * content 1fr + brand 340px, radius 16, white surface on #F3F4F6.
 * Brand: deep-green #064E3B -> primary #16A34A gradient with mint
 * waves/bars, Lucas's approved logo (helium_mark_asset.h) on a
 * white radius-16 tile, illustration recolored to the new greens,
 * offline pill. Tokens: assets/tokens.json. */
#include "../helium_mark_asset.h"
static cui_texture logo_texture(cui_ctx *ui) {
    static cui_texture tex = 0;
    static int tried = 0;
    if (tried) return tex;
    tried = 1;
    /* Decode base64 PNG to a temp file for cui_image_load (stb). */
    size_t cap = strlen(HL_HELIUM_LOGO_PNG_B64) * 3 / 4 + 4;
    unsigned char *png = malloc(cap);
    if (!png) return 0;
    size_t out = 0;
    int val = 0, bits = -8;
    for (const char *p = HL_HELIUM_LOGO_PNG_B64; *p; p++) {
        int d;
        if (*p >= 'A' && *p <= 'Z') d = *p - 'A';
        else if (*p >= 'a' && *p <= 'z') d = *p - 'a' + 26;
        else if (*p >= '0' && *p <= '9') d = *p - '0' + 52;
        else if (*p == '+') d = 62;
        else if (*p == '/') d = 63;
        else if (*p == '=') break;
        else continue;
        val = (val << 6) | d; bits += 6;
        if (bits >= 0) { png[out++] = (unsigned char)(val >> bits); val &= (1 << bits) - 1; bits -= 8; }
    }
    char path[1024];
    FILE *f = hl_plat_temp_file("helium-logo", path, sizeof path);
    if (f) {
        fwrite(png, 1, out, f); fclose(f);
        int w = 0, h = 0;
        tex = cui_image_load(ui, path, &w, &h);
        hl_plat_remove(path);
    }
    free(png);
    return tex;
}
/* illustration.svg (viewBox 340x220), recolored to New Layouts v2 greens. */
static void ob_illustration(cui_ctx *ui, cui_rect r) {
    float sx = r.w / 340.0f, sy = r.h / 220.0f;
    #define IX(v) (r.x + (v) * sx)
    #define IY(v) (r.y + (v) * sy)
    #define IR(x,y,w,h,rad,col) cui_draw_rect(ui, (cui_rect){IX(x),IY(y),(w)*sx,(h)*sy}, CUI_CORNERS((rad)*sx), col)
    IR(40,25,250,155,14, CUI_RGB(0xdcfce7));
    IR(52,37,226,130,7, CUI_RGB(0xffffff));
    cui_draw_line(ui, (cui_vec2){IX(75),IY(60)}, (cui_vec2){IX(165),IY(60)}, 6*sx, CUI_RGB(0x86efac));
    cui_draw_line(ui, (cui_vec2){IX(75),IY(77)}, (cui_vec2){IX(140),IY(77)}, 6*sx, CUI_RGB(0x86efac));
    IR(90,117,28,34,4, CUI_RGB(0x86efac));
    IR(132,100,28,51,4, CUI_RGB(0x22c55e));
    IR(174,83,28,68,4, CUI_RGB(0x16a34a));
    IR(216,63,28,88,4, CUI_RGB(0x064e3b));
    cui_vec2 base[] = {{IX(20),IY(182)},{IX(310),IY(182)},{IX(285),IY(199)},{IX(45),IY(199)}};
    cui_draw_polygon(ui, base, 4, CUI_RGB(0xbbf7d0));
    cui_vec2 top[] = {{IX(245),IY(140)},{IX(290),IY(118)},{IX(335),IY(140)},{IX(290),IY(162)}};
    cui_draw_polygon(ui, top, 4, CUI_RGB(0x4ade80));
    cui_vec2 left[] = {{IX(245),IY(140)},{IX(290),IY(162)},{IX(290),IY(209)},{IX(245),IY(186)}};
    cui_draw_polygon(ui, left, 4, CUI_RGB(0x16a34a));
    cui_vec2 right[] = {{IX(335),IY(140)},{IX(290),IY(162)},{IX(290),IY(209)},{IX(335),IY(186)}};
    cui_draw_polygon(ui, right, 4, CUI_RGB(0x22c55e));
    #undef IX
    #undef IY
    #undef IR
}
static void brand_paint(cui_ctx *ui, cui_rect r, void *user) {
    (void)user;
    float z = zoom_factor();
    cui_push_clip(ui, r);
    /* Deep-green -> primary gradient; mint waves + translucent bars,
     * cover-scaled (1200x800 into the brand rect). */
    cui_draw_rect_gradient(ui, r,
                           (cui_corners){16 * z, 0, 0, 16 * z},
                           CUI_RGB(0x064e3b), CUI_RGB(0x16a34a));
    float sc = r.w / 1200.0f > r.h / 800.0f ? r.w / 1200.0f : r.h / 800.0f;
    float ox = r.x + (r.w - 1200 * sc) / 2, oy = r.y + (r.h - 800 * sc) / 2;
    /* translucent bars x760/850/940 w65 */
    static const float bars_bg[3][2] = {{760,430},{850,350},{940,260}};
    for (int i = 0; i < 3; i++)
        cui_draw_rect(ui, (cui_rect){ox + bars_bg[i][0]*sc, oy + bars_bg[i][1]*sc,
                                     65*sc, (800-bars_bg[i][1])*sc},
                      CUI_CORNERS(12*sc), CUI_RGBA(0xdcfce72b));
    /* waves: M0 650 Q450 240 1200 510 V800 H0 (opacity .15) and
     * M0 750 Q500 450 1200 650 V800 H0 (opacity .18), filled strips */
    static const float waves[2][6] = {
        {650, 450, 240, 510, 0xdcfce726, 0},
        {750, 500, 450, 650, 0xbbf7d02e, 0}};
    for (int wv = 0; wv < 2; wv++) {
        cui_color col; unsigned hex = (unsigned)waves[wv][4];
        col = CUI_RGBA(hex);
        for (float px = r.x; px < r.x + r.w; px += 4) {
            float t = ((px - ox) / sc) / 1200.0f;
            if (t < 0) t = 0;
            if (t > 1) t = 1;
            float y0 = waves[wv][0], cy = waves[wv][2], y1 = waves[wv][3];
            /* quadratic bezier y at parameter approx t (x monotonic) */
            float yy = (1-t)*(1-t)*y0 + 2*(1-t)*t*cy + t*t*y1;
            float top = oy + yy * sc;
            float bottom = r.y + r.h;
            if (px < r.x + 16 * z) {
                float dx = (r.x + 16 * z) - px;
                float dy = sqrtf((16*z)*(16*z) - dx*dx);
                bottom = r.y + r.h - 16 * z + dy;
            }
            if (top < bottom)
                cui_draw_rect(ui, (cui_rect){px, top, 4.5f, bottom - top},
                              CUI_CORNERS(0), col);
        }
    }
    cui_color white = CUI_RGB(0xffffff);
    float cx = r.x + r.w / 2;
    int compact = r.h < 300 * z;
    /* Approved full logo on a white tile (dark-green wordmark). */
    float tile_w = r.w - 56 * z;
    if (tile_w > 272 * z) tile_w = 272 * z;
    float tile_h = tile_w * 166.0f / 640.0f + 28 * z;
    float art_w = r.w - 68 * z; if (art_w > 272 * z) art_w = 272 * z;
    float art_h = art_w * 220.0f / 340.0f;
    float total = tile_h + 15*z + 23*z +
                  (compact ? 0 : 24*z + art_h + 12*z + 15*z + 23*z + 15*z + 34*z);
    float y = r.y + (r.h - total) / 2;
    if (y < r.y + 12 * z) y = r.y + 12 * z;
    cui_rect tile = {cx - tile_w/2, y, tile_w, tile_h};
    cui_draw_rect(ui, tile, CUI_CORNERS(16 * z), white);
    cui_texture tex = logo_texture(ui);
    if (tex) {
        float pad = 14 * z;
        float iw = tile_w - 2 * pad, ih = iw * 166.0f / 640.0f;
        cui_draw_image(ui, tex,
                       (cui_rect){cx - iw/2, tile.y + (tile_h - ih) / 2, iw, ih},
                       (cui_rect){0,0,1,1}, CUI_CORNERS(0), white);
    }
    y += tile_h + 15 * z;
    const char *sub = "حسابداری و انبارداری";
    cui_text_metrics m = cui_measure_text(ui, CUI_FONT_BODY, 15 * z, sub, -1);
    cui_draw_text(ui, CUI_FONT_BODY, 15 * z,
                  (cui_vec2){cx - m.width/2, y}, CUI_RGB(0xdcfce7), sub, -1);
    y += 23 * z;
    if (!compact) {
        y += 24 * z;
        ob_illustration(ui, (cui_rect){cx - art_w/2, y, art_w, art_h});
        y += art_h + 12 * z + 15 * z;
        const char *note = "مدیریت ساده، اطلاعات در اختیار شما";
        m = cui_measure_text(ui, CUI_FONT_BODY, 15 * z, note, -1);
        cui_draw_text(ui, CUI_FONT_BODY, 15 * z,
                      (cui_vec2){cx - m.width/2, y}, white, note, -1);
        y += 23 * z + 15 * z;
        const char *pill = "● بدون نیاز به اینترنت";
        m = cui_measure_text(ui, CUI_FONT_BODY, 12 * z, pill, -1);
        float pw = m.width + 28 * z, ph = 34 * z;
        cui_draw_rect_border(ui, (cui_rect){cx - pw/2, y, pw, ph},
                             CUI_CORNERS(30 * z), CUI_RGBA(0x00000000),
                             CUI_RGBA(0xffffff45), 1);
        cui_draw_text(ui, CUI_FONT_BODY, 12 * z,
                      (cui_vec2){cx - m.width/2, y + (ph - 17*z)/2},
                      white, pill, -1);
    }
    cui_pop_clip(ui);
}
static int ob_step_for(const char *id) {
    if (!strcmp(id, "setup-business")) return 1;
    if (!strcmp(id, "setup-fiscal")) return 2;
    if (!strcmp(id, "setup-warehouse")) return 3;
    if (!strcmp(id, "admin") || !strcmp(id, "recovery-key")) return 4;
    if (!strcmp(id, "setup-backup")) return 5;
    if (!strcmp(id, "review")) return 6;
    return 0;
}
static const char *ob_note_for(const char *id) {
    if (!strcmp(id, "welcome")) return "در حالت محلی اطلاعات روی همین دستگاه می‌ماند؛ در حالت شبکه داده‌ها روی سیستم میزبان ذخیره می‌شوند.";
    if (!strcmp(id, "connect-host")) return "فقط در شبکه محلی وصل شوید. رمز عبور پیش از تأیید اثر انگشت میزبان ارسال نمی‌شود و روی این سیستم ذخیره نمی‌شود.";
    if (!strcmp(id, "setup-warehouse")) return "موجودی و مانده اولیه صفر است؛ بعداً سند افتتاحیه ثبت کنید.";
    if (!strcmp(id, "admin")) return "در حالت بدون رمز هر شخص دارای دسترسی به دستگاه می‌تواند وارد شود.";
    if (!strcmp(id, "recovery-key")) return "کلید واقعی فقط یک بار نمایش داده می‌شود.";
    if (!strcmp(id, "review")) return "ایجاد فقط پس از تأیید نهایی انجام می‌شود.";
    if (!strcmp(id, "success")) return "این صفحه در محصول واقعی فقط بعد از ذخیره موفق نمایش داده می‌شود.";
    if (!strcmp(id, "login")) return "بدون ایمیل، پیامک یا اتصال اینترنت.";
    if (!strcmp(id, "login-error")) return "در محصول واقعی محدودیت تلاش و تأخیر اعمال می‌شود.";
    if (!strcmp(id, "remove-password")) return "بدون تأیید مالکیت امکان حذف رمز وجود ندارد.";
    if (!strcmp(id, "confirm-remove")) return "فاکتورها، اشخاص، انبار و اسناد مالی بدون تغییر می‌مانند.";
    if (!strcmp(id, "removed")) return "می‌توانید بعداً در تنظیمات امنیت رمز جدید تعیین کنید.";
    if (!strcmp(id, "no-password")) return "در حالت تک‌کاربره می‌توان این صفحه را رد کرد.";
    if (!strcmp(id, "security")) return "کنترل‌ها بر اساس وضعیت واقعی حساب فعال یا غیرفعال شوند.";
    if (!strcmp(id, "restore")) return "فایل اصلی بدون تغییر باقی می‌ماند.";
    if (!strcmp(id, "restore-review")) return "بازیابی نباید رمز یا نقش‌های اصلی را حذف کند.";
    return NULL;
}
static void ob_field(cui_ctx *ui, const char *label, const char *id,
                     char *buf, size_t cap, const char *placeholder,
                     int rtl, int password, int show_idx) {
    cui_column(ui, .gap = 8, .direction = CUI_DIRECTION_RTL) {
        text_r(ui, label, 12, C_TEXT, 1);
        cui_row(ui, .width = CUI_FILL, .gap = 6, .direction = CUI_DIRECTION_RTL) {
            int masked = password && !(show_idx >= 0 && A.ob.show_pw[show_idx]);
            rtl_input(ui, id, buf, cap, placeholder, CUI_FILL, 44, rtl,
                      masked, 0);
            if (password && show_idx >= 0) {
                cui_push_id(ui, id);
                if (cui_icon_button(ui,
                        A.ob.show_pw[show_idx] ? CUI_ICON_EYE_OFF : CUI_ICON_EYE,
                        .variant = CUI_BUTTON_OUTLINE,
                        .tooltip = "نمایش یا پنهان کردن رمز"))
                    A.ob.show_pw[show_idx] = !A.ob.show_pw[show_idx];
                cui_pop_id(ui);
            }
        }
    }
}
static void ob_select(cui_ctx *ui, const char *label, const char *id,
                      const char *const *items, int n, int *idx) {
    cui_column(ui, .gap = 8, .direction = CUI_DIRECTION_RTL) {
        text_r(ui, label, 12, C_TEXT, 1);
        cui_select(ui, id, items, n, idx, .width = CUI_FILL);
    }
}
static void ob_btn(cui_ctx *ui, const char *label, const char *action,
                   int primary, int disabled) {
    cui_push_id(ui, action);
    cui_push_disabled(ui, disabled);
    float bw = zpx(135);
    if (primary) {
        cui_text_metrics m = cui_measure_text(ui, CUI_FONT_MEDIUM,
                                              15 * zoom_factor(), label, -1);
        if (m.width + 38 * zoom_factor() > bw) bw = m.width + 38 * zoom_factor();
    }
    if (cui_button(ui, label,
                   .variant = primary ? CUI_BUTTON_PRIMARY : CUI_BUTTON_OUTLINE,
                   .width = primary ? CUI_PX(bw) : CUI_FIT))
        dispatch_action(action, HL_ENT_NONE, 0, ROUTES[A.route].id);
    cui_pop_disabled(ui);
    cui_pop_id(ui);
}
static void ob_btn_danger(cui_ctx *ui, const char *label, const char *action,
                          int disabled) {
    cui_push_id(ui, action);
    cui_push_disabled(ui, disabled);
    if (cui_button(ui, label, .variant = CUI_BUTTON_DANGER,
                   .width = CUI_PX(zpx(135))))
        dispatch_action(action, HL_ENT_NONE, 0, ROUTES[A.route].id);
    cui_pop_disabled(ui);
    cui_pop_id(ui);
}
/* Stepper (New Layouts v2): completed = mint circle + green check,
 * current = filled primary + white number, upcoming = muted. */
typedef struct { int step; } ObStepsPaint;
static void ob_steps_paint(cui_ctx *ui, cui_rect r, void *user) {
    ObStepsPaint *sp = user;
    static const char *labels[] = {"کسب‌وکار", "دوره مالی", "انبار و صندوق",
                                   "مدیر", "پشتیبان", "بازبینی"};
    float z = zoom_factor();
    float seg = r.w / 6;
    float cy = r.y + 14 * z;
    /* connector behind circles (RTL: step 1 at right) */
    float x1 = r.x + seg * 0.5f, x2 = r.x + r.w - seg * 0.5f;
    cui_draw_line(ui, (cui_vec2){x1, cy}, (cui_vec2){x2, cy}, 2 * z,
                  A.dark ? CUI_RGB(0x24473a) : CUI_RGB(0xe5e7eb));
    if (sp->step > 1) {
        float done_x = r.x + r.w - seg * (sp->step - 0.5f);
        cui_draw_line(ui, (cui_vec2){done_x, cy}, (cui_vec2){x2, cy},
                      2 * z, CUI_RGB(0x16a34a));
    }
    for (int i = 0; i < 6; i++) {
        float cx = r.x + r.w - seg * (i + 0.5f);
        int cur = i + 1 == sp->step, past = i + 1 < sp->step;
        cui_color bg = cur ? CUI_RGB(0x16a34a)
                       : past ? (A.dark ? CUI_RGB(0x123b2a)
                                        : CUI_RGB(0xdcfce7))
                              : (A.dark ? CUI_RGB(0x14231d)
                                        : CUI_RGB(0xf3f4f6));
        cui_draw_circle(ui, (cui_vec2){cx, cy}, 14 * z, bg);
        if (past) {
            cui_draw_icon(ui, CUI_ICON_CHECK,
                          (cui_rect){cx - 8 * z, cy - 8 * z, 16 * z, 16 * z},
                          14 * z, CUI_RGB(0x16a34a));
        } else {
            char num[4]; snprintf(num, sizeof num, "%d", i + 1);
            cui_text_metrics m = cui_measure_text(ui, CUI_FONT_BODY,
                                                  11 * z, num, -1);
            cui_draw_text(ui, CUI_FONT_BODY, 11 * z,
                          (cui_vec2){cx - m.width/2, cy - 7 * z},
                          cur ? CUI_RGB(0xffffff) : C_MUTED, num, -1);
        }
        cui_text_metrics m = cui_measure_text(
            ui, cur ? CUI_FONT_MEDIUM : CUI_FONT_BODY, 11 * z, labels[i], -1);
        cui_draw_text(ui, cur ? CUI_FONT_MEDIUM : CUI_FONT_BODY, 11 * z,
                      (cui_vec2){cx - m.width/2, r.y + 33 * z},
                      cur ? CUI_RGB(0x16a34a) : C_MUTED, labels[i], -1);
    }
    cui_draw_line(ui, (cui_vec2){r.x, r.y + r.h - 1},
                  (cui_vec2){r.x + r.w, r.y + r.h - 1}, 1, C_BORDER);
}
static void ob_steps(cui_ctx *ui, int step) {
    ObStepsPaint sp = {step};
    cui_canvas(ui, "ob-steps", CUI_FILL, CUI_PX(15 + 28 + 5 + 16),
               ob_steps_paint, &sp, sizeof sp);
}
/* Notice box: kind 0 info (mint), 1 warning (amber), 2 error (red). */
static void ob_notice_kind(cui_ctx *ui, const char *note, int kind) {
    cui_color bg = kind == 2 ? (A.dark ? CUI_RGB(0x3b1d1d) : CUI_RGB(0xfee2e2))
                   : kind == 1 ? (A.dark ? CUI_RGB(0x3a2c10) : CUI_RGB(0xfef3c7))
                               : (A.dark ? CUI_RGB(0x123b2a) : CUI_RGB(0xf0fdf4));
    cui_color fg = kind == 2 ? C_DANGER : kind == 1 ? C_WARN
                                                     : CUI_RGB(0x16a34a);
    cui_box(ui, .dir = CUI_ROW, .width = CUI_FILL, .pad_x = 16, .pad_y = 12,
            .gap = 8, .bg = bg, .border = 1, .border_color = C_BORDER,
            .radius = 12, .align = CUI_ALIGN_CENTER,
            .direction = CUI_DIRECTION_RTL) {
        cui_icon(ui, kind ? CUI_ICON_TRIANGLE_ALERT : CUI_ICON_INFO, 20, fg);
        cui_text(ui, note, .size = 12, .color = C_MUTED,
                 .align = CUI_TEXT_RIGHT, .direction = CUI_DIRECTION_RTL);
    }
}
static void ob_notice(cui_ctx *ui, const char *note) {
    ob_notice_kind(ui, note, 0);
}
static int ob_small(cui_ctx *ui) {
    return bp_small(ui) || cui_viewport_size(ui).x <= 800 * zoom_factor();
}
static void ob_pair_begin(cui_ctx *ui, int small) {
    cui_box_begin(ui, &(cui_box){._ = 0,
        .dir = small ? CUI_COLUMN : CUI_ROW, .width = CUI_FILL,
        .gap = small ? 17 : 20, .direction = CUI_DIRECTION_RTL});
}
static void ob_half_begin(cui_ctx *ui, int small) {
    cui_box_begin(ui, &(cui_box){._ = 0, .dir = CUI_COLUMN,
        .width = small ? CUI_FILL : CUI_GROW(1),
        .direction = CUI_DIRECTION_RTL});
}
static void ob_readonly(cui_ctx *ui, const char *label, const char *value) {
    cui_column(ui, .gap = 8, .direction = CUI_DIRECTION_RTL) {
        text_r(ui, label, 12, C_TEXT, 1);
        cui_box(ui, .dir = CUI_ROW, .width = CUI_FILL, .pad_x = 12,
                .height = CUI_PX(zpx(44)), .bg = A.dark ? CUI_RGB(0x0c1713) : CUI_RGB(0xf3f4f6), .border = 1,
                .border_color = C_BORDER, .radius = 8,
                .align = CUI_ALIGN_CENTER, .direction = CUI_DIRECTION_RTL) {
            cui_text(ui, value, .size = 14, .color = C_TEXT,
                     .align = CUI_TEXT_RIGHT, .direction = CUI_DIRECTION_RTL);
        }
    }
}
static void ob_feature(cui_ctx *ui, const char *icon, const char *title,
                       const char *sub) {
    cui_box(ui, .dir = CUI_COLUMN, .width = CUI_GROW(1), .pad = 16,
            .gap = 8, .bg = A.dark ? CUI_RGB(0x0c1713) : CUI_RGB(0xf0fdf4),
            .border = 1, .border_color = C_BORDER, .radius = 12,
            .direction = CUI_DIRECTION_RTL) {
        cui_box(ui, .width = CUI_PX(zpx(40)), .height = CUI_PX(zpx(40)),
                .bg = A.dark ? CUI_RGB(0x123b2a) : CUI_RGB(0xdcfce7),
                .radius = 8, .align = CUI_ALIGN_CENTER,
                .justify = CUI_JUSTIFY_CENTER) {
            cui_icon(ui, icon, 22, CUI_RGB(0x16a34a));
        }
        text_r(ui, title, 14, C_TEXT, 1);
        text_r(ui, sub, 12, C_MUTED, 0);
    }
}
static void ob_fields(cui_ctx *ui, const char *id, int small) {
    if (!strcmp(id, "welcome")) {
        cui_box(ui, .dir = small ? CUI_COLUMN : CUI_ROW, .width = CUI_FILL,
                .gap = 12, .direction = CUI_DIRECTION_RTL) {
            ob_feature(ui, CUI_ICON_BUILDING_2, "کسب‌وکار محلی",
                       "داده‌ها روی همین دستگاه می‌مانند");
            ob_feature(ui, CUI_ICON_WIFI, "اتصال به میزبان",
                       "حسابداران روی شبکه محلی کار می‌کنند");
            ob_feature(ui, CUI_ICON_FOLDER, "بازیابی پشتیبان",
                       "شروع از نسخه پشتیبان قبلی");
        }
    } else if (!strcmp(id, "success") || !strcmp(id, "removed")) {
        cui_row(ui, .width = CUI_FILL, .justify = CUI_JUSTIFY_CENTER,
                .direction = CUI_DIRECTION_RTL) {
            cui_box(ui, .width = CUI_PX(zpx(72)), .height = CUI_PX(zpx(72)),
                    .bg = A.dark ? CUI_RGB(0x123b2a) : CUI_RGB(0xdcfce7),
                    .radius = 36, .align = CUI_ALIGN_CENTER,
                    .justify = CUI_JUSTIFY_CENTER) {
                cui_icon(ui, CUI_ICON_CIRCLE_CHECK, 40, CUI_RGB(0x16a34a));
            }
        }
    }
    if (!strcmp(id, "connect-host")) {
        net_paths_init();
        if (!hl_net_available()) {
            text_r(ui, "شبکه در این ساخت فعال نیست، چون OpenSSL یافت نشد؛ اتصال ناامن جایگزین نمی‌شود.",
                   13, C_DANGER, 1);
        } else {
            net_client_fields(ui, "connect-host");
            if (A.net.error[0])
                text_r(ui, A.net.error, 13, C_DANGER, 0);
        }
    } else if (!strcmp(id, "setup-business")) {
        ob_pair_begin(ui, small);
        ob_half_begin(ui, small);
        ob_field(ui, "نام کسب‌وکار *", "business.name", A.ob.biz_name,
                 sizeof A.ob.biz_name, "", 1, 0, -1);
        cui_box_end(ui);
        ob_half_begin(ui, small);
        ob_field(ui, "نام مالک", "business.owner", A.ob.owner,
                 sizeof A.ob.owner, "", 1, 0, -1);
        cui_box_end(ui); cui_box_end(ui);
        ob_pair_begin(ui, small);
        ob_half_begin(ui, small);
        ob_field(ui, "کد اقتصادی", "business.tax", A.ob.tax,
                 sizeof A.ob.tax, "", 0, 0, -1);
        cui_box_end(ui);
        ob_half_begin(ui, small);
        ob_field(ui, "شماره تماس", "business.phone", A.ob.phone,
                 sizeof A.ob.phone, "", 0, 0, -1);
        cui_box_end(ui); cui_box_end(ui);
        cui_column(ui, .gap = 6, .direction = CUI_DIRECTION_RTL) {
            text_r(ui, "نشانی", 13, C_TEXT, 1);
            rtl_input(ui, "business.address", A.ob.address,
                      sizeof A.ob.address, "", CUI_FILL, 76, 1, 0, 0);
        }
    } else if (!strcmp(id, "setup-fiscal")) {
        ob_pair_begin(ui, small);
        ob_half_begin(ui, small);
        ob_field(ui, "شروع سال مالی *", "fiscal.start", A.ob.fiscal_start,
                 sizeof A.ob.fiscal_start, "", 0, 0, -1);
        cui_box_end(ui);
        ob_half_begin(ui, small);
        ob_field(ui, "پایان سال مالی *", "fiscal.end", A.ob.fiscal_end,
                 sizeof A.ob.fiscal_end, "", 0, 0, -1);
        cui_box_end(ui); cui_box_end(ui);
        ob_pair_begin(ui, small);
        ob_half_begin(ui, small);
        static const char *curr[] = {"ریال IRR", "دلار USD", "یورو EUR"};
        ob_select(ui, "واحد پول پایه", "fiscal.currency", curr, 3,
                  &A.ob.currency_idx);
        cui_box_end(ui);
        ob_half_begin(ui, small);
        static const char *disp[] = {"تومان", "ریال", "واحد پایه"};
        ob_select(ui, "نمایش مبلغ", "fiscal.display", disp, 3,
                  &A.ob.display_idx);
        cui_box_end(ui); cui_box_end(ui);
        ob_pair_begin(ui, small);
        ob_half_begin(ui, small);
        static const char *cal[] = {"شمسی", "میلادی"};
        ob_select(ui, "تقویم نمایشی", "fiscal.calendar", cal, 2,
                  &A.ob.calendar_idx);
        cui_box_end(ui);
        if (!small) { ob_half_begin(ui, small); cui_box_end(ui); }
        cui_box_end(ui);
    } else if (!strcmp(id, "setup-warehouse")) {
        ob_pair_begin(ui, small);
        ob_half_begin(ui, small);
        ob_field(ui, "نام انبار *", "warehouse.warehouse", A.ob.warehouse,
                 sizeof A.ob.warehouse, "", 1, 0, -1);
        cui_box_end(ui);
        ob_half_begin(ui, small);
        ob_field(ui, "نام صندوق *", "warehouse.cash", A.ob.cash,
                 sizeof A.ob.cash, "", 1, 0, -1);
        cui_box_end(ui); cui_box_end(ui);
    } else if (!strcmp(id, "admin")) {
        ob_pair_begin(ui, small);
        ob_half_begin(ui, small);
        ob_field(ui, "نام نمایشی *", "admin.name", A.ob.admin_name,
                 sizeof A.ob.admin_name, "", 1, 0, -1);
        cui_box_end(ui);
        ob_half_begin(ui, small);
        ob_field(ui, "نام کاربری *", "admin.username", A.ob.admin_user,
                 sizeof A.ob.admin_user, "", 0, 0, -1);
        cui_box_end(ui); cui_box_end(ui);
        ob_pair_begin(ui, small);
        ob_half_begin(ui, small);
        static const char *modes[] = {"بدون رمز عبور", "با رمز عبور"};
        int mode = A.ob.protected_mode ? 1 : 0;
        ob_select(ui, "محافظت از برنامه", "admin.mode", modes, 2, &mode);
        if (mode != (A.ob.protected_mode ? 1 : 0)) {
            A.ob.protected_mode = mode;
            dispatch_action("admin.mode", HL_ENT_NONE, 0, "admin");
        }
        cui_box_end(ui);
        if (!small) { ob_half_begin(ui, small); cui_box_end(ui); }
        cui_box_end(ui);
        if (A.ob.protected_mode) {
            ob_field(ui, "رمز عبور", "admin.password", A.ob.pw,
                     sizeof A.ob.pw, "", 0, 1, 0);
            ob_field(ui, "تکرار رمز عبور", "admin.confirm", A.ob.pw2,
                     sizeof A.ob.pw2, "", 0, 1, 1);
        }
    } else if (!strcmp(id, "recovery-key")) {
        ob_readonly(ui, "کلید اضطراری",
                    A.ob.recovery_key[0] ? A.ob.recovery_key : "—");
        bool ack = A.ob.recovery_ack;
        if (cui_checkbox(ui, "کلید را در جای امن ذخیره کرده‌ام", &ack))
            A.ob.recovery_ack = ack;
    } else if (!strcmp(id, "setup-backup")) {
        ob_pair_begin(ui, small);
        ob_half_begin(ui, small);
        ob_field(ui, "مسیر پشتیبان", "backup.path", A.ob.backup_path,
                 sizeof A.ob.backup_path, "", 0, 0, -1);
        cui_box_end(ui);
        if (!small) { ob_half_begin(ui, small); cui_box_end(ui); }
        cui_box_end(ui);
        bool auto_b = A.ob.backup_auto;
        if (cui_checkbox(ui, "پشتیبان خودکار هنگام اجرای برنامه", &auto_b))
            A.ob.backup_auto = auto_b;
        cui_box(ui, .dir = CUI_COLUMN, .width = CUI_FILL, .pad = 16,
                .gap = 12,
                .bg = A.dark ? CUI_RGB(0x0c1713) : CUI_RGB(0xf0fdf4),
                .border = 1, .border_color = C_BORDER, .radius = 12,
                .direction = CUI_DIRECTION_RTL) {
        cui_row(ui, .width = CUI_FILL, .gap = 8, .align = CUI_ALIGN_CENTER,
                .direction = CUI_DIRECTION_RTL) {
            cui_box(ui, .width = CUI_PX(zpx(36)), .height = CUI_PX(zpx(36)),
                    .bg = A.dark ? CUI_RGB(0x123b2a) : CUI_RGB(0xdcfce7),
                    .radius = 8, .align = CUI_ALIGN_CENTER,
                    .justify = CUI_JUSTIFY_CENTER) {
                cui_icon(ui, CUI_ICON_BADGE_CHECK, 20, CUI_RGB(0x16a34a));
            }
            text_r(ui, "مجوز و اشتراک", 16, C_TEXT, 1);
            cui_box(ui, .pad_x = 8, .pad_y = 4,
                    .bg = A.dark ? CUI_RGB(0x123b2a) : CUI_RGB(0xdcfce7),
                    .radius = 12, .direction = CUI_DIRECTION_RTL) {
                text_r(ui, "آزمایشی ۱۴ روزه", 11, CUI_RGB(0x16a34a), 1);
            }
        }
        ob_field(ui, "نشانی سرور مجوز", "license.endpoint",
                 A.ob.lic_endpoint, sizeof A.ob.lic_endpoint,
                 HL_LICENSE_DEFAULT_ENDPOINT, 0, 0, -1);
        ob_field(ui, "کد آزمایشی یا مجوز (Helium = آزمایشی ۱۴ روزه)",
                 "license.code", A.ob.lic_code, sizeof A.ob.lic_code,
                 "Helium", 0, 0, -1);
        ob_field(ui, "کد معرف (اختیاری)", "license.affiliate",
                 A.ob.lic_affiliate, sizeof A.ob.lic_affiliate,
                 "", 0, 0, -1);
        {
            bool share = A.ob.lic_share != 0;
            if (cui_checkbox(ui,
                "ارسال اطلاعات کسب‌وکار به سرور مجوز برای شناسایی و پشتیبانی",
                &share))
                A.ob.lic_share = share;
        }
        text_r(ui, "دوره آزمایشی پس از ثبت آنلاین روی سرور شروع می‌شود و برای هر دستگاه/کسب‌وکار یک بار است؛ اگر سرور در دسترس نباشد فقط مهلت موقت ۷۲ ساعته دارید. شناسه‌های هش‌شده دستگاه/کسب‌وکار برای جلوگیری از تکرار ارسال می‌شود؛ داده مالی ارسال نمی‌شود.",
               12, C_MUTED, 0);
        }
        ob_pair_begin(ui, small);
        ob_half_begin(ui, small);
        static const char *themes[] = {"روشن", "تاریک", "سیستم"};
        int before_theme = A.ob.theme_idx;
        ob_select(ui, "پوسته", "backup.theme", themes, 3, &A.ob.theme_idx);
        if (A.ob.theme_idx != before_theme) {
            A.prefs.theme_mode = A.ob.theme_idx;
            A.dark = A.ob.theme_idx == 1;
        }
        cui_box_end(ui);
        ob_half_begin(ui, small);
        static const char *langs[] = {"فارسی", "English"};
        ob_select(ui, "زبان", "backup.language", langs, 2, &A.ob.lang_idx);
        cui_box_end(ui); cui_box_end(ui);
    } else if (!strcmp(id, "review")) {
        char summary[640];
        snprintf(summary, sizeof summary,
                 "%s • %s تا %s • %s • %s (%s) • %s",
                 A.ob.biz_name, A.ob.fiscal_start, A.ob.fiscal_end,
                 A.ob.warehouse, A.ob.admin_name, A.ob.admin_user,
                 A.ob.protected_mode ? "با رمز عبور" : "بدون رمز عبور");
        ob_readonly(ui, "خلاصه تنظیمات", summary);
        bool ack = A.ob.review_ack;
        if (cui_checkbox(ui, "اطلاعات را بررسی کردم", &ack))
            A.ob.review_ack = ack;
    } else if (!strcmp(id, "login")) {
        static int biz_idx = 0;
        const char *biz_items[1] = {
            A.ob.login_business[0] ? A.ob.login_business : "—"};
        ob_select(ui, "کسب‌وکار", "login.business", biz_items, 1, &biz_idx);
        ob_field(ui, "نام کاربری", "login.username", A.ob.login_user,
                 sizeof A.ob.login_user, "", 0, 0, -1);
        ob_field(ui, "رمز عبور", "login.password", A.ob.login_pw,
                 sizeof A.ob.login_pw, "", 0, 1, 2);
        bool rem = A.ob.remember;
        if (cui_checkbox(ui, "نام کاربری را به خاطر بسپار", &rem))
            A.ob.remember = rem;
    } else if (!strcmp(id, "login-error")) {
        ob_field(ui, "نام کاربری", "login-error.username", A.ob.login_user,
                 sizeof A.ob.login_user, "", 0, 0, -1);
        ob_field(ui, "رمز عبور", "login-error.password", A.ob.login_pw,
                 sizeof A.ob.login_pw, "", 0, 1, 2);
    } else if (!strcmp(id, "security")) {
        if (A.ob.rotate_auth_open)
            ob_field(ui, "رمز فعلی", "security.rotate-auth.current",
                     A.ob.rotate_pw, sizeof A.ob.rotate_pw, "", 0, 1, 3);
    } else if (!strcmp(id, "set-password")) {
        ob_field(ui, "رمز جدید", "set-password.new", A.ob.set_pw,
                 sizeof A.ob.set_pw, "", 0, 1, 4);
        ob_field(ui, "تکرار رمز جدید", "set-password.confirm",
                 A.ob.set_pw2, sizeof A.ob.set_pw2, "", 0, 1, 5);
    } else if (!strcmp(id, "change-password")) {
        ob_field(ui, "رمز فعلی", "change-password.current",
                 A.ob.change_cur, sizeof A.ob.change_cur, "", 0, 1, 4);
        ob_field(ui, "رمز جدید", "change-password.new", A.ob.change_new,
                 sizeof A.ob.change_new, "", 0, 1, 5);
        ob_field(ui, "تکرار رمز جدید", "change-password.confirm",
                 A.ob.change_confirm, sizeof A.ob.change_confirm, "", 0, 1, 6);
    } else if (!strcmp(id, "remove-password")) {
        static const char *methods[] = {"رمز فعلی", "کلید اضطراری آفلاین"};
        int before = A.ob.remove_method;
        ob_select(ui, "روش تأیید مالکیت", "remove-password.method",
                  methods, 2, &A.ob.remove_method);
        if (A.ob.remove_method != before)
            dispatch_action("remove-password.method", HL_ENT_NONE, 0, id);
        ob_field(ui, "رمز فعلی یا کلید اضطراری", "remove-password.secret",
                 A.ob.remove_secret, sizeof A.ob.remove_secret, "", 0, 1, 7);
    } else if (!strcmp(id, "confirm-remove")) {
        bool ack = A.ob.confirm_ack;
        if (cui_checkbox(ui, "از پیامد حذف رمز آگاه هستم", &ack))
            A.ob.confirm_ack = ack;
    } else if (!strcmp(id, "no-password")) {
        hl_named users[32];
        int n = 0;
        if (A.db) hl_list_local_users(A.db, users, 32, &n);
        const char *items[32];
        int sel = 0;
        for (int i = 0; i < n; i++) {
            items[i] = users[i].name;
            if (!strcmp(A.ob.selected_user, users[i].name)) sel = i;
        }
        if (n == 0) { items[0] = "—"; n = 1; }
        ob_select(ui, "حساب محلی", "no-password.user", items, n, &sel);
        if (A.db && sel < 32 && users[sel].name[0])
            snprintf(A.ob.selected_user, sizeof A.ob.selected_user, "%s",
                     users[sel].name);
    } else if (!strcmp(id, "restore")) {
        cui_column(ui, .gap = 6, .direction = CUI_DIRECTION_RTL) {
            text_r(ui, "فایل پشتیبان", 13, C_TEXT, 1);
            cui_row(ui, .width = CUI_FILL, .gap = 6,
                    .direction = CUI_DIRECTION_RTL) {
                rtl_input(ui, "restore.file", A.ob.restore_path,
                          sizeof A.ob.restore_path, "", CUI_FILL, 44, 0, 0, 0);
                cui_push_id(ui, "restore.file-btn");
                if (cui_button(ui, "انتخاب فایل",
                               .variant = CUI_BUTTON_OUTLINE))
                    dispatch_action("restore.file", HL_ENT_NONE, 0, id);
                cui_pop_id(ui);
            }
        }
        ob_field(ui, "رمز فایل (اگر رمزگذاری شده)", "restore.secret",
                 A.ob.restore_secret, sizeof A.ob.restore_secret, "", 0, 1, 7);
    } else if (!strcmp(id, "restore-review")) {
        char summary[1280];
        snprintf(summary, sizeof summary, "%s — محل جدید: %s",
                 A.ob.restore_summary, A.ob.restore_dest);
        ob_readonly(ui, "خلاصه نمونه", summary);
        bool ack = A.ob.restore_ack;
        if (cui_checkbox(ui, "بازیابی به محل جدید را تأیید می‌کنم", &ack))
            A.ob.restore_ack = ack;
    }
}
static void ob_actions(cui_ctx *ui, const char *id) {
    /* .actions: border-top, padding-top 18, gap 10, wrap; first button
     * min-width 135 (primary, or danger on confirm-remove); last button
     * pushed to the far (left) side via spacer. */
    cui_separator(ui);
    cui_row(ui, .width = CUI_FILL, .gap = 10, .wrap = true,
            .direction = CUI_DIRECTION_RTL) {
        if (!strcmp(id, "welcome")) {
            ob_btn(ui, "راه‌اندازی کسب‌وکار", "welcome.new", 1, 0);
            ob_btn(ui, "اتصال به میزبان", "welcome.connect", 0, 0);
            ob_btn(ui, "بازیابی نسخه پشتیبان", "welcome.restore", 0, 0);
            cui_spacer(ui);
            ob_btn(ui, "خروج", "welcome.exit", 0, 0);
        } else if (!strcmp(id, "connect-host")) {
            ob_btn(ui, "بررسی میزبان", "connect-host.probe", 0,
                   !hl_net_available());
            if (A.net.probe_ok && !A.net.fp_confirmed)
                ob_btn(ui, A.net.fp_mismatch ? "تأیید اثر انگشت جدید"
                                             : "تأیید اثر انگشت",
                       "connect-host.confirm-fingerprint", 0, 0);
            ob_btn(ui, "اتصال", "connect-host.connect", 1,
                   !hl_net_available() || !A.net.probe_ok ||
                       !A.net.fp_confirmed || !A.net.client_user[0] ||
                       !A.net.client_pw[0]);
            ob_btn(ui, "حالت محلی", "connect-host.local-mode", 0, 0);
            cui_spacer(ui);
            ob_btn(ui, "خروج", "connect-host.exit", 0, 0);
        } else if (!strcmp(id, "setup-business")) {
            ob_btn(ui, "ادامه", "business.next", 1, 0);
            ob_btn(ui, "بازگشت", "business.back", 0, 0);
            cui_spacer(ui);
            ob_btn(ui, "لغو راه‌اندازی", "business.cancel", 0, 0);
        } else if (!strcmp(id, "setup-fiscal")) {
            ob_btn(ui, "ادامه", "fiscal.next", 1, 0);
            ob_btn(ui, "بازگشت", "fiscal.back", 0, 0);
            cui_spacer(ui);
            ob_btn(ui, "لغو راه‌اندازی", "fiscal.cancel", 0, 0);
        } else if (!strcmp(id, "setup-warehouse")) {
            ob_btn(ui, "ادامه", "warehouse.next", 1, 0);
            ob_btn(ui, "بازگشت", "warehouse.back", 0, 0);
            cui_spacer(ui);
            ob_btn(ui, "لغو راه‌اندازی", "warehouse.cancel", 0, 0);
        } else if (!strcmp(id, "admin")) {
            ob_btn(ui, "ادامه", "admin.next", 1, 0);
            ob_btn(ui, "بازگشت", "admin.back", 0, 0);
            cui_spacer(ui);
            ob_btn(ui, "لغو راه‌اندازی", "admin.cancel", 0, 0);
        } else if (!strcmp(id, "recovery-key")) {
            ob_btn(ui, "کپی کلید", "recovery-key.copy", 1, !A.ob.recovery_key[0]);
            ob_btn(ui, "ذخیره کلید", "recovery-key.save", 0, !A.ob.recovery_key[0]);
            ob_btn(ui, "ادامه", "recovery-key.next", 0,
                   !A.ob.recovery_ack || !A.ob.recovery_key[0]);
            cui_spacer(ui);
            ob_btn(ui, "بازگشت", "recovery-key.back", 0, 0);
        } else if (!strcmp(id, "setup-backup")) {
            ob_btn(ui, "انتخاب پوشه", "backup.browse", 1, 0);
            ob_btn(ui, "ادامه", "backup.next", 0, 0);
            ob_btn(ui, "بازگشت", "backup.back", 0, 0);
            cui_spacer(ui);
            ob_btn(ui, "لغو راه‌اندازی", "backup.cancel", 0, 0);
        } else if (!strcmp(id, "review")) {
            ob_btn(ui, "ایجاد و شروع", "review.create", 1, !A.ob.review_ack);
            ob_btn(ui, "بازگشت", "review.back", 0, 0);
            cui_spacer(ui);
            ob_btn(ui, "لغو راه‌اندازی", "review.cancel", 0, 0);
        } else if (!strcmp(id, "success")) {
            ob_btn(ui, "شروع استفاده", "success.start", 1, 0);
        } else if (!strcmp(id, "login")) {
            ob_btn(ui, "ورود", "login.submit", 1, 0);
            ob_btn(ui, "حذف رمز عبور", "login.remove", 0, 0);
            cui_spacer(ui);
            ob_btn(ui, "خروج", "login.exit", 0, 0);
        } else if (!strcmp(id, "login-error")) {
            ob_btn(ui, "تلاش مجدد", "login-error.retry", 1, 0);
            cui_spacer(ui);
            ob_btn(ui, "حذف رمز عبور", "login-error.remove", 0, 0);
        } else if (!strcmp(id, "security")) {
            int prot = A.db ? hl_user_protection(A.db, A.auth_user) : -1;
            if (A.ob.rotate_auth_open) {
                ob_btn(ui, "تأیید", "security.rotate-auth.verify", 1, 0);
                cui_spacer(ui);
                ob_btn(ui, "انصراف", "security.rotate-auth.cancel", 0, 0);
            } else if (net_is_remote()) {
                ob_btn(ui, "تغییر رمز عبور", "security.change", 1, prot != 1);
                ob_btn(ui, "قفل نشست", "security.lock", 0, 0);
                cui_spacer(ui);
                ob_btn(ui, "بازگشت", "security.back", 0, 0);
            } else {
                ob_btn(ui, "تعریف رمز جدید", "security.set", prot != 1,
                       prot == 1);
                ob_btn(ui, "تغییر رمز", "security.change", 0, prot != 1);
                ob_btn(ui, "حذف رمز", "security.remove", 0, prot != 1);
                ob_btn(ui, "تولید کلید اضطراری جدید", "security.rotate", 0,
                       prot != 1);
                ob_btn(ui, "قفل برنامه", "security.lock", 0, prot != 1);
                cui_spacer(ui);
                ob_btn(ui, "بازگشت", "security.back", 0, 0);
            }
        } else if (!strcmp(id, "set-password")) {
            ob_btn(ui, "ذخیره رمز", "set-password.save", 1, 0);
            cui_spacer(ui);
            ob_btn(ui, "انصراف", "set-password.cancel", 0, 0);
        } else if (!strcmp(id, "change-password")) {
            ob_btn(ui, "تغییر رمز", "change-password.save", 1, 0);
            cui_spacer(ui);
            ob_btn(ui, "انصراف", "change-password.cancel", 0, 0);
        } else if (!strcmp(id, "remove-password")) {
            ob_btn(ui, "تأیید مالکیت", "remove-password.verify", 1, 0);
            cui_spacer(ui);
            ob_btn(ui, "انصراف", "remove-password.cancel", 0, 0);
        } else if (!strcmp(id, "confirm-remove")) {
            ob_btn_danger(ui, "حذف قطعی رمز", "confirm-remove.remove",
                          !A.ob.confirm_ack);
            cui_spacer(ui);
            ob_btn(ui, "انصراف", "confirm-remove.cancel", 0, 0);
        } else if (!strcmp(id, "removed")) {
            ob_btn(ui, "ورود به هلیوم", "removed.continue", 1, 0);
        } else if (!strcmp(id, "no-password")) {
            ob_btn(ui, "ورود", "no-password.continue", 1,
                   !A.ob.selected_user[0]);
            cui_spacer(ui);
            ob_btn(ui, "خروج", "no-password.exit", 0, 0);
        } else if (!strcmp(id, "restore")) {
            ob_btn(ui, "بررسی فایل", "restore.inspect", 1, 0);
            cui_spacer(ui);
            ob_btn(ui, "بازگشت", "restore.back", 0, 0);
        } else if (!strcmp(id, "restore-review")) {
            ob_btn(ui, "بازیابی", "restore-review.restore", 1,
                   !A.ob.restore_ack);
            cui_spacer(ui);
            ob_btn(ui, "بازگشت", "restore-review.back", 0, 0);
        } else if (!strcmp(id, "cancel-setup")) {
            ob_btn(ui, "ادامه راه‌اندازی", "cancel-setup.stay", 1, 0);
            cui_spacer(ui);
            ob_btn(ui, "حذف پیش‌نویس و بازگشت", "cancel-setup.discard", 0, 0);
        } else if (!strcmp(id, "startup-error")) {
            ob_btn(ui, "تلاش مجدد", "startup-error.retry", 1, 0);
            ob_btn(ui, "انتخاب فضای کاری", "startup-error.choose", 0, 0);
            ob_btn(ui, "بازیابی نسخه پشتیبان", "startup-error.restore", 0, 0);
            cui_spacer(ui);
            ob_btn(ui, "خروج", "startup-error.exit", 0, 0);
        }
    }
}
static void onboarding_view(cui_ctx *ui, const HlRoute *route) {
    if (ob_clipboard_pending) {
        ob_clipboard_pending = 0;
        if (A.ob.recovery_key[0])
            cui_set_clipboard_text(ui, A.ob.recovery_key);
    }
    if (A.enter_pressed) {
        A.enter_pressed = 0;
        static const struct { const char *route, *action; } PRIMARY[] = {
            {"setup-business", "business.next"}, {"setup-fiscal", "fiscal.next"},
            {"setup-warehouse", "warehouse.next"}, {"admin", "admin.next"},
            {"setup-backup", "backup.next"}, {"review", "review.create"},
            {"login", "login.submit"}, {"login-error", "login-error.retry"},
            {"set-password", "set-password.save"},
            {"change-password", "change-password.save"},
            {"remove-password", "remove-password.verify"},
            {"restore", "restore.inspect"},
            {"connect-host", "connect-host.connect"},
        };
        for (size_t i = 0; i < sizeof PRIMARY / sizeof PRIMARY[0]; i++)
            if (!strcmp(route->id, PRIMARY[i].route))
                dispatch_action(PRIMARY[i].action, HL_ENT_NONE, 0, route->id);
        route = &ROUTES[A.route];
    }
    /* New Layouts v2 tokens for every setup layout (assets/tokens.json). */
    cui_theme *t = cui_theme_get(ui);
    t->colors[CUI_TOKEN_BACKGROUND] = A.dark ? CUI_RGB(0x0c1713) : CUI_RGB(0xf3f4f6);
    t->colors[CUI_TOKEN_SURFACE] = A.dark ? CUI_RGB(0x14231d) : CUI_RGB(0xffffff);
    t->colors[CUI_TOKEN_SURFACE_RAISED] = t->colors[CUI_TOKEN_SURFACE];
    t->colors[CUI_TOKEN_SURFACE_MUTED] = A.dark ? CUI_RGB(0x0c1713) : CUI_RGB(0xf3f4f6);
    t->colors[CUI_TOKEN_FOREGROUND] = A.dark ? CUI_RGB(0xecfdf5) : CUI_RGB(0x111827);
    t->colors[CUI_TOKEN_TEXT_SECONDARY] = A.dark ? CUI_RGB(0x9fb3aa) : CUI_RGB(0x6b7280);
    t->colors[CUI_TOKEN_TEXT_MUTED] = t->colors[CUI_TOKEN_TEXT_SECONDARY];
    t->colors[CUI_TOKEN_BORDER] = A.dark ? CUI_RGB(0x24473a) : CUI_RGB(0xe5e7eb);
    t->colors[CUI_TOKEN_BORDER_SUBTLE] = t->colors[CUI_TOKEN_BORDER];
    t->colors[CUI_TOKEN_BORDER_STRONG] = t->colors[CUI_TOKEN_BORDER];
    t->colors[CUI_TOKEN_ACCENT] = CUI_RGB(0x16a34a); /* approved primary */
    t->colors[CUI_TOKEN_ACCENT_STRONG] = CUI_RGB(0x064e3b);
    t->radius_control = 8;
    t->control_md = zpx(42);
    t->text_body = 14;
    C_CANVAS = t->colors[CUI_TOKEN_BACKGROUND];
    C_SURFACE = t->colors[CUI_TOKEN_SURFACE];
    C_TEXT = t->colors[CUI_TOKEN_FOREGROUND];
    C_MUTED = t->colors[CUI_TOKEN_TEXT_SECONDARY];
    C_BORDER = t->colors[CUI_TOKEN_BORDER];
    C_ACCENT = CUI_RGB(0x16a34a);
    C_SOFT = A.dark ? CUI_RGB(0x123b2a) : CUI_RGB(0xdcfce7);

    int step = ob_step_for(route->id);
    int small = ob_small(ui);
    float vw = cui_viewport_size(ui).x, vh = cui_viewport_size(ui).y;
    float z = zoom_factor();
    float card_w = step ? 1160 : 990;
    float max_w = vw - (small ? 24 : 64);
    if (card_w * z > max_w) card_w = max_w / z;
    const char *title = route->title, *sub = route->sub;
    if (!strcmp(route->id, "login")) {
        title = "به هلیوم خوش آمدید";
        sub = "برای ورود، اطلاعات حساب محلی را وارد کنید.";
    }
    cui_scroll(ui, .id = "onboarding", .width = CUI_FILL, .height = CUI_FILL) {
        cui_box(ui, .dir = CUI_COLUMN, .width = CUI_FILL,
                .height = CUI_PX(vh > 680 * z + 64 ? vh : 680 * z + 64),
                .pad = small ? 12 : 32, .gap = 0,
                .align = CUI_ALIGN_CENTER, .justify = CUI_JUSTIFY_CENTER) {
            cui_box(ui, .dir = CUI_ROW, .width = CUI_PX(card_w * z),
                    .min_height = 680 * z, .bg = C_SURFACE, .border = 1,
                    .border_color = C_BORDER, .radius = 16,
                    .clip = true, .direction = CUI_DIRECTION_LTR) {
                if (!small)
                    cui_canvas(ui, "brand", CUI_PX(340 * z), CUI_FILL,
                               brand_paint, NULL, 0);
                cui_box(ui, .dir = CUI_COLUMN, .width = CUI_GROW(1),
                        .min_height = 680 * z,
                        .pad_x = small ? 16 : 32 * z,
                        .pad_y = small ? 16 : 32 * z,
                        .gap = 16, .direction = CUI_DIRECTION_RTL) {
                    if (small) {
                        /* Compact brand header: logo stays visible
                         * when the brand panel is stacked away. */
                        cui_row(ui, .width = CUI_FILL, .gap = 12,
                                .align = CUI_ALIGN_CENTER,
                                .direction = CUI_DIRECTION_RTL) {
                            cui_box(ui, .pad = 8, .bg = CUI_RGB(0xffffff),
                                    .border = 1, .border_color = C_BORDER,
                                    .radius = 12,
                                    .direction = CUI_DIRECTION_RTL) {
                                logo_canvas(ui, "ob-logo-small",
                                            150 * z, 39 * z, 1);
                            }
                            text_r(ui, "حسابداری و انبارداری", 12, C_MUTED, 0);
                        }
                    }
                    cui_text(ui, step ? "HELIUM · راه‌اندازی نخست"
                                      : "HELIUM · فضای کاری محلی",
                             .size = 11, .color = A.dark ? CUI_RGB(0x22c55e)
                                                         : CUI_RGB(0x16a34a),
                             .font = CUI_FONT_MEDIUM, .align = CUI_TEXT_RIGHT,
                             .direction = CUI_DIRECTION_RTL);
                    cui_row(ui, .width = CUI_FILL, .gap = 15,
                            .align = CUI_ALIGN_CENTER,
                            .direction = CUI_DIRECTION_RTL) {
                        cui_box(ui, .width = CUI_PX(42 * z),
                                .height = CUI_PX(42 * z), .pad = 9 * z,
                                .bg = A.dark ? CUI_RGB(0x123b2a)
                                             : CUI_RGB(0xdcfce7),
                                .radius = 12,
                                .align = CUI_ALIGN_CENTER,
                                .justify = CUI_JUSTIFY_CENTER) {
                            const char *icon = CUI_ICON_BUILDING_2;
                            if (strstr(route->id, "password") ||
                                !strcmp(route->id, "login"))
                                icon = CUI_ICON_LOCK;
                            else if (strstr(route->id, "restore"))
                                icon = CUI_ICON_FOLDER;
                            cui_icon(ui, icon, 24, CUI_RGB(0x16a34a));
                        }
                        cui_text(ui, title, .size = 24, .color = C_TEXT,
                                 .font = CUI_FONT_DISPLAY,
                                 .align = CUI_TEXT_RIGHT,
                                 .direction = CUI_DIRECTION_RTL);
                    }
                    cui_text(ui, sub, .size = 14, .color = C_MUTED,
                             .align = CUI_TEXT_RIGHT,
                             .direction = CUI_DIRECTION_RTL);
                    if (step) ob_steps(ui, step);
                    if (A.ob.error[0] && strcmp(route->id, "login-error"))
                        ob_notice_kind(ui, A.ob.error, 2);
                    else if (A.status[0])
                        text_r(ui, A.status, 12, C_ACCENT, 0);
                    /* .fields grid gap 17x20 */
                    cui_box(ui, .dir = CUI_COLUMN, .width = CUI_FILL,
                            .gap = 16, .direction = CUI_DIRECTION_RTL) {
                        ob_fields(ui, route->id, small);
                    }
                    const char *note = ob_note_for(route->id);
                    if (note) {
                        int kind = (!strcmp(route->id, "login-error") ||
                                    !strcmp(route->id, "startup-error")) ? 2
                            : (!strcmp(route->id, "recovery-key") ||
                               !strcmp(route->id, "admin") ||
                               !strcmp(route->id, "remove-password") ||
                               !strcmp(route->id, "confirm-remove") ||
                               !strcmp(route->id, "cancel-setup")) ? 1 : 0;
                        ob_notice_kind(ui, note, kind);
                    }
                    cui_spacer(ui);
                    ob_actions(ui, route->id);
                    cui_text(ui, "Helium • حسابداری و انبارداری",
                             .size = 11, .color = C_MUTED,
                             .align = CUI_TEXT_RIGHT,
                             .direction = CUI_DIRECTION_RTL);
                }
            }
        }
    }
}

static void frame(cui_ctx *ui) {
    A.nfields = 0;
    cui_set_input_hook(ui, input_hook, NULL);
    load_fonts(ui);
    prefs_load();
    if (P_.theme_mode == 2) A.dark = cui_get_theme_mode(ui) == CUI_THEME_DARK;
    apply_theme(ui);
    if (!strcmp(ROUTES[A.route].id, "setup")) go("welcome");
    if (!A.authenticated && !is_onboarding_route(ROUTES[A.route].id)) {
        net_paths_init();
        if (A.net.cfg.mode == 1 && !net_is_remote())
            go("connect-host");
        else
            go(A.db && hl_is_configured(A.db) ? "login" : "welcome");
    }
    const HlRoute *route = &ROUTES[A.route];
    /* Keyboard shortcuts (spec defaults). Zoom: Ctrl+Plus (the '='
     * key, with or without Shift), Ctrl+Minus, Ctrl+0 reset. These
     * are not text-editing keys, so they work while a field is
     * focused without disturbing typing. */
    if (cui_shortcut(ui, CUI_MOD_CTRL, CUI_KEY_EQUAL) ||
        cui_shortcut(ui, CUI_MOD_CTRL | CUI_MOD_SHIFT, CUI_KEY_EQUAL))
        dispatch_action("shell.zoom-in", HL_ENT_NONE, 0, route->id);
    if (cui_shortcut(ui, CUI_MOD_CTRL, CUI_KEY_MINUS))
        dispatch_action("shell.zoom-out", HL_ENT_NONE, 0, route->id);
    if (cui_shortcut(ui, CUI_MOD_CTRL, CUI_KEY_0))
        dispatch_action("shell.zoom-reset", HL_ENT_NONE, 0, route->id);
    if (A.authenticated && !is_onboarding_route(route->id) && cui_shortcut(ui, CUI_MOD_CTRL, CUI_KEY_K)) {
        snprintf(A.focus_id, sizeof A.focus_id, "global-search");
        A.cursor = strlen(A.search); A.anchor = -1; A.search_open = 1;
    }
    if (A.authenticated && !is_onboarding_route(route->id) && cui_shortcut(ui, CUI_MOD_CTRL, CUI_KEY_N)) {
        const char *next = next_route(route->id);
        request_nav(next ? next : "sale-edit");
        route = &ROUTES[A.route];
    }
    if (A.authenticated && !is_onboarding_route(route->id) && cui_shortcut(ui, CUI_MOD_CTRL, CUI_KEY_S)) {
        if (!strcmp(route->kind, "invoice")) invoice_post(route, 1);
        else if (!strcmp(route->kind, "form") || !strcmp(route->kind, "stock") ||
                 !strcmp(route->kind, "journal") || !strcmp(route->kind, "settings"))
            form_save(route->id);
        else if (!strcmp(route->id, "appearance")) appearance_apply(ui);
    }
    if (A.authenticated && !is_onboarding_route(route->id) && cui_shortcut(ui, CUI_MOD_CTRL, CUI_KEY_P)) {
        if (!strcmp(route->id, "invoice-view") || !strcmp(route->id, "print"))
            export_invoice_pdf_ui();
        else go("print");
        route = &ROUTES[A.route];
    }
    if (cui_key_pressed(ui, CUI_KEY_ESCAPE)) {
        A.search_open = 0; A.show_notifications = 0;
        A.profile_menu_req = 2; A.picker_kind = 0;
    }
    if (is_onboarding_route(route->id)) {
        if (cui_key_pressed(ui, CUI_KEY_ESCAPE)) {
            /* Esc = cancel/back, never commit. */
            if (!strcmp(route->id, "cancel-setup"))
                dispatch_action("cancel-setup.stay", HL_ENT_NONE, 0, route->id);
            else if (!strcmp(route->id, "remove-password"))
                dispatch_action("remove-password.cancel", HL_ENT_NONE, 0, route->id);
            else if (!strcmp(route->id, "confirm-remove"))
                dispatch_action("confirm-remove.cancel", HL_ENT_NONE, 0, route->id);
            else if (!strcmp(route->id, "set-password"))
                dispatch_action("set-password.cancel", HL_ENT_NONE, 0, route->id);
            else if (!strcmp(route->id, "change-password"))
                dispatch_action("change-password.cancel", HL_ENT_NONE, 0, route->id);
            else if (!strcmp(route->id, "security")) go("dashboard");
            route = &ROUTES[A.route];
        }
        cui_box(ui, .dir = CUI_COLUMN, .width = CUI_FILL,
                .height = CUI_FILL, .bg = C_CANVAS) {
            onboarding_view(ui, route);
        }
        return;
    }
    int unauthenticated = 0;
    cui_box(ui, .dir = CUI_ROW, .width = CUI_FILL, .height = CUI_FILL,
            .bg = C_CANVAS) {
        /* Clamp content to viewport-minus-sidebar: wide tables at
         * high zoom truncate inside the scroll area instead of
         * pushing the sidebar off-screen. */
        float vw = cui_viewport_size(ui).x;
        cui_size content_w = CUI_FILL;
        if (!unauthenticated && vw > 0)
            content_w = CUI_PX(vw - sidebar_width_px(ui));
        cui_column(ui, .width = content_w, .height = CUI_FILL, .gap = 0) {
            /* Login/setup hide authenticated navigation (contract §0). */
            if (!unauthenticated) header(ui);
            cui_scroll(ui, .id = "content", .width = CUI_FILL, .height = CUI_FILL) {
                cui_column(ui, .width = CUI_FILL,
                           .pad = hl_page_pad(resp_bp(ui)), .gap = 16,
                           .direction = CUI_DIRECTION_RTL) {
                    /* title row: title right, actions left (RTL row);
                     * dashboard carries its own approved title row. */
                    if (strcmp(route->id, "dashboard"))
                    cui_box(ui, .dir = bp_small(ui) ? CUI_COLUMN : CUI_ROW,
                            .wrap = true, .gap = 10, .width = CUI_FILL,
                            .align = bp_small(ui) ? CUI_ALIGN_STRETCH
                                                  : CUI_ALIGN_CENTER,
                            .direction = CUI_DIRECTION_RTL) {
                        cui_row(ui, .gap = 12, .align = CUI_ALIGN_CENTER,
                                .direction = CUI_DIRECTION_RTL) {
                            icon_tile(ui, icon_for(route->icon),
                                      bp_small(ui) ? 40 : 48);
                            cui_column(ui, .gap = 2, .direction = CUI_DIRECTION_RTL) {
                                cui_text(ui, route->title,
                                         .size = bp_small(ui) ? 22 : 28, .color = C_TEXT,
                                         .font = CUI_FONT_DISPLAY, .align = CUI_TEXT_RIGHT,
                                         .nowrap = true, .direction = CUI_DIRECTION_RTL);
                                text_r(ui, route->sub, 13, C_MUTED, 0);
                            }
                        }
                        if (!bp_small(ui)) cui_spacer(ui);
                        else
                            cui_box_begin(ui, &(cui_box){._ = 0, .dir = CUI_ROW,
                                .wrap = true, .width = CUI_FILL, .gap = 10,
                                .align = CUI_ALIGN_CENTER,
                                .direction = CUI_DIRECTION_RTL});
                        if (!strcmp(route->kind, "invoice")) {
                            if (cui_button(ui, "ذخیره پیش‌نویس", .variant = CUI_BUTTON_OUTLINE,
                                           .icon = CUI_ICON_SAVE)) {
                                char act[80];
                                snprintf(act, sizeof act, "%s.save-draft", route->id);
                                dispatch_action(act, HL_ENT_NONE, 0, route->id);
                            }
                        }
                        cui_gap(ui, 10);
                        char label[160];
                        snprintf(label, sizeof label, "%s", route->action);
                        const char *act_icon = CUI_ICON_PLUS;
                        if (strstr(label, "ذخیره") || strstr(label, "ثبت"))
                            act_icon = CUI_ICON_SAVE;
                        else if (strstr(label, "بازخوانی"))
                            act_icon = CUI_ICON_REFRESH_CW;
                        else if (strstr(label, "خروجی"))
                            act_icon = CUI_ICON_DOWNLOAD;
                        else if (strstr(label, "چاپ"))
                            act_icon = CUI_ICON_PRINTER;
                        else if (strstr(label, "بازگشت"))
                            act_icon = CUI_ICON_UNDO_2;
                        if (cui_button(ui, label, .variant = CUI_BUTTON_PRIMARY,
                                       .icon = act_icon)) {
                            if (!strcmp(route->id, "appearance"))
                                appearance_apply(ui);
                            else if (!strcmp(route->kind, "invoice")) {
                                char act[80];
                                snprintf(act, sizeof act, "%s.primary", route->id);
                                dispatch_action(act, HL_ENT_NONE, 0, route->id);
                            } else if (!strcmp(route->kind, "form") ||
                                       !strcmp(route->kind, "stock") ||
                                       !strcmp(route->kind, "journal") ||
                                       !strcmp(route->kind, "settings")) {
                                char act[80];
                                snprintf(act, sizeof act, "%s.save", route->id);
                                /* viewer role gate lives in page_action */
                                page_action(route);
                                (void)act;
                            } else {
                                char act[80];
                                snprintf(act, sizeof act, "%s.new", route->id);
                                int h = 0;
                                if (hl_action_resolve(act, &h))
                                    dispatch_action(act, HL_ENT_NONE, 0, route->id);
                                else page_action(route);
                            }
                        }
                        if (bp_small(ui)) cui_box_end(ui);
                    }
                    if (A.status[0]) {
                        cui_box(ui, .width = CUI_FILL, .pad = 12, .bg = C_SOFT,
                                .radius = 8, .direction = CUI_DIRECTION_RTL) {
                            text_r(ui, A.status, 13, C_ACCENT, 0);
                        }
                    }
                    scan_view(ui);
                    picker_view(ui);
                    attachment_viewer_dialog(ui);
                    /* Destructive confirm: Cancel is the default/first
                     * action; Esc also cancels, never confirms. */
                    if (A.confirm_kind) {
                        bool open = true;
                        const char *title = A.confirm_kind == 1 ? "ابطال سند" :
                            A.confirm_kind == 2 ? "حذف پیش‌نویس" :
                            A.confirm_kind == 4 ? "حذف اسکرین‌شات پرداخت" :
                                                  "وصول چک";
                        cui_dialog(ui, title, &open, .width = dialog_w(ui, 440)) {
                            text_r(ui, A.confirm_kind == 1
                                ? "سند قطعی با سند برگشتی باطل می‌شود و حذف فیزیکی نمی‌شود."
                                : A.confirm_kind == 2
                                ? "فقط پیش‌نویس حذف می‌شود."
                                : A.confirm_kind == 4
                                ? "این اسکرین‌شات پرداخت از فاکتور حذف می‌شود؛ سند مالی تغییر نمی‌کند."
                                : "چک وصول‌شده و سند دریافت/پرداخت آن ثبت می‌شود.",
                                13, C_TEXT, 0);
                            cui_dialog_footer(ui) {
                                if (cui_button(ui, "انصراف", .variant = CUI_BUTTON_PRIMARY))
                                    dispatch_action("confirm-dialog.cancel",
                                                    HL_ENT_NONE, 0, route->id);
                                if (cui_button(ui, "تأیید", .variant = CUI_BUTTON_OUTLINE))
                                    dispatch_action("confirm-dialog.confirm",
                                                    HL_ENT_NONE, 0, route->id);
                            }
                        }
                        if (!open) dispatch_action("confirm-dialog.cancel",
                                                   HL_ENT_NONE, 0, route->id);
                    }
                    /* Dirty navigation guard: Stay / Discard / Save draft. */
                    if (A.pending_nav[0]) {
                        bool open = true;
                        cui_dialog(ui, "تغییرات ذخیره‌نشده", &open, .width = dialog_w(ui, 460)) {
                            text_r(ui, "تغییرات این صفحه ذخیره نشده است.", 13, C_TEXT, 0);
                            cui_dialog_footer(ui) {
                                if (cui_button(ui, "ماندن", .variant = CUI_BUTTON_PRIMARY))
                                    dispatch_action("dirty-dialog.stay",
                                                    HL_ENT_NONE, 0, route->id);
                                if (!strcmp(route->kind, "invoice") &&
                                    cui_button(ui, "ذخیره پیش‌نویس",
                                               .variant = CUI_BUTTON_OUTLINE)) {
                                    char target[48];
                                    snprintf(target, sizeof target, "%s", A.pending_nav);
                                    A.pending_nav[0] = 0;
                                    invoice_post(route, 1);
                                    A.dirty = 0;
                                    go(target);
                                }
                                if (cui_button(ui, "دور انداختن",
                                               .variant = CUI_BUTTON_GHOST))
                                    dispatch_action("dirty-dialog.discard",
                                                    HL_ENT_NONE, 0, route->id);
                            }
                        }
                        if (!open) dispatch_action("dirty-dialog.stay",
                                                   HL_ENT_NONE, 0, route->id);
                    }
                    if (A.authenticated && A.db) {
                        if (!A.lic.loaded) lic_reload();
                        hl_license_status *ls = &A.lic.status;
                        if ((!ls->can_write || ls->days_left < 4 ||
                             ls->state == HL_LIC_PROVISIONAL) &&
                            strcmp(route->id, "license")) {
                            char msg[512], days[24];
                            hl_format_money(days, sizeof days, ls->days_left);
                            if (!ls->can_write)
                                snprintf(msg, sizeof msg,
                                    "برنامه فقط‌خواندنی است: دوره آزمایشی/اشتراک تمام شده است. مشاهده، گزارش و خروجی ممکن است؛ برای ثبت و ویرایش هلیوم را بخرید و کد مجوز را فعال کنید.");
                            else if (ls->state == HL_LIC_PROVISIONAL)
                                snprintf(msg, sizeof msg,
                                    "مهلت موقت ۷۲ ساعته فعال است (%s روز مانده)؛ برای ثبت دوره آزمایشی ۱۴ روزه به سرور مجوز وصل شوید.", days);
                            else
                                snprintf(msg, sizeof msg,
                                    "فقط %s روز تا پایان دوره آزمایشی/اشتراک مانده است؛ برای ادامه هلیوم را بخرید.", days);
                            cui_box(ui, .dir = CUI_ROW, .width = CUI_FILL,
                                    .pad = 12, .gap = 10, .wrap = true,
                                    .bg = C_SOFT, .radius = 8,
                                    .align = CUI_ALIGN_CENTER,
                                    .direction = CUI_DIRECTION_RTL) {
                                text_r(ui, msg, 13, C_TEXT, 1);
                                cui_spacer(ui);
                                cui_push_id(ui, "license-banner");
                                if (cui_button(ui, "مجوز و اشتراک",
                                               .variant = CUI_BUTTON_PRIMARY,
                                               .size = CUI_SIZE_SM,
                                               .icon = CUI_ICON_SHIELD))
                                    go("license");
                                cui_pop_id(ui);
                            }
                        }
                    }
                    if (!strcmp(route->id, "networking")) networking_view(ui);
                    else if (!strcmp(route->id, "license")) license_view(ui);
                    else if (!strcmp(route->id, "appearance")) appearance_view(ui);
                    else if (!strcmp(route->id, "user-profile")) user_profile_view(ui);
                    else if (!strcmp(route->id, "contact")) contact_view(ui);
                    else if (!strcmp(route->kind, "dashboard")) dashboard(ui);
                    else if (!strcmp(route->kind, "invoice")) invoice_view(ui, route);
                    else if (!strcmp(route->kind, "form") || !strcmp(route->kind, "stock") ||
                             !strcmp(route->kind, "journal") || !strcmp(route->kind, "settings"))
                        form_view(ui, route);
                    else if (!strcmp(route->kind, "reports")) reports_view(ui);
                    else if (!strcmp(route->kind, "print")) print_view(ui);
                    else if (!strcmp(route->kind, "detail")) detail_view(ui);
                    else if (!strcmp(route->kind, "journal-detail")) journal_detail_view(ui);
                    else {
                        card_begin(ui, "table-card");
                        table_view(ui, route, 1);
                        card_end(ui);
                    }
                    cui_row(ui, .width = CUI_FILL, .wrap = true, .gap = 8,
                            .direction = CUI_DIRECTION_RTL) {
                        text_r(ui, net_is_remote()
                                       ? "داده‌های کسب‌وکار روی میزبان شبکه"
                                       : A.net.server
                                             ? "میزبان شبکه محلی فعال است"
                                             : "داده‌های محلی کسب‌وکار",
                               11, C_MUTED, 0);
                        cui_spacer(ui);
                        cui_text(ui, "HELIUM", .size = 11, .color = C_MUTED);
                    }
                }
            }
        }
        if (!unauthenticated) sidebar(ui);
    }
    if (!unauthenticated) nav_drawer(ui);
}

static int write_ppm(const char *path, const unsigned char *rgba, int w, int h) {
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int i = 0; i < w * h; i++) fwrite(rgba + i * 4, 1, 3, f);
    fclose(f);
    return 0;
}
int main(int argc, char **argv) {
    const char *db_path = NULL, *route = "dashboard", *shot = NULL;
    const char *pdf_doc = NULL, *pdf_path = NULL;
    int pdf_page = HL_PAGE_A4, route_explicit = 0, zoom_arg = 0, dark_arg = 0;
    int net_host_port_arg = 0;
    const char *lic_activate_arg = NULL, *lic_endpoint_arg = NULL;
    int lic_share_arg = -1, lic_status_arg = 0, lic_refresh_arg = 0;
    const char *connect_host_arg = NULL, *connect_user_arg = NULL;
    const char *connect_fp_arg = NULL;
    int connect_port_arg = 0;
    int win_w = 1440, win_h = 900;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--db") && i + 1 < argc) db_path = argv[++i];
        else if (!strcmp(argv[i], "--route") && i + 1 < argc) {
            route = argv[++i]; route_explicit = 1;
        }
        else if (!strcmp(argv[i], "--screenshot") && i + 1 < argc) shot = argv[++i];
        else if (!strcmp(argv[i], "--size") && i + 1 < argc) {
            int w = 0, h = 0;
            if (sscanf(argv[++i], "%dx%d", &w, &h) == 2 &&
                w >= HL_MIN_WINDOW_W && w <= 3840 && h >= HL_MIN_WINDOW_H && h <= 2160) {
                win_w = w; win_h = h;
            }
        }
        else if (!strcmp(argv[i], "--dark")) { A.dark = 1; dark_arg = 1; }
        else if (!strcmp(argv[i], "--nav-open")) A.nav_open = 1;
        else if (!strcmp(argv[i], "--profile-menu")) A.profile_menu_req = 1; /* dev/screenshot preset */
        else if (!strcmp(argv[i], "--notifications-open")) A.lic.notif_req = 1;
        else if (!strcmp(argv[i], "--license-activate") && i + 1 < argc)
            lic_activate_arg = argv[++i];
        else if (!strcmp(argv[i], "--license-endpoint") && i + 1 < argc)
            lic_endpoint_arg = argv[++i];
        else if (!strcmp(argv[i], "--license-share")) lic_share_arg = 1;
        else if (!strcmp(argv[i], "--license-status")) lic_status_arg = 1;
        else if (!strcmp(argv[i], "--license-refresh")) lic_refresh_arg = 1;
        else if (!strcmp(argv[i], "--net-host-port") && i + 1 < argc)
            net_host_port_arg = atoi(argv[++i]); /* dev/screenshot preset */
        else if (!strcmp(argv[i], "--connect-host") && i + 1 < argc)
            connect_host_arg = argv[++i];
        else if (!strcmp(argv[i], "--connect-port") && i + 1 < argc)
            connect_port_arg = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--connect-user") && i + 1 < argc)
            connect_user_arg = argv[++i];
        else if (!strcmp(argv[i], "--connect-fingerprint") && i + 1 < argc)
            connect_fp_arg = argv[++i];
        else if (!strcmp(argv[i], "--zoom") && i + 1 < argc)
            zoom_arg = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--search") && i + 1 < argc) {
            snprintf(A.search, sizeof A.search, "%s", argv[++i]);
            snprintf(A.focus_id, sizeof A.focus_id, "global-search");
            A.search_open = 1;
        }
        else if (!strcmp(argv[i], "--discount-pct") && i + 1 < argc)
            snprintf(hl_shot_discount_pct, sizeof hl_shot_discount_pct,
                     "%s", argv[++i]);
        else if (!strcmp(argv[i], "--line-price") && i + 1 < argc)
            snprintf(hl_shot_line_price, sizeof hl_shot_line_price,
                     "%s", argv[++i]);
        else if (!strcmp(argv[i], "--line-discount") && i + 1 < argc)
            snprintf(hl_shot_line_discount, sizeof hl_shot_line_discount,
                     "%s", argv[++i]);
        else if (!strcmp(argv[i], "--report-from") && i + 1 < argc) {
            snprintf(A.report_from, sizeof A.report_from, "%s", argv[++i]);
            hl_jalali_to_iso(A.report_from, A.report_from_iso,
                             sizeof A.report_from_iso);
        }
        else if (!strcmp(argv[i], "--report-to") && i + 1 < argc) {
            snprintf(A.report_to, sizeof A.report_to, "%s", argv[++i]);
            hl_jalali_to_iso(A.report_to, A.report_to_iso,
                             sizeof A.report_to_iso);
        }
        else if (!strcmp(argv[i], "--user-id") && i + 1 < argc)
            A.sel_user_id = atoll(argv[++i]);
        else if (!strcmp(argv[i], "--contact-id") && i + 1 < argc)
            A.sel_contact_id = atoll(argv[++i]);
        else if (!strcmp(argv[i], "--document-id") && i + 1 < argc)
            A.sel_document_id = atoll(argv[++i]);
        else if (!strcmp(argv[i], "--attachment-id") && i + 1 < argc)
            A.att_viewer_id = atoll(argv[++i]);
        else if (!strcmp(argv[i], "--scan-image") && i + 1 < argc) {
            snprintf(A.scan.preset_image, sizeof A.scan.preset_image,
                     "%s", argv[++i]);
            A.scan.open = 1;
        }
        else if (!strcmp(argv[i], "--scan-code") && i + 1 < argc) {
            snprintf(A.scan.preset_code, sizeof A.scan.preset_code,
                     "%s", argv[++i]);
            A.scan.open = 1;
        }
        else if (!strcmp(argv[i], "--picker") && i + 1 < argc) {
            const char *pk = argv[++i];
            A.picker_kind = !strcmp(pk, "contact") ? 1 :
                            !strcmp(pk, "product") ? 2 :
                            !strcmp(pk, "warehouse") ? 3 :
                            !strcmp(pk, "assignee") ? 5 : 4;
            A.picker_target = -1;
        }
        else if (!strcmp(argv[i], "--export-pdf") && i + 2 < argc) {
            pdf_doc = argv[++i]; pdf_path = argv[++i];
        }
        else if (!strcmp(argv[i], "--page") && i + 1 < argc) {
            const char *pg = argv[++i];
            pdf_page = !strcmp(pg, "a5") ? HL_PAGE_A5 :
                       !strcmp(pg, "thermal") ? HL_PAGE_THERMAL80 : HL_PAGE_A4;
        }
        else if (!strcmp(argv[i], "--help")) {
            printf("helium [--db PATH] [--route ID] [--dark] [--screenshot FILE.ppm]\n"
                   "       [--export-pdf DOC_ID|latest PATH [--page a4|a5|thermal]]\n"
                   "  First use opens onboarding (local business or connect\n"
                   "  to a LAN host); protected accounts always log in at\n"
                   "  startup, unprotected go to dashboard. Client mode\n"
                   "  starts at host connect and never uses local data.\n"
                   "  A fresh install contains no business data.\n");
            return 0;
        }
    }
    char default_path[640];
    if (!db_path) {
        char data_dir[512];
        hl_plat_user_data_dir(data_dir, sizeof data_dir);
        /* Workspace manifest: last created/restored/chosen workspace. */
        char manifest[640];
        snprintf(manifest, sizeof manifest, "%s/workspace.txt", data_dir);
        FILE *mf = fopen(manifest, "r");
        if (mf) {
            if (fgets(default_path, sizeof default_path, mf)) {
                default_path[strcspn(default_path, "\r\n")] = 0;
                if (default_path[0]) db_path = default_path;
            }
            fclose(mf);
        }
        if (!db_path) {
            snprintf(default_path, sizeof default_path, "%s/helium.db",
                     data_dir);
            db_path = default_path;
        }
        hl_plat_ensure_parents(db_path);
    }
    snprintf(A.db_path, sizeof A.db_path, "%s", db_path);
    A.ob.remember = 1;
    snprintf(A.ob.lic_endpoint, sizeof A.ob.lic_endpoint, "%s",
             HL_LICENSE_DEFAULT_ENDPOINT);
    snprintf(A.lic.endpoint, sizeof A.lic.endpoint, "%s",
             HL_LICENSE_DEFAULT_ENDPOINT);
    prefs_defaults();
    net_paths_init();
    /* Startup state machine: inspect without modifying. No workspace
     * -> welcome (no DB file is created yet); corrupt -> error;
     * protected -> login; unprotected -> dashboard/account select. */
    hl_workspace_info ws;
    hl_workspace_inspect(db_path, &ws);
    char err[256] = "";
    int client_mode = !pdf_path &&
                      (connect_host_arg || A.net.cfg.mode == 1);
    if (connect_host_arg) {
        /* Dev/screenshot preset: password only from the environment,
         * fingerprint must be supplied and confirmed before login. */
        snprintf(A.net.client_host, sizeof A.net.client_host, "%s",
                 connect_host_arg);
        if (connect_port_arg)
            snprintf(A.net.client_port, sizeof A.net.client_port, "%d",
                     connect_port_arg);
        if (connect_user_arg)
            snprintf(A.net.client_user, sizeof A.net.client_user, "%s",
                     connect_user_arg);
        const char *pw = getenv("HELIUM_CONNECT_PASSWORD");
        if (pw) snprintf(A.net.client_pw, sizeof A.net.client_pw, "%s", pw);
        if (!connect_fp_arg || !pw) {
            /* Probe-only preset: show fingerprint confirmation screen;
             * no password is sent. */
            if (!net_probe()) {
                fprintf(stderr, "helium: connect preset failed: %s\n",
                        A.net.error);
                return 1;
            }
            route = "connect-host";
        } else if (!net_probe() ||
            strcmp(A.net.probe_fp, connect_fp_arg)) {
            fprintf(stderr, "helium: connect preset failed: %s\n",
                    A.net.error[0] ? A.net.error : A.net.probe_fp);
            return 1;
        }
        else {
            net_action("connect-host.confirm-fingerprint", 0);
            net_action("connect-host.connect", 0);
            if (!net_is_remote()) {
                fprintf(stderr, "helium: connect preset failed: %s\n",
                        A.net.error);
                return 1;
            }
            if (!route_explicit) route = "dashboard";
        }
    } else if (client_mode) {
        /* Client startup: host login/connect only. Never silently
         * fall back to local business data. */
        A.authenticated = 0;
        A.locked = 1;
        if (!route_explicit || !is_onboarding_route(route))
            route = "connect-host";
        set_status_ok("حالت شبکه فعال است؛ برای ادامه به میزبان وصل شوید. داده محلی استفاده نمی‌شود.");
    } else if (pdf_path || ws.configured) {
        A.db = hl_open(db_path, err, sizeof err);
        if (!A.db) { fprintf(stderr, "helium: %s\n", err); return 1; }
    }
    if (pdf_path) {
        int64_t doc = 0;
        int rc = !strcmp(pdf_doc, "latest")
                     ? hl_latest_invoice_id(A.db, &doc)
                     : (doc = atoll(pdf_doc), HL_OK);
        if (rc == HL_OK) rc = hl_export_invoice_pdf(A.db, doc, pdf_path, pdf_page);
        if (rc != HL_OK) {
            fprintf(stderr, "helium: %s\n", hl_last_error(A.db));
            hl_close(A.db);
            return 1;
        }
        printf("PDF saved: %s\n", pdf_path);
        hl_close(A.db);
        return 0;
    }
    if ((lic_activate_arg || lic_status_arg || lic_refresh_arg) && A.db) {
        int rc = HL_OK;
        if (lic_activate_arg)
            rc = hl_license_activate(A.db, lic_activate_arg,
                                     lic_endpoint_arg, lic_share_arg);
        else if (lic_refresh_arg)
            rc = hl_license_refresh(A.db);
        hl_license_status ls;
        hl_license_status_get(A.db, &ls);
        printf("license state=%d can_write=%d days_left=%d plan=%s "
               "expires=%lld endpoint=%s detail=%s\n",
               ls.state, ls.can_write, ls.days_left, ls.plan,
               (long long)ls.expires_at, ls.endpoint, ls.detail);
        if (rc != HL_OK)
            fprintf(stderr, "helium: %s\n", hl_last_error(A.db));
        hl_close(A.db);
        return rc == HL_OK ? 0 : 1;
    }
    if (client_mode) {
        /* already routed to connect-host / connected dashboard */
    } else if (ws.state == HL_START_ERROR) {
        if (A.db) { hl_close(A.db); A.db = NULL; }
        route = "startup-error";
    } else if (ws.state == HL_START_WELCOME) {
        if (A.db) { hl_close(A.db); A.db = NULL; }
        if (!route_explicit || !is_onboarding_route(route))
            route = "welcome";
    } else {
        hl_workspace_info st;
        hl_startup_state(A.db, &st);
        snprintf(A.ob.login_business, sizeof A.ob.login_business, "%s",
                 st.business_name);
        char remember[8] = "";
        hl_get_setting(A.db, "auth.remember", remember, sizeof remember);
        A.ob.remember = strcmp(remember, "0") != 0;
        if (A.ob.remember)
            snprintf(A.ob.login_user, sizeof A.ob.login_user, "%s",
                     st.username);
        if (st.state == HL_START_LOGIN) {
            A.locked = 1;
            A.authenticated = 0;
            if (!route_explicit || !is_onboarding_route(route))
                route = "login";
            if (!strcmp(route, "login-error"))
                snprintf(A.ob.error, sizeof A.ob.error,
                         "نام کاربری یا رمز عبور صحیح نیست.");
        } else if (st.state == HL_START_ACCOUNT_SELECT) {
            A.authenticated = 0;
            if (!route_explicit) route = "no-password";
        } else {
            /* Unprotected: saved-session expectation preserved. */
            snprintf(A.auth_user, sizeof A.auth_user, "%s", st.username);
            A.authenticated = 1;
            if (st.username[0]) hl_session_start(A.db, st.username);
            if (!route_explicit) route = "dashboard";
        }
    }
    if (!client_mode && !pdf_path && A.db && hl_is_configured(A.db) &&
        (net_host_port_arg ||
         (A.net.cfg.host_enabled && A.net.cfg.host_autostart))) {
        if (net_host_port_arg)
            snprintf(A.net.host_port, sizeof A.net.host_port, "%d",
                     net_host_port_arg);
        if (!net_host_start_as(0))
            set_status_ok(A.net.error);
    }
    if (!client_mode && A.db && hl_is_configured(A.db)) {
        lic_reload();
        if (A.lic.status.state == HL_LIC_PROVISIONAL ||
            A.lic.status.share_business) {
            if (hl_license_refresh(A.db) == HL_OK) lic_reload();
        }
    }
    prefs_load();
    if (dark_arg) { A.prefs.theme_mode = 1; A.dark = 1; }
    if (zoom_arg) { /* dev/screenshot override, not persisted */
        A.prefs.scale = hl_zoom_clamp(zoom_arg);
        A.prefs_draft.scale = A.prefs.scale;
    }
    go(route);
    cui_app_desc desc = {.title = "Helium — هلیوم", .width = win_w, .height = win_h,
        .min_width = HL_MIN_WINDOW_W, .min_height = HL_MIN_WINDOW_H,
        .theme = A.dark ? CUI_THEME_DARK : CUI_THEME_LIGHT,
        .follow_system_theme = A.prefs.theme_mode == 2,
        .accent = CUI_ACCENT_GREEN, .continuous = shot != NULL, .app_id = "org.helium.Helium"};
    cui_app *app = cui_app_create(&desc);
    if (!app) { fprintf(stderr, "helium: cannot create window\n"); return 1; }
    A.anchor = -1;
    cui_set_input_hook(cui_app_ui(app), input_hook, NULL);
    int frames = 0;
    /* Dev/screenshot only: HELIUM_SHOT_MOUSE="x,y[,down]" injects a real
     * pointer position (and held button) so hover/pressed states render
     * deterministically in --screenshot runs. Inert without --screenshot. */
    float shot_mx = -1, shot_my = -1;
    int shot_down = 0;
    if (shot) {
        const char *sm = getenv("HELIUM_SHOT_MOUSE");
        if (sm) {
            char tail[16] = "";
            if (sscanf(sm, "%f,%f,%15s", &shot_mx, &shot_my, tail) >= 2)
                shot_down = !strcmp(tail, "down");
            else shot_mx = -1;
        }
    }
    while (cui_app_frame(app)) {
        if (shot_mx >= 0 && frames >= 2) {
            cui_input_mouse_move(cui_app_ui(app), shot_mx, shot_my);
            if (shot_down && frames == 3)
                cui_input_mouse_button(cui_app_ui(app), CUI_MOUSE_LEFT, true);
        }
        frame(cui_app_ui(app));
        frames++;
        if (shot && frames >= 12) {
            int w = win_w, h = win_h;
            unsigned char *rgba = malloc((size_t)w * h * 4);
            if (rgba && cui_app_screenshot(app, rgba, w, h))
                write_ppm(shot, rgba, w, h);
            free(rgba);
            break;
        }
    }
    cui_app_destroy(app);
    if (A.net.server) {
        hl_net_server_stop(A.net.server);
        A.net.server = NULL;
    }
    if (A.db) hl_close(A.db);
    return 0;
}
