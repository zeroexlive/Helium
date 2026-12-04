/* Helium (هلیوم) native CUI shell. Layout/tokens follow the design kit
 * screenshots: 224px right RTL sidebar, 65px header, canvas #f5f7f8,
 * accent #087f70, 12px cards. All data comes from helium-core/SQLite. */
#include "helium.h"
#include "routes.h"
#include "text_edit.h"
#include "invoice_lines.h"
#include <cui/cui.h>
#include <cui/cui_app.h>
#include <cui/cui_icons.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <time.h>
#include <math.h>

typedef struct {
    hl_db *db;
    int route;          /* index into ROUTES */
    int dark;
    char search[128];
    char filter[128];
    char status[256];
    int page;
    int pdf_page;       /* HL_PAGE_A4 / HL_PAGE_A5 / HL_PAGE_THERMAL80 */
    /* invoice editor */
    char inv_contact[128], inv_number[32], inv_date[32], inv_warehouse[64];
    char inv_original[32], inv_reason[64], inv_method[64], inv_cash[64];
    char inv_due[32], inv_paid[32], inv_note[256];
    HlEditorLine lines[8];
    int line_count;
    int demo_merge; /* screenshot hook: add first product twice (merged) */
    char discount[32], tax_pct[32];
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
        int sidebar_width, sidebar_collapsed, zebra, grid, contrast;
        int digits; /* 0 Persian, 1 Latin */
        int language; /* 0 fa RTL, 1 en (partial LTR labels) */
        int motion; /* percent, 100 = normal, 0 = reduced */
    } prefs, prefs_draft;
    int prefs_loaded, appearance_editing;
    int search_open, search_sel, enter_pressed;
    int show_notifications, show_user_menu, locked;
    int64_t sel_contact_id, sel_document_id, sel_product_id;
    int64_t pick_contact_id, pick_warehouse_id, pick_cash_id;
    int64_t pick_contact2_id, pick_warehouse2_id, pick_cash2_id, pick_product_id;
    int picker_kind; /* 0 none 1 contact 2 product 3 warehouse 4 cash */
    int picker_target; /* form field index or invoice line or -1 invoice */
    char picker_search[128];
    int sort_col, sort_desc, status_idx;
    char table_status[64];
    int confirm_void, confirm_delete;
    char theme_path[256];
    char accent_hex_input[16];
} App;
static App A;
static void set_status_ok(const char *msg);
static void set_status_err(void);

static const HlRoute *route_by_id(const char *id) {
    for (int i = 0; i < ROUTE_COUNT; i++)
        if (strcmp(ROUTES[i].id, id) == 0) return &ROUTES[i];
    return &ROUTES[0];
}
static void go(const char *id) {
    for (int i = 0; i < ROUTE_COUNT; i++)
        if (strcmp(ROUTES[i].id, id) == 0) { A.route = i; A.page = 0; A.filter[0] = 0; A.status_idx = 0; A.sort_col = -1;
            if (strcmp(ROUTES[A.route].id, "appearance")) A.appearance_editing = 0;
            return; }
}
/* Persisted session: lock/logout write through to the DB so they
 * survive restart; login/setup save an active session (core). */
static void lock_session_ui(void) {
    hl_session_lock(A.db);
    A.locked = 1;
    A.form_route[0] = 0; /* re-prefill login from saved session */
    go("login");
    set_status_ok("نشست قفل شد. برای ادامه وارد شوید.");
}
static void logout_session_ui(void) {
    hl_session_logout(A.db);
    A.locked = 1;
    A.form_route[0] = 0;
    go("login");
    set_status_ok("خارج شدید. برای ورود دوباره وارد شوید.");
}
static void current_username(char *out, size_t cap) {
    hl_session s;
    out[0] = 0;
    if (hl_session_get(A.db, &s) == HL_OK && s.username[0])
        snprintf(out, cap, "%s", s.username);
    else
        hl_get_setting(A.db, "owner_username", out, cap);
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
    if (hl_get_setting(A.db, key, v, sizeof v) == HL_OK && v[0]) return atoi(v);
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
    A.prefs.scale = pref_get_int("ui.scale", 100);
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
    hl_set_setting(A.db, key, buf);
}
static void prefs_save(void) {
    pref_set_int("ui.theme_mode", A.prefs.theme_mode);
    pref_set_int("ui.accent", A.prefs.accent);
    hl_set_setting(A.db, "ui.accent_hex", A.prefs.accent_hex);
    pref_set_int("ui.font_size", A.prefs.font_size);
    pref_set_int("ui.table_font_size", A.prefs.table_font_size);
    pref_set_int("ui.icon_size", A.prefs.icon_size);
    pref_set_int("ui.scale", A.prefs.scale);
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
    if (!strcmp(name, "calendar")) return CUI_ICON_CALENDAR;
    if (!strcmp(name, "shield")) return CUI_ICON_SHIELD;
    if (!strcmp(name, "print")) return CUI_ICON_PRINTER;
    return CUI_ICON_CHEVRON_LEFT;
}
/* Palette from assets/tokens.json */
static cui_color C_CANVAS, C_SURFACE, C_TEXT, C_MUTED, C_BORDER, C_ACCENT, C_SOFT, C_DANGER, C_WARN;
static void palette(void) {
    if (A.dark) {
        C_CANVAS = CUI_RGB(0x111b20); C_SURFACE = CUI_RGB(0x1a282e);
        C_TEXT = CUI_RGB(0xe4efee); C_MUTED = CUI_RGB(0x9eb2b4);
        C_BORDER = CUI_RGB(0x324348); C_ACCENT = CUI_RGB(0x4cc8af);
        C_SOFT = CUI_RGB(0x173a35);
    } else {
        C_CANVAS = CUI_RGB(0xf5f7f8); C_SURFACE = CUI_RGB(0xffffff);
        C_TEXT = CUI_RGB(0x172b2b); C_MUTED = CUI_RGB(0x647778);
        C_BORDER = CUI_RGB(0xe2e8e7); C_ACCENT = CUI_RGB(0x087f70);
        C_SOFT = CUI_RGB(0xe5f5f0);
    }
    C_DANGER = CUI_RGB(0xb74242); C_WARN = CUI_RGB(0x9a681e);
    /* Accent presets + optional custom HEX (contrast-validated on apply). */
    static const unsigned presets[6] = {0x087f70, 0x2563eb, 0x7c3aed,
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
}
static void apply_theme(cui_ctx *ui) {
    palette();
    cui_theme *t = cui_theme_get(ui);
    t->colors[CUI_TOKEN_BACKGROUND] = C_CANVAS;
    t->colors[CUI_TOKEN_SURFACE] = C_SURFACE;
    t->colors[CUI_TOKEN_SURFACE_RAISED] = C_SURFACE;
    t->colors[CUI_TOKEN_SURFACE_MUTED] = A.dark ? CUI_RGB(0x22343b) : CUI_RGB(0xf0f4f4);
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
    t->colors[CUI_TOKEN_SUCCESS] = C_ACCENT;
    t->radius_control = P_.radius > 4 ? P_.radius - 4 : P_.radius;
    t->radius_panel = P_.radius; t->radius_surface = P_.radius;
    t->text_xs = P_.font_size - 3; t->text_sm = P_.font_size - 2;
    t->text_body = P_.font_size; t->text_lg = P_.font_size + 2;
    t->heading[0] = 30; t->heading[1] = 22; t->heading[2] = 16; t->heading[3] = 14;
    t->control_md = P_.density == 1 ? 34 : P_.density == 2 ? 46 : 40;
    t->control_sm = t->control_md - 8; t->control_lg = t->control_md + 6;
    t->font_scale = P_.scale / 100.0f;
    t->motion = P_.motion / 100.0f;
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
    const char *dirs[8];
    char installed[1024] = "";
#ifdef HELIUM_INSTALL_DATA_DIR
    snprintf(installed, sizeof installed, "%s/fonts", HELIUM_INSTALL_DATA_DIR);
#endif
    dirs[0] = getenv("HELIUM_FONT_DIR");
    dirs[1] = "assets/fonts";
    dirs[2] = installed;
#ifdef HELIUM_FONT_DIR
    dirs[3] = HELIUM_FONT_DIR;
#else
    dirs[3] = NULL;
#endif
    dirs[4] = "/usr/share/fonts/truetype/vazirmatn";
    dirs[5] = "/usr/local/share/fonts";
    dirs[6] = "/usr/share/fonts";
    dirs[7] = NULL;
    cui_font regular = -1, medium = -1, bold = -1;
    for (int i = 0; i < 7; i++) {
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
             .font = bold ? CUI_FONT_MEDIUM : CUI_FONT_BODY, .nowrap = true,
             .direction = CUI_DIRECTION_RTL);
}
static void card_begin(cui_ctx *ui, const char *id) {
    cui_box_begin(ui, &(cui_box){._ = 0, .id = id, .dir = CUI_COLUMN,
        .width = CUI_FILL, .pad = 20, .gap = 12, .bg = C_SURFACE,
        .border = 1, .border_color = C_BORDER, .radius = P_.radius,
        .direction = CUI_DIRECTION_RTL});
}
static void card_end(cui_ctx *ui) { cui_box_end(ui); }

/* --- sidebar nav item painted on canvas for exact RTL placement --- */
typedef struct { char label[96]; const char *icon; int selected; } NavPaint;
static void nav_paint(cui_ctx *ui, cui_rect r, void *user) {
    NavPaint *n = user;
    if (n->selected)
        cui_draw_rect(ui, r, CUI_CORNERS(8), C_SOFT);
    cui_color col = n->selected ? C_ACCENT : C_MUTED;
    cui_rect ir = {r.x + r.w - 34, r.y + 8, 20, 20};
    cui_draw_icon(ui, n->icon, ir, P_.icon_size, col);
    cui_text_metrics m = cui_measure_text(ui, CUI_FONT_MEDIUM, 14, n->label, -1);
    cui_draw_text(ui, n->selected ? CUI_FONT_MEDIUM : CUI_FONT_BODY, 14,
                  (cui_vec2){r.x + r.w - 44 - m.width, r.y + 9}, col, n->label, -1);
}
static int nav_item(cui_ctx *ui, const char *id, const char *label, const char *icon, int selected) {
    NavPaint np; memset(&np, 0, sizeof np);
    snprintf(np.label, sizeof np.label, "%s", label);
    np.icon = icon; np.selected = selected;
    cui_canvas_result res = cui_canvas(ui, id, CUI_FILL, CUI_PX(36), nav_paint, &np, sizeof np);
    return res.clicked;
}
static void logo_paint(cui_ctx *ui, cui_rect r, void *user) {
    (void)user;
    cui_draw_rect(ui, r, CUI_CORNERS(10), C_ACCENT);
    cui_color w = CUI_RGB(0xffffff);
    cui_draw_rect(ui, (cui_rect){r.x + 9, r.y + 9, 7, 22}, CUI_CORNERS(2), w);
    cui_draw_rect(ui, (cui_rect){r.x + 21, r.y + 9, 10, 9}, CUI_CORNERS(2), w);
    cui_draw_rect(ui, (cui_rect){r.x + 21, r.y + 22, 10, 9}, CUI_CORNERS(2), w);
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
    int focused, rtl, password, search;
    size_t cursor;
    long anchor;
} FieldPaint;
static void field_paint(cui_ctx *ui, cui_rect r, void *user) {
    FieldPaint *f = user;
    cui_draw_rect_border(ui, r, CUI_CORNERS(8), C_SURFACE,
                         f->focused ? C_ACCENT : C_BORDER, f->focused ? 2 : 1);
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
    cui_push_clip(ui, (cui_rect){r.x + 4, r.y + 2, r.w - 8, r.h - 4});
    cui_text_metrics m = cui_measure_text(ui, CUI_FONT_BODY, 14, shown, -1);
    float pad = 12 + (f->search ? 24 : 0);
    float x = f->rtl ? r.x + r.w - pad - m.width : r.x + pad;
    float y = r.y + (r.h > 48 ? 12 : (r.h - 20) / 2);
    if (f->focused && f->anchor >= 0 && display[0] &&
        (size_t)f->anchor != f->cursor) {
        size_t from = (size_t)f->anchor < f->cursor ? (size_t)f->anchor : f->cursor;
        size_t to = (size_t)f->anchor < f->cursor ? f->cursor : (size_t)f->anchor;
        char sel[320];
        size_t n = to - from < sizeof sel - 1 ? to - from : sizeof sel - 1;
        memcpy(sel, f->text + from, n); sel[n] = 0;
        cui_text_metrics sm = cui_measure_text(ui, CUI_FONT_BODY, 14, sel, -1);
        char prefix[320];
        size_t pn = to < sizeof prefix - 1 ? to : sizeof prefix - 1;
        memcpy(prefix, f->text, pn); prefix[pn] = 0;
        cui_text_metrics pm = cui_measure_text(ui, CUI_FONT_BODY, 14, prefix, -1);
        float sx = f->rtl ? r.x + r.w - pad - pm.width : r.x + pad + (pm.width - sm.width);
        cui_draw_rect(ui, (cui_rect){sx, y - 1, sm.width, 22}, CUI_CORNERS(3), C_SOFT);
    }
    if (shown[0])
        cui_draw_text(ui, CUI_FONT_BODY, 14, (cui_vec2){x, y}, col, shown, -1);
    if (f->search)
        cui_draw_icon(ui, CUI_ICON_SEARCH,
                      (cui_rect){r.x + 10, r.y + (r.h - 18) / 2, 18, 18}, 16, C_MUTED);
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
        cui_text_metrics pm = cui_measure_text(ui, CUI_FONT_BODY, 14, prefix, -1);
        float cx = f->rtl ? r.x + r.w - pad - pm.width : r.x + pad + pm.width;
        cui_draw_line(ui, (cui_vec2){cx, y}, (cui_vec2){cx, y + 20}, 1.5f, C_ACCENT);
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
    fp.cursor = focused ? A.cursor : strlen(buf);
    fp.anchor = focused ? A.anchor : -1;
    const cui_canvas_opts opts = {.focusable = true, .component_input = true};
    cui_canvas_result res = cui_canvas_ex(ui, id, width, CUI_PX(height),
                                          field_paint, &fp, sizeof fp, &opts);
    if (res.hovered) cui_set_cursor(ui, CUI_CURSOR_TEXT);
    if (res.clicked) {
        snprintf(A.focus_id, sizeof A.focus_id, "%s", id);
        A.anchor = -1;
        /* Place cursor at nearest cluster boundary to the click (approx.
         * visual mapping via shaped prefix widths). */
        size_t len = strlen(buf), best = len;
        float bestd = 1e9f;
        float pad = 12 + (search ? 24 : 0);
        for (size_t pos = 0;; pos = hl_utf8_next_cluster(buf, pos)) {
            char prefix[320];
            size_t pn = pos < sizeof prefix - 1 ? pos : sizeof prefix - 1;
            memcpy(prefix, buf, pn); prefix[pn] = 0;
            cui_text_metrics pm = cui_measure_text(ui, CUI_FONT_BODY, 14, prefix, -1);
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
        if (clean[0]) hl_text_insert(buf, cap, &A.cursor, clean);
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
        A.search_open = 0; A.show_notifications = 0; A.show_user_menu = 0;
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
        } else hl_text_backspace(buf, &A.cursor);
        return true;
    case CUI_KEY_DELETE:
        if (A.anchor >= 0 && (size_t)A.anchor != A.cursor) {
            size_t from = (size_t)A.anchor < A.cursor ? (size_t)A.anchor : A.cursor;
            size_t to = (size_t)A.anchor < A.cursor ? A.cursor : (size_t)A.anchor;
            hl_text_delete_range(buf, &A.cursor, from, to);
            A.anchor = -1;
        } else hl_text_delete(buf, &A.cursor);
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

static void sidebar(cui_ctx *ui) {
    int collapsed = P_.sidebar_collapsed;
    float width = collapsed ? 72 : (float)P_.sidebar_width;
    cui_box(ui, .dir = CUI_COLUMN, .width = CUI_PX(width), .height = CUI_FILL,
            .pad = collapsed ? 10 : 16, .gap = 4, .bg = C_SURFACE, .border = 1,
            .border_color = C_BORDER, .direction = CUI_DIRECTION_RTL) {
        cui_row(ui, .width = CUI_FILL, .align = CUI_ALIGN_CENTER, .gap = 10,
                .direction = CUI_DIRECTION_RTL) {
            cui_canvas(ui, "logo", CUI_PX(40), CUI_PX(40), logo_paint, NULL, 0);
            if (!collapsed) {
                cui_column(ui, .gap = 0) {
                    text_r(ui, A.prefs.language ? "Helium" : "هلیوم", 20, C_TEXT, 1);
                    text_r(ui, "مدیریت کسب‌وکار", 11, C_MUTED, 0);
                }
                cui_spacer(ui);
            }
            if (cui_icon_button(ui, collapsed ? CUI_ICON_CHEVRON_LEFT : CUI_ICON_CHEVRON_RIGHT,
                                .variant = CUI_BUTTON_GHOST,
                                .tooltip = collapsed ? "باز کردن نوار کناری" : "جمع کردن نوار کناری")) {
                A.prefs.sidebar_collapsed = !collapsed;
                A.prefs_draft.sidebar_collapsed = A.prefs.sidebar_collapsed;
                prefs_save();
            }
        }
        if (!collapsed) {
            cui_gap(ui, 8);
            cui_box(ui, .dir = CUI_ROW, .width = CUI_FILL, .pad = 12, .gap = 10,
                    .bg = A.dark ? CUI_RGB(0x22343b) : CUI_RGB(0xf5f7f8),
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
        static const struct { const char *group; const char *ids[8]; } GROUPS[] = {
            {"فضای کاری", {"dashboard","contacts","sales","purchases","returns",NULL}},
            {"کالا و انبار", {"products","inventory","warehouses","stock-ledger","stock-adjust","stock-count","stock-transfer",NULL}},
            {"مالی", {"payments","cash","expenses","cheques","accounts","journal","reports",NULL}},
            {"مدیریت", {"settings","appearance","fiscal","backup","audit","users",NULL}},
        };
        cui_scroll(ui, .id = "nav-scroll", .width = CUI_FILL, .height = CUI_FILL, .gap = 2) {
            for (size_t g = 0; g < sizeof GROUPS / sizeof GROUPS[0]; g++) {
                cui_gap(ui, 8);
                if (!collapsed) text_r(ui, GROUPS[g].group, 11, C_MUTED, 0);
                for (int i = 0; GROUPS[g].ids[i]; i++) {
                    const HlRoute *r = route_by_id(GROUPS[g].ids[i]);
                    char id[64]; snprintf(id, sizeof id, "nav-%s", r->id);
                    if (nav_item(ui, id, collapsed ? "" : r->title, icon_for(r->icon),
                                 strcmp(ROUTES[A.route].id, r->id) == 0))
                        go(r->id);
                }
            }
        }
        cui_separator(ui);
        if (!collapsed) {
            char sample[8] = "";
            hl_get_setting(A.db, "sample_data", sample, sizeof sample);
            text_r(ui, sample[0] == '1' ? "● آفلاین · داده نمونه" : "● آفلاین", 11, C_MUTED, 0);
        }
    }
}

static void open_search_result(int kind, int64_t id) {
    A.search_open = 0; A.search[0] = 0;
    if (kind == HL_SEARCH_CONTACT) { A.sel_contact_id = id; go("contact"); }
    else if (kind == HL_SEARCH_PRODUCT) { A.sel_product_id = id; go("stock-ledger"); }
    else if (kind == HL_SEARCH_DOCUMENT) { A.sel_document_id = id; go("invoice-view"); }
}
static void header(cui_ctx *ui) {
    cui_box(ui, .dir = CUI_ROW, .width = CUI_FILL, .height = CUI_PX(65),
            .pad_x = 24, .gap = 12, .bg = C_SURFACE, .border = 1,
            .border_color = C_BORDER, .align = CUI_ALIGN_CENTER) {
        if (cui_icon_button(ui, CUI_ICON_CIRCLE_USER, .variant = CUI_BUTTON_OUTLINE,
                            .tooltip = "منوی کاربر"))
            A.show_user_menu = !A.show_user_menu;
        hl_notification notes[24]; int nnotes = 0;
        hl_notifications(A.db, notes, 24, &nnotes);
        char bell_tip[64];
        snprintf(bell_tip, sizeof bell_tip, "اعلان‌ها (%d)", nnotes);
        if (cui_icon_button(ui, CUI_ICON_BELL, .variant = CUI_BUTTON_OUTLINE,
                            .tooltip = bell_tip))
            A.show_notifications = !A.show_notifications;
        if (cui_icon_button(ui, CUI_ICON_LOCK, .variant = CUI_BUTTON_OUTLINE,
                            .tooltip = "قفل نشست"))
            lock_session_ui();
        if (cui_icon_button(ui, A.dark ? CUI_ICON_SUN : CUI_ICON_MOON,
                            .variant = CUI_BUTTON_OUTLINE, .tooltip = "تغییر تم")) {
            A.prefs.theme_mode = A.dark ? 0 : 1;
            A.dark = A.prefs.theme_mode == 1;
            A.prefs_draft.theme_mode = A.prefs.theme_mode;
            cui_set_theme(ui, A.dark ? CUI_THEME_DARK : CUI_THEME_LIGHT);
            prefs_save();
        }
        rtl_input(ui, "global-search", A.search, sizeof A.search,
                  "جست‌وجوی شخص، کالا، سند یا دستور…", CUI_PX(300), 40, 1, 0, 1);
        cui_spacer(ui);
        char crumb[256];
        snprintf(crumb, sizeof crumb, "فضای کاری  /  %s", ROUTES[A.route].title);
        text_r(ui, crumb, 13, C_MUTED, 0);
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
    if (A.show_notifications) {
        hl_notification notes[24]; int nnotes = 0;
        hl_notifications(A.db, notes, 24, &nnotes);
        cui_box(ui, .dir = CUI_COLUMN, .width = CUI_FILL, .pad = 12, .gap = 4,
                .bg = C_SURFACE, .border = 1, .border_color = C_BORDER,
                .radius = P_.radius, .direction = CUI_DIRECTION_RTL) {
            text_r(ui, "اعلان‌ها: کم‌موجودی، سررسید اسناد و چک‌ها", 13, C_TEXT, 1);
            if (!nnotes) text_r(ui, "اعلانی نیست.", 13, C_MUTED, 0);
            for (int i = 0; i < nnotes; i++) {
                char label[380];
                snprintf(label, sizeof label, "%.150s — %.180s", notes[i].title, notes[i].detail);
                cui_push_id_int(ui, i);
                if (cui_button(ui, label, .variant = CUI_BUTTON_GHOST, .full_width = true)) {
                    A.show_notifications = 0;
                    go(notes[i].route);
                }
                cui_pop_id(ui);
            }
        }
    }
    if (A.show_user_menu) {
        char owner[128] = "", role[32] = "";
        current_username(owner, sizeof owner);
        if (owner[0]) hl_user_role(A.db, owner, role, sizeof role);
        cui_box(ui, .dir = CUI_COLUMN, .width = CUI_FILL, .pad = 12, .gap = 4,
                .bg = C_SURFACE, .border = 1, .border_color = C_BORDER,
                .radius = P_.radius, .direction = CUI_DIRECTION_RTL) {
            cui_push_id(ui, "user-menu");
            char line[200];
            snprintf(line, sizeof line, "کاربر: %s · نقش: %s",
                     owner[0] ? owner : "—", role[0] ? role : "owner");
            text_r(ui, line, 13, C_TEXT, 1);
            if (cui_button(ui, "ظاهر برنامه", .variant = CUI_BUTTON_GHOST, .full_width = true)) {
                A.show_user_menu = 0; go("appearance");
            }
            if (cui_button(ui, "تنظیمات", .variant = CUI_BUTTON_GHOST, .full_width = true)) {
                A.show_user_menu = 0; go("settings");
            }
            if (cui_button(ui, "کاربران و دسترسی", .variant = CUI_BUTTON_GHOST, .full_width = true)) {
                A.show_user_menu = 0; go("users");
            }
            if (cui_button(ui, "قفل نشست", .variant = CUI_BUTTON_GHOST, .full_width = true)) {
                A.show_user_menu = 0; lock_session_ui();
            }
            if (cui_button(ui, "خروج", .variant = CUI_BUTTON_GHOST, .full_width = true)) {
                A.show_user_menu = 0; logout_session_ui();
            }
            cui_pop_id(ui);
        }
    }
}

/* --- dashboard --- */
typedef struct { float sales[6], buys[6]; char labels[6][32]; } ChartPaint;
static void chart_paint(cui_ctx *ui, cui_rect r, void *user) {
    ChartPaint *c = user;
    const char (*months)[32] = c->labels;
    float base = r.y + r.h - 24, top = r.y + 8;
    cui_draw_line(ui, (cui_vec2){r.x, base}, (cui_vec2){r.x + r.w, base}, 1, C_BORDER);
    float slot = r.w / 6.0f;
    for (int i = 0; i < 6; i++) {
        /* RTL: first month at right */
        float cx = r.x + slot * (i + 0.5f);
        float hs = (base - top) * c->sales[i], hb = (base - top) * c->buys[i];
        cui_draw_rect(ui, (cui_rect){cx - 26, base - hs, 22, hs}, CUI_CORNERS(4), C_ACCENT);
        cui_draw_rect(ui, (cui_rect){cx + 2, base - hb, 22, hb}, CUI_CORNERS(4),
                      A.dark ? CUI_RGB(0x3d6b62) : CUI_RGB(0xa9cec4));
        cui_text_metrics m = cui_measure_text(ui, CUI_FONT_BODY, 11, months[i], -1);
        cui_draw_text(ui, CUI_FONT_BODY, 11, (cui_vec2){cx - m.width / 2, base + 6},
                      C_MUTED, months[i], -1);
    }
}
static void metric_card(cui_ctx *ui, const char *label, hl_money value,
                        const char *sub, const char *icon) {
    cui_box(ui, .dir = CUI_COLUMN, .width = CUI_FILL, .pad = 18, .gap = 6,
            .bg = C_SURFACE, .border = 1, .border_color = C_BORDER, .radius = 12,
            .direction = CUI_DIRECTION_RTL) {
        cui_row(ui, .width = CUI_FILL, .align = CUI_ALIGN_CENTER,
                .direction = CUI_DIRECTION_RTL) {
            text_r(ui, label, 13, C_MUTED, 0);
            cui_spacer(ui);
            cui_icon(ui, icon, 18, C_ACCENT);
        }
        char buf[128]; hl_format_money(buf, sizeof buf, value);
        cui_text(ui, buf, .size = 24, .color = C_TEXT, .font = CUI_FONT_MEDIUM,
                 .align = CUI_TEXT_RIGHT, .nowrap = true, .direction = CUI_DIRECTION_RTL);
        text_r(ui, sub, 11, C_MUTED, 0);
    }
}
static void table_view(cui_ctx *ui, const HlRoute *route, int with_toolbar);
static void dashboard(cui_ctx *ui) {
    hl_dashboard d; hl_dashboard_data(A.db, &d);
    cui_row(ui, .width = CUI_FILL, .gap = 16, .direction = CUI_DIRECTION_RTL) {
        metric_card(ui, "فروش خالص", d.net_sales, "تومان · ماه جاری", CUI_ICON_FILE_TEXT);
        metric_card(ui, "طلب از مشتریان", d.receivable, "تومان · مانده باز", CUI_ICON_USERS);
        metric_card(ui, "بدهی تأمین‌کنندگان", d.payable, "تومان · مانده باز", CUI_ICON_WALLET);
        metric_card(ui, "ارزش موجودی", d.inventory_value, "تومان · تمام انبارها", CUI_ICON_BOX);
    }
    cui_row(ui, .width = CUI_FILL, .gap = 16, .direction = CUI_DIRECTION_RTL) {
        if (cui_button(ui, "جزئیات فروش", .variant = CUI_BUTTON_GHOST, .full_width = true)) go("report-sales");
        if (cui_button(ui, "جزئیات طلب‌ها", .variant = CUI_BUTTON_GHOST, .full_width = true)) go("report-contacts");
        if (cui_button(ui, "جزئیات بدهی‌ها", .variant = CUI_BUTTON_GHOST, .full_width = true)) go("report-contacts");
        if (cui_button(ui, "جزئیات موجودی", .variant = CUI_BUTTON_GHOST, .full_width = true)) go("inventory");
    }
    cui_row(ui, .width = CUI_FILL, .gap = 16, .direction = CUI_DIRECTION_RTL) {
        cui_box(ui, .dir = CUI_COLUMN, .width = CUI_GROW(2), .pad = 20, .gap = 8,
                .bg = C_SURFACE, .border = 1, .border_color = C_BORDER, .radius = 12,
                .direction = CUI_DIRECTION_RTL) {
            text_r(ui, "روند خرید و فروش", 15, C_TEXT, 1);
            text_r(ui, "■ فروش   ■ خرید", 11, C_MUTED, 0);
            hl_chart ch;
            hl_chart_data(A.db, &ch);
            hl_money mx = 1;
            for (int i = 0; i < 6; i++) {
                if (ch.sales[i] > mx) mx = ch.sales[i];
                if (ch.purchases[i] > mx) mx = ch.purchases[i];
            }
            ChartPaint cp;
            memset(&cp, 0, sizeof cp);
            for (int i = 0; i < 6; i++) {
                cp.sales[i] = ch.sales[i] > 0 ? (float)ch.sales[i] / (float)mx * 0.92f : 0;
                cp.buys[i] = ch.purchases[i] > 0 ? (float)ch.purchases[i] / (float)mx * 0.92f : 0;
                snprintf(cp.labels[i], sizeof cp.labels[i], "%s", ch.labels[i]);
            }
            cui_canvas(ui, "chart", CUI_FILL, CUI_PX(190), chart_paint, &cp, sizeof cp);
        }
        cui_box(ui, .dir = CUI_COLUMN, .width = CUI_GROW(1), .pad = 20, .gap = 12,
                .bg = C_SURFACE, .border = 1, .border_color = C_BORDER, .radius = 12,
                .direction = CUI_DIRECTION_RTL) {
            text_r(ui, "عملیات سریع", 15, C_TEXT, 1);
            if (cui_button(ui, "فاکتور فروش", .variant = CUI_BUTTON_OUTLINE, .full_width = true, .icon = CUI_ICON_FILE_TEXT)) go("sale-edit");
            if (cui_button(ui, "فاکتور خرید", .variant = CUI_BUTTON_OUTLINE, .full_width = true, .icon = CUI_ICON_SHOPPING_CART)) go("purchase-edit");
            if (cui_button(ui, "دریافت وجه", .variant = CUI_BUTTON_OUTLINE, .full_width = true, .icon = CUI_ICON_WALLET)) go("payment-edit");
            if (cui_button(ui, "ثبت مرجوعی", .variant = CUI_BUTTON_OUTLINE, .full_width = true, .icon = CUI_ICON_UNDO_2)) go("return-edit");
        }
    }
    cui_row(ui, .width = CUI_FILL, .gap = 16, .direction = CUI_DIRECTION_RTL) {
        cui_box(ui, .dir = CUI_COLUMN, .width = CUI_GROW(2), .pad = 20, .gap = 8,
                .bg = C_SURFACE, .border = 1, .border_color = C_BORDER, .radius = 12,
                .direction = CUI_DIRECTION_RTL) {
            text_r(ui, "آخرین اسناد", 15, C_TEXT, 1);
            table_view(ui, route_by_id("sales"), 0);
        }
        cui_box(ui, .dir = CUI_COLUMN, .width = CUI_GROW(1), .pad = 20, .gap = 14,
                .bg = C_SURFACE, .border = 1, .border_color = C_BORDER, .radius = 12,
                .direction = CUI_DIRECTION_RTL) {
            text_r(ui, "نیازمند توجه", 15, C_TEXT, 1);
            char buf[128];
            snprintf(buf, sizeof buf, "کالاهای کم‌موجودی");
            cui_row(ui, .width = CUI_FILL, .direction = CUI_DIRECTION_RTL, .align = CUI_ALIGN_CENTER) {
                cui_text(ui, "!", .size = 14, .color = C_WARN, .font = CUI_FONT_MEDIUM);
                cui_gap(ui, 8);
                cui_column(ui, .gap = 0) { text_r(ui, buf, 13, C_TEXT, 0); text_r(ui, "بررسی انبار", 11, C_MUTED, 0); }
                cui_spacer(ui);
                char n[32]; hl_format_money(n, sizeof n, d.low_stock_count);
                cui_text(ui, n, .size = 14, .color = C_WARN, .font = CUI_FONT_MEDIUM);
            }
            cui_row(ui, .width = CUI_FILL, .direction = CUI_DIRECTION_RTL, .align = CUI_ALIGN_CENTER) {
                cui_text(ui, "!", .size = 14, .color = C_DANGER, .font = CUI_FONT_MEDIUM);
                cui_gap(ui, 8);
                cui_column(ui, .gap = 0) { text_r(ui, "مطالبات سررسید گذشته", 13, C_TEXT, 0); text_r(ui, "پیگیری اشخاص", 11, C_MUTED, 0); }
                cui_spacer(ui);
                char n[32]; hl_format_money(n, sizeof n, d.overdue_count);
                cui_text(ui, n, .size = 14, .color = C_DANGER, .font = CUI_FONT_MEDIUM);
            }
            if (cui_button(ui, "مشاهده بدهکاران", .variant = CUI_BUTTON_OUTLINE))
                go("report-contacts");
            if (cui_button(ui, "بررسی موجودی کم", .variant = CUI_BUTTON_OUTLINE))
                go("inventory");
            if (cui_button(ui, "بازنشانی داده‌ها", .variant = CUI_BUTTON_GHOST,
                           .icon = CUI_ICON_REFRESH_CW))
                set_status_ok("داده‌های داشبورد از دفتر ثبت‌شده بازخوانی شد.");
        }
    }
}

/* --- generic DB table with toolbar, tags, pagination footer --- */
static int is_tag(const char *s) {
    static const char *tags[] = {"فعال","قطعی","تسویه","موجود","پیش‌نویس","کمبود",
        "ناموجود","سالم","در جریان","خدمت","غیرفعال","باطل","وصول شده",NULL};
    for (int i = 0; tags[i]; i++) if (!strcmp(s, tags[i])) return 1;
    return 0;
}
static void cell_text(cui_ctx *ui, const char *s, int header) {
    if (!header && is_tag(s)) {
        cui_color bg = C_SOFT, fg = C_ACCENT;
        if (!strcmp(s, "کمبود") || !strcmp(s, "پیش‌نویس")) { bg = CUI_RGB(0xf7ecd4); fg = C_WARN; }
        if (!strcmp(s, "ناموجود") || !strcmp(s, "باطل")) { bg = CUI_RGB(0xf6e3e3); fg = C_DANGER; }
        cui_box(ui, .pad_x = 10, .pad_y = 3, .bg = bg, .radius = 8) {
            cui_text(ui, s, .size = 12, .color = fg, .font = CUI_FONT_MEDIUM,
                     .nowrap = true, .direction = CUI_DIRECTION_RTL);
        }
        return;
    }
    cui_text(ui, s, .size = header ? 12 : P_.table_font_size,
             .color = header ? C_MUTED : C_TEXT,
             .font = header ? CUI_FONT_BODY : CUI_FONT_BODY,
             .align = CUI_TEXT_RIGHT, .nowrap = true, .direction = CUI_DIRECTION_RTL);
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
    if (hl_route_table(A.db, route->id, &t) != HL_OK) {
        text_r(ui, "داده‌ای برای نمایش نیست.", 13, C_MUTED, 0);
        return;
    }
    int cols = route->ncols > 0 ? route->ncols : t.cols;
    if (cols > t.cols) cols = t.cols;
    static const char *statuses[] = {"همه وضعیت‌ها", "قطعی", "پیش‌نویس",
                                     "فعال", "غیرفعال", "باطل"};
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
        if (match && with_toolbar && A.status_idx > 0) {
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
    if (with_toolbar) {
        cui_row(ui, .width = CUI_FILL, .gap = 12, .align = CUI_ALIGN_CENTER,
                .direction = CUI_DIRECTION_RTL) {
            rtl_input(ui, "table-filter", A.filter, sizeof A.filter,
                      "جست‌وجو در فهرست…", CUI_PX(300), 40, 1, 0, 1);
            cui_spacer(ui);
            cui_select(ui, "table-status", statuses, 6, &A.status_idx,
                       .width = CUI_PX(160));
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
                const char *headers[6];
                for (int c = 0; c < cols; c++) headers[c] = route->cols[c];
                if (hl_export_table_csv(&out, headers, cols, path) == HL_OK) {
                    char msg[240];
                    snprintf(msg, sizeof msg, "خروجی CSV ذخیره شد: %.180s", path);
                    set_status_ok(msg);
                } else set_status_ok("خطا در ساخت خروجی CSV.");
                free(out.cells);
            }
        }
    }
    int is_doc_list = !strcmp(route->id, "sales") || !strcmp(route->id, "purchases") ||
                      !strcmp(route->id, "returns") || !strcmp(route->id, "payments");
    int is_master = !strcmp(route->id, "contacts") || !strcmp(route->id, "products");
    float action_w = is_doc_list ? 300 : is_master ? 240 : 90;
    /* header (click to sort) */
    cui_box(ui, .dir = CUI_ROW, .width = CUI_FILL, .pad_x = 12, .pad_y = 10,
            .gap = 8, .bg = A.dark ? CUI_RGB(0x22343b) : CUI_RGB(0xf0f4f4),
            .direction = CUI_DIRECTION_RTL) {
        for (int c = 0; c < cols; c++) {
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
        cui_box(ui, .width = CUI_PX(action_w)) { cell_text(ui, "عملیات", 1); }
    }
    int shown = 0;
    const int per_page = P_.density == 1 ? 16 : P_.density == 2 ? 9 : 12;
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
            row_bg = A.dark ? CUI_RGB(0x1f2f36) : CUI_RGB(0xf7faf9);
        cui_box(ui, .dir = CUI_ROW, .width = CUI_FILL,
                .height = CUI_PX(P_.density == 1 ? 40 : P_.density == 2 ? 56 : 48),
                .pad_x = 12, .gap = 8, .align = CUI_ALIGN_CENTER, .bg = row_bg,
                .border = P_.grid ? 1 : 0, .border_color = C_BORDER,
                .direction = CUI_DIRECTION_RTL) {
            for (int c = 0; c < cols; c++) {
                cui_box(ui, .width = CUI_FILL, .direction = CUI_DIRECTION_RTL) {
                    cell_text(ui, t.cells[r * t.cols + c], 0);
                }
            }
            cui_box(ui, .width = CUI_PX(action_w), .dir = CUI_ROW, .gap = 4,
                    .direction = CUI_DIRECTION_RTL) {
                if (cui_button(ui, "جزئیات", .variant = CUI_BUTTON_GHOST, .size = CUI_SIZE_SM)) {
                    int64_t id = 0;
                    if (!strcmp(route->id, "contacts")) {
                        if (hl_find_contact_by_code(A.db, t.cells[r * t.cols], &id) == HL_OK)
                            A.sel_contact_id = id;
                        go("contact");
                    } else if (!strcmp(route->id, "products")) {
                        if (hl_find_product_by_sku(A.db, t.cells[r * t.cols], &id) == HL_OK)
                            A.sel_product_id = id;
                        go("stock-ledger");
                    } else if (!strcmp(route->id, "journal")) go("journal-edit");
                    else if (hl_find_document_by_number(A.db, t.cells[r * t.cols],
                                                         &id, NULL) == HL_OK) {
                        A.sel_document_id = id;
                        go("invoice-view");
                    } else go("invoice-view");
                }
                if (is_master && cui_button(ui, "ویرایش", .variant = CUI_BUTTON_GHOST,
                                            .size = CUI_SIZE_SM)) {
                    int64_t id = 0;
                    if (!strcmp(route->id, "contacts")) {
                        hl_find_contact_by_code(A.db, t.cells[r * t.cols], &id);
                        A.sel_contact_id = id;
                        snprintf(A.form_route, sizeof A.form_route, "contact-edit");
                        for (int k = 0; k < 12; k++) A.form[k][0] = 0;
                        snprintf(A.form[0], sizeof A.form[0], "%s", t.cells[r * t.cols + 1]);
                        snprintf(A.form[1], sizeof A.form[1], "%s", t.cells[r * t.cols + 3]);
                        snprintf(A.form[2], sizeof A.form[2], "%s", t.cells[r * t.cols + 2]);
                        go("contact-edit");
                    } else {
                        hl_find_product_by_sku(A.db, t.cells[r * t.cols], &id);
                        A.sel_product_id = id;
                        snprintf(A.form_route, sizeof A.form_route, "product-edit");
                        for (int k = 0; k < 12; k++) A.form[k][0] = 0;
                        snprintf(A.form[0], sizeof A.form[0], "%s", t.cells[r * t.cols + 1]);
                        snprintf(A.form[1], sizeof A.form[1], "%s", t.cells[r * t.cols]);
                        snprintf(A.form[4], sizeof A.form[4], "%s", t.cells[r * t.cols + 2]);
                        go("product-edit");
                    }
                }
                if (is_master) {
                    int inactive = cols > 5 && !strcmp(t.cells[r * t.cols + 5], "غیرفعال");
                    if (cui_button(ui, inactive ? "فعال‌سازی" : "بایگانی",
                                   .variant = CUI_BUTTON_GHOST, .size = CUI_SIZE_SM)) {
                        int64_t id = 0; int rc;
                        if (!strcmp(route->id, "contacts")) {
                            hl_find_contact_by_code(A.db, t.cells[r * t.cols], &id);
                            rc = hl_set_contact_archived(A.db, id, !inactive);
                        } else {
                            hl_find_product_by_sku(A.db, t.cells[r * t.cols], &id);
                            rc = hl_set_product_active(A.db, id, inactive);
                        }
                        if (rc == HL_OK)
                            set_status_ok(inactive ? "رکورد فعال شد." : "رکورد بایگانی شد.");
                        else set_status_err();
                    }
                }
                if (is_doc_list) {
                    int64_t id = 0;
                    hl_find_document_by_number(A.db, t.cells[r * t.cols], &id, NULL);
                    if (cui_button(ui, "تکثیر", .variant = CUI_BUTTON_GHOST,
                                   .size = CUI_SIZE_SM)) {
                        int64_t draft = 0;
                        if (hl_duplicate_document(A.db, id, &draft) == HL_OK)
                            set_status_ok("پیش‌نویس جدید از روی سند ساخته شد (بدون پیوند پرداخت/مرجوعی).");
                        else set_status_err();
                    }
                    if (cui_button(ui, "باطل", .variant = CUI_BUTTON_GHOST,
                                   .size = CUI_SIZE_SM)) {
                        if (A.confirm_void && A.sel_document_id == id) {
                            A.confirm_void = 0;
                            if (hl_void_document(A.db, id, "ابطال از فهرست") == HL_OK)
                                set_status_ok("سند باطل و برگشت آن ثبت شد.");
                            else set_status_err();
                        } else {
                            A.confirm_void = 1; A.sel_document_id = id;
                            set_status_ok("برای تأیید ابطال، دوباره «باطل» را بزنید.");
                        }
                    }
                    if (cui_button(ui, "حذف پیش‌نویس", .variant = CUI_BUTTON_GHOST,
                                   .size = CUI_SIZE_SM)) {
                        if (A.confirm_delete && A.sel_document_id == id) {
                            A.confirm_delete = 0;
                            if (hl_delete_draft(A.db, id) == HL_OK)
                                set_status_ok("پیش‌نویس حذف شد.");
                            else set_status_err();
                        } else {
                            A.confirm_delete = 1; A.sel_document_id = id;
                            set_status_ok("فقط پیش‌نویس حذف می‌شود؛ برای تأیید دوباره بزنید.");
                        }
                    }
                }
            }
        }
        cui_separator(ui);
        cui_pop_id(ui);
    }
    if (nf == 0) text_r(ui, "ردیفی یافت نشد.", 13, C_MUTED, 0);
    if (with_toolbar) {
        cui_row(ui, .width = CUI_FILL, .align = CUI_ALIGN_CENTER,
                .direction = CUI_DIRECTION_RTL) {
            char buf[160];
            char n1[32], n2[32], n3[32], n4[32];
            hl_format_money(n1, sizeof n1, shown);
            hl_format_money(n2, sizeof n2, A.page + 1);
            hl_format_money(n3, sizeof n3, pages);
            hl_format_money(n4, sizeof n4, nf);
            snprintf(buf, sizeof buf, "نمایش %s از %s ردیف فیلترشده", n1, n4);
            text_r(ui, buf, 12, C_MUTED, 0);
            cui_spacer(ui);
            if (cui_button(ui, "قبلی", .variant = CUI_BUTTON_GHOST, .size = CUI_SIZE_SM) && A.page > 0) A.page--;
            snprintf(buf, sizeof buf, "صفحه %s از %s", n2, n3);
            text_r(ui, buf, 12, C_MUTED, 0);
            if (cui_button(ui, "بعدی", .variant = CUI_BUTTON_GHOST, .size = CUI_SIZE_SM) && A.page + 1 < pages) A.page++;
        }
    }
    free(filtered);
    hl_table_free(&t);
}

/* --- generic forms (fields from design kit app.js) --- */
typedef struct { const char *route; int n; const char *label[12]; const char *def[12]; } FormDef;
/* Labels only: field values come from the database or start empty.
 * No sample/business data is hard-coded here. */
static const FormDef FORMS[] = {
 {"contact-edit",10,{"نام و نام خانوادگی","نوع شخص","موبایل","کد ملی","نام شرکت","تلفن","مانده اولیه","نوع مانده","سقف اعتبار","آدرس"},
  {"","مشتری","","","","","","بدون مانده","",""}},
 {"product-edit",10,{"نام کالا","کد کالا","بارکد","نوع","واحد","دسته","قیمت خرید","قیمت فروش","حداقل موجودی","مالیات درصد"},
  {"","","","کالا","","","","","",""}},
 {"payment-edit",8,{"نوع سند","شخص","مبلغ","حساب","تاریخ","فاکتور مرتبط","شماره پیگیری","روش"},
  {"دریافت","","","","","","",""}},
 {"cash-transfer",4,{"مبدأ","مقصد","مبلغ","تاریخ"},{"","","",""}},
 {"expense-edit",6,{"نوع","دسته","مبلغ","حساب","تاریخ","طرف حساب"},
  {"هزینه","","","","",""}},
 {"cheque-edit",7,{"نوع","شخص","شماره چک","بانک","مبلغ","سررسید","وضعیت"},
  {"دریافتی","","","","","","در جریان"}},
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
}
static void today_iso(char *buf, size_t cap) {
    time_t t = time(NULL);
    struct tm tmv;
    localtime_r(&t, &tmv);
    strftime(buf, cap, "%Y-%m-%d", &tmv);
}
static int64_t first_or(const char *table) {
    int64_t id = 0;
    hl_first_id(A.db, table, &id);
    return id;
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
        {"discount exceeds subtotal", "تخفیف از جمع اقلام بیشتر است."},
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
    };
    const char *err = hl_last_error(A.db);
    const char *fa = "عملیات انجام نشد. داده‌ها را بررسی و دوباره تلاش کنید.";
    for (size_t i = 0; i < sizeof MAP / sizeof MAP[0]; i++)
        if (err && !strcmp(err, MAP[i].en)) { fa = MAP[i].fa; break; }
    snprintf(A.status, sizeof A.status, "خطا: %s", fa);
}

/* --- invoice PDF export (core service; Cairo/Pango + Vazirmatn) --- */
static int have_file_dialog(void) {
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
    cui_row(ui, .width = CUI_FILL, .gap = 12, .align = CUI_ALIGN_CENTER,
            .direction = CUI_DIRECTION_RTL) {
        text_r(ui, "اندازه صفحه", 12, C_MUTED, 0);
        static const char *sizes[] = {"A4", "A5", "حرارتی ۸۰"};
        cui_segmented(ui, "pdf-page-size", sizes, 3, &A.pdf_page);
        cui_spacer(ui);
        if (cui_button(ui, "خروجی PDF", .variant = CUI_BUTTON_PRIMARY,
                       .icon = CUI_ICON_DOWNLOAD))
            export_invoice_pdf_ui();
    }
}
static void form_save(const char *route) {
    char today[32]; today_iso(today, sizeof today);
    int64_t id = 0, doc = 0;
    hl_money amount = 0;
    int rc = HL_OK;
    if (!strcmp(route, "contact-edit")) {
        const char *kind = strstr(A.form[1], "تأمین") ? "supplier" :
                           strstr(A.form[1], "هر") ? "both" : "customer";
        hl_money credit = 0; hl_parse_money(A.form[8], &credit);
        if (A.sel_contact_id > 0) {
            rc = hl_update_contact(A.db, A.sel_contact_id, A.form[0], kind,
                                   A.form[2], credit);
            A.sel_contact_id = 0;
        } else
            rc = hl_create_contact(A.db, NULL, A.form[0], kind, A.form[2], credit, &id);
        if (!rc) { set_status_ok("شخص ذخیره شد."); go("contacts"); }
    } else if (!strcmp(route, "product-edit")) {
        hl_money buy = 0, sell = 0, low = 0;
        hl_parse_money(A.form[6], &buy); hl_parse_money(A.form[7], &sell);
        hl_parse_money(A.form[8], &low);
        if (A.sel_product_id > 0) {
            rc = hl_update_product(A.db, A.sel_product_id, A.form[0], A.form[4],
                                   buy, sell, low * 1000);
            A.sel_product_id = 0;
        } else
            rc = hl_create_product(A.db, A.form[1], A.form[0], A.form[4],
                                   strstr(A.form[3], "خدمت") != NULL, buy, sell, low * 1000, &id);
        if (!rc) { set_status_ok("کالا ذخیره شد."); go("products"); }
    } else if (!strcmp(route, "payment-edit")) {
        hl_parse_money(A.form[2], &amount);
        rc = hl_post_payment(A.db, strstr(A.form[0], "دریافت") != NULL,
                             A.pick_contact_id ? A.pick_contact_id : first_or("contacts"),
                             A.pick_cash_id ? A.pick_cash_id : first_or("cash_accounts"),
                             amount, strlen(A.form[4]) == 10 ? A.form[4] : today,
                             0, NULL, &doc);
        if (!rc) { set_status_ok("سند دریافت/پرداخت ثبت شد."); go("payments"); }
    } else if (!strcmp(route, "cash-transfer")) {
        hl_parse_money(A.form[2], &amount);
        int64_t cash = A.pick_cash_id ? A.pick_cash_id : first_or("cash_accounts");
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
                             A.pick_cash_id ? A.pick_cash_id : first_or("cash_accounts"),
                             amount, strlen(A.form[4]) == 10 ? A.form[4] : today,
                             A.pick_contact_id, &doc);
        if (!rc) { set_status_ok("سند هزینه/درآمد ثبت شد."); go("expenses"); }
    } else if (!strcmp(route, "cheque-edit")) {
        hl_parse_money(A.form[4], &amount);
        rc = hl_create_cheque(A.db, strstr(A.form[0], "دریافتی") != NULL,
                              A.pick_contact_id ? A.pick_contact_id : first_or("contacts"),
                              A.form[2], A.form[3], amount,
                              strlen(A.form[5]) == 10 ? A.form[5] : today, &id);
        if (!rc) { set_status_ok("چک ذخیره شد."); go("cheques"); }
    } else if (!strcmp(route, "fiscal")) {
        if (strstr(A.form[3], "بسته"))
            rc = hl_close_fiscal_period(A.db, A.form[0], today, today);
        else {
            hl_set_setting(A.db, "fiscal_year", A.form[0]);
            rc = HL_OK;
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
        hl_set_setting(A.db, "business_name", A.form[0]);
        hl_set_setting(A.db, "currency", A.form[1]);
        hl_set_setting(A.db, "language", A.form[2]);
        set_status_ok("تنظیمات ذخیره شد.");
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
            rc = hl_stock_adjust(A.db, A.pick_product_id ? A.pick_product_id : first_or("products"),
                                 A.pick_warehouse_id ? A.pick_warehouse_id : first_or("warehouses"),
                                 qty * 1000, cost, today, A.form[4], &doc);
        } else {
            hl_qty cur; hl_money val;
            int64_t pid = A.pick_product_id ? A.pick_product_id : first_or("products");
            int64_t wid = A.pick_warehouse_id ? A.pick_warehouse_id : first_or("warehouses");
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
        int64_t wh1 = A.pick_warehouse_id ? A.pick_warehouse_id : first_or("warehouses");
        int64_t wh2 = A.pick_warehouse2_id;
        if (!wh2) {
            hl_named whs[16]; int nw = 0;
            hl_list_warehouses(A.db, whs, 16, &nw);
            for (int i = 0; i < nw; i++)
                if (whs[i].id != wh1) { wh2 = whs[i].id; break; }
        }
        rc = wh2 && wh2 != wh1
                 ? hl_stock_transfer(A.db,
                       A.pick_product_id ? A.pick_product_id : first_or("products"),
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
    } else {
        set_status_ok("ذخیره شد.");
    }
    if (rc) set_status_err();
}

/* --- searchable pickers (contact/product/warehouse/cash) --- */
static void picker_apply(int64_t id, const char *name) {
    int kind = A.picker_kind, target = A.picker_target;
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
             * quantity; no duplicate row is created. */
            if (hl_editor_line_add(A.lines, &A.line_count, 8, id, k, 1,
                                   price) < 0)
                set_status_ok("حداکثر ۸ ردیف قابل ثبت است.");
        } else {
            int i = target - 100;
            if (i >= 0 && i < A.line_count)
                hl_editor_line_set_product(A.lines, &A.line_count, i, id, k,
                                           price);
        }
    } else if (target >= 0 && target < 12) { /* generic form field */
        snprintf(A.form[target], sizeof A.form[target], "%s", name);
        const char *route = ROUTES[A.route].id;
        if (kind == 1) A.pick_contact_id = id;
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
                        A.picker_kind == 3 ? "انتخاب انبار" : "انتخاب حساب نقدی";
    cui_dialog(ui, title, &open, .width = 520) {
        rtl_input(ui, "picker-search", A.picker_search, sizeof A.picker_search,
                  "جست‌وجو…", CUI_FILL, 40, 1, 0, 1);
        char q[160]; hl_normalize_fa(A.picker_search, q, sizeof q);
        cui_scroll(ui, .id = "picker-list", .width = CUI_FILL, .height = CUI_PX(320), .gap = 4) {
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
                else hl_list_cash_accounts(A.db, items, 64, &n);
                for (int i = 0; i < n; i++) {
                    char norm[320], joined[340];
                    snprintf(joined, sizeof joined, "%s %s", items[i].name, items[i].sub);
                    hl_normalize_fa(joined, norm, sizeof norm);
                    if (q[0] && !strstr(norm, q)) continue;
                    char bal[64], label[380];
                    hl_format_money(bal, sizeof bal, items[i].balance);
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
    if (!strcmp(route, "payment-edit")) return field == 1 ? 1 : field == 3 ? 4 : 0;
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
    cui_row(ui, .width = CUI_FILL, .gap = 16, .direction = CUI_DIRECTION_RTL) {
        card_begin(ui, "form-main");
        text_r(ui, "اطلاعات اصلی", 15, C_TEXT, 1);
        cui_box(ui, .dir = CUI_GRID, .columns = 2, .width = CUI_FILL, .gap = 14,
                .direction = CUI_DIRECTION_RTL) {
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
        if (!strcmp(route->id, "settings") &&
            cui_button(ui, "ظاهر برنامه (تم، رنگ، فونت…)", .variant = CUI_BUTTON_OUTLINE))
            go("appearance");
        card_end(ui);
        cui_box(ui, .dir = CUI_COLUMN, .width = CUI_PX(320), .pad = 20, .gap = 12,
                .bg = C_SURFACE, .border = 1, .border_color = C_BORDER, .radius = 12,
                .direction = CUI_DIRECTION_RTL) {
            text_r(ui, "راهنما", 15, C_TEXT, 1);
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
static void first_cell(const char *route, int col, char *out, size_t cap) {
    out[0] = 0;
    hl_table t;
    if (hl_route_table(A.db, route, &t) == HL_OK) {
        if (t.rows > 0 && col < t.cols)
            snprintf(out, cap, "%s", t.cells[col]);
        hl_table_free(&t);
    }
}
static void invoice_init(const char *route) {
    static char last[48] = "";
    if (!strcmp(last, route)) return;
    snprintf(last, sizeof last, "%s", route);
    /* Defaults come from the database (first contact/warehouse/cash account
     * and product prices), never from hard-coded sample data. */
    first_cell("contacts", 1, A.inv_contact, sizeof A.inv_contact);
    first_cell("warehouses", 1, A.inv_warehouse, sizeof A.inv_warehouse);
    first_cell("cash", 0, A.inv_cash, sizeof A.inv_cash);
    A.pick_contact_id = first_or("contacts");
    A.pick_warehouse_id = first_or("warehouses");
    A.pick_cash_id = first_or("cash_accounts");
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
    A.inv_reason[0] = 0;
    snprintf(A.inv_method, sizeof A.inv_method, "نسیه");
    A.inv_due[0] = 0;
    snprintf(A.inv_paid, sizeof A.inv_paid, "0");
    snprintf(A.discount, sizeof A.discount, "0");
    snprintf(A.tax_pct, sizeof A.tax_pct, "0");
    hl_product_info prods[16]; int nprods = 0;
    hl_list_products(A.db, prods, 16, &nprods);
    A.line_count = 0;
    if (A.demo_merge && nprods) {
        /* Screenshot hook: add the first product twice; must show one
         * merged row with quantity 2. */
        char price[32];
        snprintf(price, sizeof price, "%lld", (long long)prods[0].sale_price);
        hl_editor_line_add(A.lines, &A.line_count, 8, prods[0].id, 0, 1, price);
        hl_editor_line_add(A.lines, &A.line_count, 8, prods[0].id, 0, 1, price);
        return;
    }
    int initial = nprods < 3 ? nprods : 3;
    for (int i = 0; i < initial; i++) {
        char price[32];
        snprintf(price, sizeof price, "%lld", (long long)prods[i].sale_price);
        hl_editor_line_add(A.lines, &A.line_count, 8, prods[i].id, i, 1, price);
    }
    if (A.line_count == 0) {
        A.line_count = 1;
        memset(&A.lines[0], 0, sizeof A.lines[0]);
        snprintf(A.lines[0].qty, sizeof A.lines[0].qty, "1");
        snprintf(A.lines[0].price, sizeof A.lines[0].price, "0");
    }
}
static hl_money invoice_subtotal(hl_product_info *prods, int nprods) {
    (void)prods; (void)nprods;
    hl_money sub = 0;
    for (int i = 0; i < A.line_count; i++) {
        hl_money q = 0, p = 0, lt = 0;
        hl_parse_money(A.lines[i].qty, &q);
        hl_parse_money(A.lines[i].price, &p);
        hl_mul_qty_price(q * 1000, p, &lt);
        sub += lt;
    }
    return sub;
}
static void invoice_post(const HlRoute *route, int draft) {
    hl_product_info prods[16]; int nprods = 0;
    hl_list_products(A.db, prods, 16, &nprods);
    if (!nprods) { set_status_ok("ابتدا کالا تعریف کنید."); return; }
    hl_line lines[8];
    for (int i = 0; i < A.line_count; i++) {
        hl_money q = 0, p = 0;
        hl_parse_money(A.lines[i].qty, &q);
        hl_parse_money(A.lines[i].price, &p);
        int idx = A.lines[i].product_index % nprods;
        lines[i].product_id = A.lines[i].product_id ? A.lines[i].product_id
                                                    : prods[idx].id;
        lines[i].qty_milli = q * 1000;
        lines[i].unit_price = p;
    }
    int kind = !strcmp(route->id, "purchase-edit") ? HL_DOC_PURCHASE :
               !strcmp(route->id, "return-edit") ? HL_DOC_RETURN_SALE :
               !strcmp(route->id, "quotation") ? HL_DOC_QUOTATION : HL_DOC_SALE;
    char today[32]; today_iso(today, sizeof today);
    hl_money discount = 0, tax_pct = 0, paid = 0;
    hl_parse_money(A.discount, &discount);
    hl_parse_money(A.tax_pct, &tax_pct);
    hl_parse_money(A.inv_paid, &paid);
    if (strstr(A.inv_method, "نسیه")) paid = 0;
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
        .contact_id = A.pick_contact_id ? A.pick_contact_id : first_or("contacts"),
        .warehouse_id = A.pick_warehouse_id ? A.pick_warehouse_id : first_or("warehouses"),
        .date = strlen(A.inv_date) == 10 ? A.inv_date : today,
        .due_date = strlen(A.inv_due) == 10 ? A.inv_due : NULL,
        .discount = discount, .tax_bps = (int)(tax_pct * 100),
        .paid_amount = draft ? 0 : paid,
        .cash_account_id = A.pick_cash_id ? A.pick_cash_id : first_or("cash_accounts"),
        .original_document_id = original, .note = A.inv_note,
        .lines = lines, .line_count = A.line_count};
    int64_t doc = 0;
    int rc = draft ? hl_create_draft(A.db, &inv, &doc) : hl_post_invoice(A.db, &inv, &doc);
    if (rc == HL_OK || rc == HL_OK_DUPLICATE) {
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
    cui_box(ui, .dir = CUI_GRID, .columns = 2, .width = CUI_FILL, .gap = 14,
            .direction = CUI_DIRECTION_RTL) {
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
        text_r(ui, "اقلام سند", 15, C_TEXT, 1);
        cui_spacer(ui);
        if (cui_button(ui, "افزودن ردیف", .variant = CUI_BUTTON_OUTLINE, .icon = CUI_ICON_PLUS)) {
            if (!nprods) set_status_ok("ابتدا کالا تعریف کنید.");
            else {
                /* Pick the product to add; if it is already in the lines
                 * its quantity increases instead of a duplicate row. */
                A.picker_kind = 2; A.picker_target = -2; A.picker_search[0] = 0;
            }
        }
    }
    cui_box(ui, .dir = CUI_ROW, .width = CUI_FILL, .pad_x = 12, .pad_y = 10, .gap = 8,
            .bg = A.dark ? CUI_RGB(0x22343b) : CUI_RGB(0xf0f4f4),
            .direction = CUI_DIRECTION_RTL) {
        const char *heads[5] = {"کالا", "موجودی / قابل برگشت", "تعداد", "قیمت واحد (تومان)", "جمع"};
        for (int c = 0; c < 5; c++)
            cui_box(ui, .width = CUI_FILL, .direction = CUI_DIRECTION_RTL) { cell_text(ui, heads[c], 1); }
    }
    for (int i = 0; i < A.line_count; i++) {
        int idx = nprods ? A.lines[i].product_index % nprods : 0;
        /* Per-line scope: product-name and حذف ردیف labels repeat per row. */
        cui_push_id_int(ui, i);
        cui_box(ui, .dir = CUI_ROW, .width = CUI_FILL, .height = CUI_PX(56),
                .pad_x = 12, .gap = 8, .align = CUI_ALIGN_CENTER,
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
            cui_box(ui, .width = CUI_FILL, .direction = CUI_DIRECTION_RTL) {
                hl_money q = 0, p = 0, lt = 0;
                hl_parse_money(A.lines[i].qty, &q);
                hl_parse_money(A.lines[i].price, &p);
                hl_mul_qty_price(q * 1000, p, &lt);
                char buf[128]; hl_format_money(buf, sizeof buf, lt);
                cell_text(ui, buf, 0);
            }
        }
        cui_separator(ui);
        cui_pop_id(ui);
    }
    card_end(ui);
    hl_money sub = invoice_subtotal(prods, nprods);
    hl_money discount = 0, tax_pct = 0;
    hl_parse_money(A.discount, &discount);
    hl_parse_money(A.tax_pct, &tax_pct);
    hl_money net = sub - discount;
    hl_money tax = net * tax_pct / 100;
    cui_row(ui, .width = CUI_FILL, .gap = 16, .direction = CUI_DIRECTION_RTL) {
        cui_box(ui, .dir = CUI_COLUMN, .width = CUI_GROW(2), .pad = 20, .gap = 12,
                .bg = C_SURFACE, .border = 1, .border_color = C_BORDER, .radius = 12,
                .direction = CUI_DIRECTION_RTL) {
            text_r(ui, "تسویه و توضیحات", 15, C_TEXT, 1);
            cui_box(ui, .dir = CUI_GRID, .columns = 2, .width = CUI_FILL, .gap = 14,
                    .direction = CUI_DIRECTION_RTL) {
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
            cui_column(ui, .gap = 5, .direction = CUI_DIRECTION_RTL) {
                text_r(ui, "توضیحات", 12, C_MUTED, 0);
                rtl_input(ui, "inv-note", A.inv_note, sizeof A.inv_note,
                          "", CUI_FILL, 64, 1, 0, 0);
            }
        }
        cui_box(ui, .dir = CUI_COLUMN, .width = CUI_GROW(1), .pad = 20, .gap = 12,
                .bg = C_SURFACE, .border = 1, .border_color = C_BORDER, .radius = 12,
                .direction = CUI_DIRECTION_RTL) {
            text_r(ui, "خلاصه مبلغ", 15, C_TEXT, 1);
            char buf[128];
            cui_row(ui, .width = CUI_FILL, .direction = CUI_DIRECTION_RTL) {
                text_r(ui, "جمع اقلام", 13, C_TEXT, 0); cui_spacer(ui);
                hl_format_money(buf, sizeof buf, sub); text_r(ui, buf, 13, C_TEXT, 1);
            }
            cui_separator(ui);
            cui_row(ui, .width = CUI_FILL, .align = CUI_ALIGN_CENTER, .direction = CUI_DIRECTION_RTL) {
                text_r(ui, "تخفیف", 13, C_TEXT, 0); cui_spacer(ui);
                rtl_input(ui, "inv-discount", A.discount, sizeof A.discount, "", CUI_PX(130), 40, 0, 0, 0);
            }
            cui_separator(ui);
            cui_row(ui, .width = CUI_FILL, .align = CUI_ALIGN_CENTER, .direction = CUI_DIRECTION_RTL) {
                text_r(ui, "مالیات درصد", 13, C_TEXT, 0); cui_spacer(ui);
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
static void render_grid(cui_ctx *ui, hl_table *t, const char *const *heads, int nheads) {
    cui_box(ui, .dir = CUI_ROW, .width = CUI_FILL, .pad_x = 12, .pad_y = 10,
            .gap = 8, .bg = A.dark ? CUI_RGB(0x22343b) : CUI_RGB(0xf0f4f4),
            .direction = CUI_DIRECTION_RTL) {
        for (int c = 0; c < nheads; c++)
            cui_box(ui, .width = CUI_FILL, .direction = CUI_DIRECTION_RTL) {
                cell_text(ui, heads[c], 1);
            }
    }
    for (int r = 0; r < t->rows; r++) {
        cui_box(ui, .dir = CUI_ROW, .width = CUI_FILL, .height = CUI_PX(44),
                .pad_x = 12, .gap = 8, .align = CUI_ALIGN_CENTER,
                .bg = P_.zebra && r % 2 ? (A.dark ? CUI_RGB(0x1f2f36) : CUI_RGB(0xf7faf9))
                                        : C_SURFACE,
                .direction = CUI_DIRECTION_RTL) {
            for (int c = 0; c < t->cols && c < nheads; c++)
                cui_box(ui, .width = CUI_FILL, .direction = CUI_DIRECTION_RTL) {
                    cell_text(ui, t->cells[r * t->cols + c], 0);
                }
        }
        cui_separator(ui);
    }
    if (!t->rows) text_r(ui, "ردیفی یافت نشد.", 13, C_MUTED, 0);
}
static void contact_view(cui_ctx *ui) {
    int64_t cid = A.sel_contact_id ? A.sel_contact_id : first_or("contacts");
    hl_named cs[64]; int nc = 0;
    hl_list_contacts(A.db, cs, 64, &nc);
    const char *name = "—";
    hl_money bal = 0;
    for (int i = 0; i < nc; i++)
        if (cs[i].id == cid) { name = cs[i].name; bal = cs[i].balance; }
    card_begin(ui, "contact-card");
    char line[300], bal_s[64];
    hl_format_money(bal_s, sizeof bal_s, bal);
    snprintf(line, sizeof line, "%s — مانده حساب: %s تومان", name, bal_s);
    text_r(ui, line, 16, C_TEXT, 1);
    cui_row(ui, .width = CUI_FILL, .gap = 10, .direction = CUI_DIRECTION_RTL) {
        if (cui_button(ui, "فاکتور فروش", .variant = CUI_BUTTON_OUTLINE)) {
            A.sel_contact_id = cid; go("sale-edit");
        }
        if (cui_button(ui, "فاکتور خرید", .variant = CUI_BUTTON_OUTLINE)) {
            A.sel_contact_id = cid; go("purchase-edit");
        }
        if (cui_button(ui, "دریافت / پرداخت", .variant = CUI_BUTTON_OUTLINE)) {
            A.sel_contact_id = cid; A.pick_contact_id = cid;
            A.form_route[0] = 0;
            go("payment-edit");
        }
        if (cui_button(ui, "بازگشت به اشخاص", .variant = CUI_BUTTON_GHOST))
            go("contacts");
    }
    hl_table t;
    if (hl_contact_ledger_table(A.db, cid, &t) == HL_OK) {
        static const char *heads[6] = {"تاریخ","سند","شرح","بدهکار","بستانکار","مانده"};
        render_grid(ui, &t, heads, 6);
        hl_table_free(&t);
    }
    card_end(ui);
}
static void detail_view(cui_ctx *ui) {
    int64_t doc_id = A.sel_document_id;
    if (!doc_id) hl_latest_invoice_id(A.db, &doc_id);
    hl_document_info info;
    card_begin(ui, "detail");
    if (!doc_id || hl_document_info_get(A.db, doc_id, &info) != HL_OK) {
        text_r(ui, "سندی انتخاب نشده است.", 14, C_MUTED, 0);
        card_end(ui);
        return;
    }
    A.sel_document_id = doc_id;
    char line[420], total[64], paid[64], rem[64], date_fa[64];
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
    if (info.note[0]) text_r(ui, info.note, 13, C_MUTED, 0);
    cui_row(ui, .width = CUI_FILL, .gap = 10, .direction = CUI_DIRECTION_RTL) {
        if (cui_button(ui, "تکثیر به پیش‌نویس", .variant = CUI_BUTTON_OUTLINE)) {
            int64_t draft = 0;
            if (hl_duplicate_document(A.db, doc_id, &draft) == HL_OK)
                set_status_ok("پیش‌نویس جدید ساخته شد.");
            else set_status_err();
        }
        if (cui_button(ui, "ثبت مرجوعی", .variant = CUI_BUTTON_OUTLINE)) {
            A.sel_contact_id = info.contact_id;
            go("return-edit");
        }
        if (cui_button(ui, "دریافت / پرداخت", .variant = CUI_BUTTON_OUTLINE)) {
            A.sel_contact_id = info.contact_id;
            A.pick_contact_id = info.contact_id;
            A.form_route[0] = 0;
            go("payment-edit");
        }
        if (cui_button(ui, "باطل کردن", .variant = CUI_BUTTON_OUTLINE)) {
            if (A.confirm_void && A.sel_document_id == doc_id) {
                A.confirm_void = 0;
                if (hl_void_document(A.db, doc_id, "ابطال از جزئیات سند") == HL_OK)
                    set_status_ok("سند باطل و برگشت آن ثبت شد.");
                else set_status_err();
            } else {
                A.confirm_void = 1;
                set_status_ok("برای تأیید ابطال، دوباره «باطل کردن» را بزنید.");
            }
        }
        if (cui_button(ui, "حذف پیش‌نویس", .variant = CUI_BUTTON_GHOST)) {
            if (A.confirm_delete && A.sel_document_id == doc_id) {
                A.confirm_delete = 0;
                if (hl_delete_draft(A.db, doc_id) == HL_OK) {
                    set_status_ok("پیش‌نویس حذف شد.");
                    A.sel_document_id = 0;
                    go("sales");
                } else set_status_err();
            } else {
                A.confirm_delete = 1;
                set_status_ok("فقط پیش‌نویس حذف می‌شود؛ برای تأیید دوباره بزنید.");
            }
        }
    }
    pdf_controls(ui);
    text_r(ui, "اقلام سند", 15, C_TEXT, 1);
    hl_table t;
    if (hl_document_lines_table(A.db, doc_id, &t) == HL_OK) {
        static const char *heads[4] = {"کالا","تعداد","قیمت واحد","جمع"};
        render_grid(ui, &t, heads, 4);
        hl_table_free(&t);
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
    cui_row(ui, .width = CUI_FILL, .gap = 12, .align = CUI_ALIGN_CENTER,
            .direction = CUI_DIRECTION_RTL) {
        text_r(ui, "تم", 13, C_TEXT, 1);
        cui_segmented(ui, "ap-theme", themes, 3, &A.prefs_draft.theme_mode);
        cui_spacer(ui);
        static const char *accents[6] = {"فیروزه‌ای", "آبی", "بنفش",
                                         "صورتی", "نارنجی", "سبز تیره"};
        text_r(ui, "رنگ تأکیدی", 13, C_TEXT, 1);
        cui_segmented(ui, "ap-accent", accents, 6, &A.prefs_draft.accent);
    }
    cui_row(ui, .width = CUI_FILL, .gap = 12, .align = CUI_ALIGN_CENTER,
            .direction = CUI_DIRECTION_RTL) {
        text_r(ui, "رنگ سفارشی #RRGGBB (خالی = پیش‌فرض)", 12, C_MUTED, 0);
        rtl_input(ui, "ap-hex", A.accent_hex_input, sizeof A.accent_hex_input,
                  "#087f70", CUI_PX(160), 40, 0, 0, 0);
        cui_spacer(ui);
        static const char *densities[3] = {"معمولی", "فشرده", "راحت"};
        text_r(ui, "تراکم", 13, C_TEXT, 1);
        cui_segmented(ui, "ap-density", densities, 3, &A.prefs_draft.density);
    }
    struct { const char *label; int *v; float lo, hi; } sliders[] = {
        {"اندازه فونت", &A.prefs_draft.font_size, 11, 20},
        {"فونت جدول", &A.prefs_draft.table_font_size, 11, 18},
        {"اندازه آیکن", &A.prefs_draft.icon_size, 14, 28},
        {"مقیاس رابط ٪", &A.prefs_draft.scale, 80, 140},
        {"شعاع گوشه‌ها", &A.prefs_draft.radius, 0, 16},
        {"عرض نوار کناری", &A.prefs_draft.sidebar_width, 180, 320},
        {"حرکت ٪ (۰ = کاهش‌یافته)", &A.prefs_draft.motion, 0, 150},
    };
    cui_box(ui, .dir = CUI_GRID, .columns = 2, .width = CUI_FILL, .gap = 14,
            .direction = CUI_DIRECTION_RTL) {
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
    cui_row(ui, .width = CUI_FILL, .gap = 20, .direction = CUI_DIRECTION_RTL) {
        if (cui_switch(ui, "ردیف‌های راه‌راه", &zebra)) A.prefs_draft.zebra = zebra;
        if (cui_switch(ui, "خطوط جدول", &grid)) A.prefs_draft.grid = grid;
        if (cui_switch(ui, "کنتراست بالا", &contrast)) A.prefs_draft.contrast = contrast;
        if (cui_switch(ui, "نوار کناری جمع‌شده", &collapsed))
            A.prefs_draft.sidebar_collapsed = collapsed;
    }
    cui_row(ui, .width = CUI_FILL, .gap = 12, .align = CUI_ALIGN_CENTER,
            .direction = CUI_DIRECTION_RTL) {
        static const char *digits[2] = {"اعداد فارسی", "اعداد لاتین"};
        text_r(ui, "نمایش اعداد", 13, C_TEXT, 1);
        cui_segmented(ui, "ap-digits", digits, 2, &A.prefs_draft.digits);
        cui_spacer(ui);
        static const char *langs[2] = {"فارسی (راست‌چین)", "English (نام برند/جهت)"};
        text_r(ui, "زبان", 13, C_TEXT, 1);
        cui_segmented(ui, "ap-lang", langs, 2, &A.prefs_draft.language);
    }
    if (A.prefs_draft.digits == 1)
        text_r(ui, "توجه: قالب اعداد هسته فارسی است؛ گزینه لاتین در این نسخه فقط ذخیره می‌شود.",
               11, C_WARN, 0);
    /* Live preview sample */
    cui_box(ui, .dir = CUI_COLUMN, .width = CUI_FILL, .pad = 16, .gap = 8,
            .bg = C_SOFT, .radius = P_.radius, .direction = CUI_DIRECTION_RTL) {
        text_r(ui, "پیش‌نمایش: هلیوم — مدیریت کسب‌وکار", P_.font_size + 2, C_TEXT, 1);
        text_r(ui, "متن نمونه با فونت وزیرمتن و حروف چسبیده فارسی.", P_.font_size, C_MUTED, 0);
        if (cui_button(ui, "دکمه نمونه", .variant = CUI_BUTTON_PRIMARY)) {}
    }
    cui_row(ui, .width = CUI_FILL, .gap = 10, .direction = CUI_DIRECTION_RTL) {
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
            prefs_defaults();
            A.prefs_draft.theme_mode = keep_mode;
            A.accent_hex_input[0] = 0;
            set_status_ok("پیش‌نویس ظاهر بازنشانی شد؛ برای ذخیره «اعمال» را بزنید.");
        }
    }
    cui_separator(ui);
    cui_row(ui, .width = CUI_FILL, .gap = 10, .align = CUI_ALIGN_CENTER,
            .direction = CUI_DIRECTION_RTL) {
        text_r(ui, "فایل تم (JSON)", 12, C_MUTED, 0);
        rtl_input(ui, "ap-theme-path", A.theme_path, sizeof A.theme_path,
                  "helium-theme.json", CUI_PX(280), 40, 0, 0, 0);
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
    cui_box(ui, .dir = CUI_GRID, .columns = 3, .width = CUI_FILL, .gap = 16,
            .direction = CUI_DIRECTION_RTL) {
        for (int i = 0; ids[i]; i++) {
            const HlRoute *r = route_by_id(ids[i]);
            cui_box(ui, .dir = CUI_COLUMN, .pad = 20, .gap = 10, .bg = C_SURFACE,
                    .border = 1, .border_color = C_BORDER, .radius = 12,
                    .direction = CUI_DIRECTION_RTL) {
                cui_icon(ui, CUI_ICON_CHART_BAR, 22, C_ACCENT);
                text_r(ui, r->title, 15, C_TEXT, 1);
                text_r(ui, "از دفتر ثبت‌شده", 12, C_MUTED, 0);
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
    char biz[128] = "";
    hl_get_setting(A.db, "business_name", biz, sizeof biz);
    text_r(ui, biz[0] ? biz : "کسب‌وکار", 20, C_TEXT, 1);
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
    cui_separator(ui);
    hl_table lt;
    if (doc_id && hl_document_lines_table(A.db, doc_id, &lt) == HL_OK) {
        static const char *heads[4] = {"کالا","تعداد","قیمت واحد","جمع"};
        render_grid(ui, &lt, heads, 4);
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
    if (!strcmp(id, "cash")) return "cash-transfer";
    if (!strcmp(id, "expenses")) return "expense-edit";
    if (!strcmp(id, "cheques")) return "cheque-edit";
    if (!strcmp(id, "journal")) return "journal-edit";
    if (!strcmp(id, "invoice-view")) return "sale-edit";
    if (!strcmp(id, "warehouses")) return "stock-transfer";
    if (!strcmp(id, "accounts")) return "journal-edit";
    if (!strcmp(id, "users")) return "login";
    return NULL;
}
static void page_action(const HlRoute *route) {
    if (!strcmp(route->id, "appearance")) return; /* handled in appearance view */
    if (A.locked && strcmp(route->id, "login")) { go("login"); return; }
    {
        char owner[128] = "", role[32] = "";
        current_username(owner, sizeof owner);
        if (owner[0]) hl_user_role(A.db, owner, role, sizeof role);
        if (!strcmp(role, "viewer") &&
            (!strcmp(route->kind, "invoice") || !strcmp(route->kind, "form") ||
             !strcmp(route->kind, "stock") || !strcmp(route->kind, "journal"))) {
            set_status_ok("نقش مشاهده‌گر اجازه ثبت ندارد.");
            return;
        }
    }
    if (!strcmp(route->kind, "invoice")) { invoice_post(route, 0); return; }
    if (!strcmp(route->kind, "form") || !strcmp(route->kind, "stock") ||
        !strcmp(route->kind, "journal") || !strcmp(route->kind, "settings")) {
        form_save(route->id);
        return;
    }
    if (!strcmp(route->id, "backup")) {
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
    if (!strcmp(route->kind, "report") || !strcmp(route->kind, "reports")) {
        char path[256];
        snprintf(path, sizeof path, "helium-%s.csv", route->id);
        if (hl_export_route_csv(A.db, route->id, path) == HL_OK) {
            char msg[240];
            snprintf(msg, sizeof msg, "خروجی گزارش ذخیره شد: %.180s", path);
            set_status_ok(msg);
        } else go("reports");
        return;
    }
    const char *next = next_route(route->id);
    if (next) go(next);
}
static void frame(cui_ctx *ui) {
    A.nfields = 0;
    cui_set_input_hook(ui, input_hook, NULL);
    load_fonts(ui);
    prefs_load();
    if (P_.theme_mode == 2) A.dark = cui_get_theme_mode(ui) == CUI_THEME_DARK;
    apply_theme(ui);
    if (A.locked && strcmp(ROUTES[A.route].id, "login")) go("login");
    const HlRoute *route = &ROUTES[A.route];
    /* Keyboard shortcuts (spec defaults). */
    if (cui_shortcut(ui, CUI_MOD_CTRL, CUI_KEY_K)) {
        snprintf(A.focus_id, sizeof A.focus_id, "global-search");
        A.cursor = strlen(A.search); A.anchor = -1; A.search_open = 1;
    }
    if (cui_shortcut(ui, CUI_MOD_CTRL, CUI_KEY_N)) {
        const char *next = next_route(route->id);
        go(next ? next : "sale-edit");
        route = &ROUTES[A.route];
    }
    if (cui_shortcut(ui, CUI_MOD_CTRL, CUI_KEY_S)) {
        if (!strcmp(route->kind, "invoice")) invoice_post(route, 1);
        else if (!strcmp(route->kind, "form") || !strcmp(route->kind, "stock") ||
                 !strcmp(route->kind, "journal") || !strcmp(route->kind, "settings"))
            form_save(route->id);
        else if (!strcmp(route->id, "appearance")) appearance_apply(ui);
    }
    if (cui_shortcut(ui, CUI_MOD_CTRL, CUI_KEY_P)) {
        if (!strcmp(route->id, "invoice-view") || !strcmp(route->id, "print"))
            export_invoice_pdf_ui();
        else go("print");
        route = &ROUTES[A.route];
    }
    if (cui_key_pressed(ui, CUI_KEY_ESCAPE)) {
        A.search_open = 0; A.show_notifications = 0;
        A.show_user_menu = 0; A.picker_kind = 0;
    }
    cui_box(ui, .dir = CUI_ROW, .width = CUI_FILL, .height = CUI_FILL,
            .bg = C_CANVAS) {
        cui_column(ui, .width = CUI_FILL, .height = CUI_FILL, .gap = 0) {
            header(ui);
            cui_scroll(ui, .id = "content", .width = CUI_FILL, .height = CUI_FILL) {
                cui_column(ui, .width = CUI_FILL, .pad = 32, .gap = 16,
                           .direction = CUI_DIRECTION_RTL) {
                    /* title row: title right, actions left (RTL row) */
                    cui_row(ui, .width = CUI_FILL, .align = CUI_ALIGN_CENTER,
                            .direction = CUI_DIRECTION_RTL) {
                        cui_column(ui, .gap = 2, .direction = CUI_DIRECTION_RTL) {
                            cui_text(ui, route->title, .size = 26, .color = C_TEXT,
                                     .font = CUI_FONT_DISPLAY, .align = CUI_TEXT_RIGHT,
                                     .nowrap = true, .direction = CUI_DIRECTION_RTL);
                            text_r(ui, route->sub, 13, C_MUTED, 0);
                        }
                        cui_spacer(ui);
                        if (!strcmp(route->kind, "invoice")) {
                            if (cui_button(ui, "ذخیره پیش‌نویس", .variant = CUI_BUTTON_OUTLINE,
                                           .icon = CUI_ICON_SAVE))
                                invoice_post(route, 1);
                        } else {
                            if (cui_button(ui, "نمای کلی", .variant = CUI_BUTTON_OUTLINE,
                                           .icon = CUI_ICON_LAYOUT_DASHBOARD))
                                go("dashboard");
                        }
                        cui_gap(ui, 10);
                        char label[160];
                        snprintf(label, sizeof label, "%s", route->action);
                        if (cui_button(ui, label, .variant = CUI_BUTTON_PRIMARY,
                                       .icon = CUI_ICON_PLUS)) {
                            if (!strcmp(route->id, "appearance"))
                                appearance_apply(ui);
                            else page_action(route);
                        }
                    }
                    if (A.status[0]) {
                        cui_box(ui, .width = CUI_FILL, .pad = 12, .bg = C_SOFT,
                                .radius = 8, .direction = CUI_DIRECTION_RTL) {
                            text_r(ui, A.status, 13, C_ACCENT, 0);
                        }
                    }
                    picker_view(ui);
                    if (!strcmp(route->id, "appearance")) appearance_view(ui);
                    else if (!strcmp(route->id, "contact")) contact_view(ui);
                    else if (!strcmp(route->kind, "dashboard")) dashboard(ui);
                    else if (!strcmp(route->kind, "invoice")) invoice_view(ui, route);
                    else if (!strcmp(route->kind, "form") || !strcmp(route->kind, "stock") ||
                             !strcmp(route->kind, "journal") || !strcmp(route->kind, "settings"))
                        form_view(ui, route);
                    else if (!strcmp(route->kind, "reports")) reports_view(ui);
                    else if (!strcmp(route->kind, "print")) print_view(ui);
                    else if (!strcmp(route->kind, "detail")) detail_view(ui);
                    else {
                        card_begin(ui, "table-card");
                        table_view(ui, route, 1);
                        card_end(ui);
                    }
                    cui_row(ui, .width = CUI_FILL, .direction = CUI_DIRECTION_RTL) {
                        char sample[8] = "";
                        hl_get_setting(A.db, "sample_data", sample, sizeof sample);
                        text_r(ui, sample[0] == '1' ? "داده نمونه — از فایل SQL بارگذاری شده"
                                                    : "داده‌های محلی کسب‌وکار",
                               11, C_MUTED, 0);
                        cui_spacer(ui);
                        cui_text(ui, "HELIUM", .size = 11, .color = C_MUTED);
                    }
                }
            }
        }
        sidebar(ui);
    }
}

static void ensure_parent_dirs(const char *path) {
    char buf[512];
    snprintf(buf, sizeof buf, "%s", path);
    for (char *p = buf + 1; *p; p++) {
        if (*p == '/') { *p = 0; mkdir(buf, 0755); *p = '/'; }
    }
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
    int seed = 0, pdf_page = HL_PAGE_A4, route_explicit = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--db") && i + 1 < argc) db_path = argv[++i];
        else if (!strcmp(argv[i], "--route") && i + 1 < argc) {
            route = argv[++i]; route_explicit = 1;
        }
        else if (!strcmp(argv[i], "--screenshot") && i + 1 < argc) shot = argv[++i];
        else if (!strcmp(argv[i], "--dark")) A.dark = 1;
        else if (!strcmp(argv[i], "--search") && i + 1 < argc) {
            snprintf(A.search, sizeof A.search, "%s", argv[++i]);
            snprintf(A.focus_id, sizeof A.focus_id, "global-search");
            A.search_open = 1;
        }
        else if (!strcmp(argv[i], "--picker") && i + 1 < argc) {
            const char *pk = argv[++i];
            A.picker_kind = !strcmp(pk, "contact") ? 1 :
                            !strcmp(pk, "product") ? 2 :
                            !strcmp(pk, "warehouse") ? 3 : 4;
            A.picker_target = -1;
        }
        else if (!strcmp(argv[i], "--seed")) seed = 1;
        else if (!strcmp(argv[i], "--demo-merge")) A.demo_merge = 1;
        else if (!strcmp(argv[i], "--export-pdf") && i + 2 < argc) {
            pdf_doc = argv[++i]; pdf_path = argv[++i];
        }
        else if (!strcmp(argv[i], "--page") && i + 1 < argc) {
            const char *pg = argv[++i];
            pdf_page = !strcmp(pg, "a5") ? HL_PAGE_A5 :
                       !strcmp(pg, "thermal") ? HL_PAGE_THERMAL80 : HL_PAGE_A4;
        }
        else if (!strcmp(argv[i], "--help")) {
            printf("helium [--db PATH] [--seed] [--route ID] [--dark] [--screenshot FILE.ppm]\n"
                   "       [--export-pdf DOC_ID|latest PATH [--page a4|a5|thermal]]\n"
                   "  First use on a fresh database opens initial setup; setup and\n"
                   "  login save the session, so later launches go straight in.\n"
                   "  Lock/logout persist across restarts until the next login.\n"
                   "  --seed explicitly loads sample data from data/sample.sql.\n");
            return 0;
        }
    }
    char default_path[512];
    if (!db_path) {
        const char *home = getenv("HOME");
        snprintf(default_path, sizeof default_path, "%s/.local/share/helium/helium.db",
                 home ? home : ".");
        ensure_parent_dirs(default_path);
        db_path = default_path;
    }
    char err[256] = "";
    A.db = hl_open(db_path, err, sizeof err);
    if (!A.db) { fprintf(stderr, "helium: %s\n", err); return 1; }
    if (seed) {
        if (hl_seed_sample(A.db) != HL_OK) {
            fprintf(stderr, "helium: %s\n", hl_last_error(A.db));
            return 1;
        }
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
    /* First use: initial setup only, never the main page with
     * predefined data. Afterwards the saved session decides: active
     * goes straight to the dashboard (or an explicit --route for dev
     * screenshots); locked/logged-out must log in first, even across
     * restarts. Legacy configured DBs migrate to an active session. */
    if (!hl_is_configured(A.db)) {
        route = "setup";
    } else {
        hl_session sess;
        if (hl_session_get(A.db, &sess) == HL_OK &&
            (sess.state == HL_SESSION_LOCKED ||
             sess.state == HL_SESSION_LOGGED_OUT)) {
            A.locked = 1;
            route = "login";
        } else if (!route_explicit) {
            route = "dashboard";
        }
    }
    prefs_load();
    go(route);
    cui_app_desc desc = {.title = "Helium — هلیوم", .width = 1440, .height = 900,
        .min_width = 1024, .min_height = 768,
        .theme = A.dark ? CUI_THEME_DARK : CUI_THEME_LIGHT,
        .follow_system_theme = A.prefs.theme_mode == 2,
        .accent = CUI_ACCENT_GREEN, .continuous = shot != NULL, .app_id = "org.helium.Helium"};
    cui_app *app = cui_app_create(&desc);
    if (!app) { fprintf(stderr, "helium: cannot create window\n"); return 1; }
    A.anchor = -1;
    cui_set_input_hook(cui_app_ui(app), input_hook, NULL);
    int frames = 0;
    while (cui_app_frame(app)) {
        frame(cui_app_ui(app));
        frames++;
        if (shot && frames >= 12) {
            int w = 1440, h = 900;
            unsigned char *rgba = malloc((size_t)w * h * 4);
            if (rgba && cui_app_screenshot(app, rgba, w, h))
                write_ppm(shot, rgba, w, h);
            free(rgba);
            break;
        }
    }
    cui_app_destroy(app);
    hl_close(A.db);
    return 0;
}
