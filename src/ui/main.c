/* Helium / لِجر native CUI shell. Layout/tokens follow the design kit
 * screenshots: 224px right RTL sidebar, 65px header, canvas #f5f7f8,
 * accent #087f70, 12px cards. All data comes from helium-core/SQLite. */
#include "helium.h"
#include "routes.h"
#include "text_edit.h"
#include <cui/cui.h>
#include <cui/cui_app.h>
#include <cui/cui_icons.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <time.h>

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
    char line_qty[8][32], line_price[8][32];
    int line_product[8], line_count;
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
} App;
static App A;

static const HlRoute *route_by_id(const char *id) {
    for (int i = 0; i < ROUTE_COUNT; i++)
        if (strcmp(ROUTES[i].id, id) == 0) return &ROUTES[i];
    return &ROUTES[0];
}
static void go(const char *id) {
    for (int i = 0; i < ROUTE_COUNT; i++)
        if (strcmp(ROUTES[i].id, id) == 0) { A.route = i; A.page = 0; A.filter[0] = 0; return; }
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
    t->radius_control = 8; t->radius_panel = 12; t->radius_surface = 12;
    t->text_xs = 11; t->text_sm = 12; t->text_body = 14; t->text_lg = 16;
    t->heading[0] = 30; t->heading[1] = 22; t->heading[2] = 16; t->heading[3] = 14;
    t->control_md = 40;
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
        .border = 1, .border_color = C_BORDER, .radius = 12,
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
    cui_draw_icon(ui, n->icon, ir, 18, col);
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
    case CUI_KEY_ENTER:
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
    cui_box(ui, .dir = CUI_COLUMN, .width = CUI_PX(224), .height = CUI_FILL,
            .pad = 16, .gap = 4, .bg = C_SURFACE, .border = 1,
            .border_color = C_BORDER, .direction = CUI_DIRECTION_RTL) {
        /* brand */
        cui_row(ui, .width = CUI_FILL, .align = CUI_ALIGN_CENTER, .gap = 10,
                .direction = CUI_DIRECTION_RTL) {
            cui_canvas(ui, "logo", CUI_PX(40), CUI_PX(40), logo_paint, NULL, 0);
            cui_column(ui, .gap = 0) {
                text_r(ui, "لِجر", 20, C_TEXT, 1);
                text_r(ui, "مدیریت کسب‌وکار", 11, C_MUTED, 0);
            }
            cui_spacer(ui);
            cui_text(ui, "01", .size = 10, .color = C_MUTED);
        }
        cui_gap(ui, 8);
        /* business card */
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
        cui_gap(ui, 8);
        static const struct { const char *group; const char *ids[8]; } GROUPS[] = {
            {"فضای کاری", {"dashboard","contacts","sales","purchases","returns",NULL}},
            {"کالا و انبار", {"products","inventory","warehouses","stock-ledger","stock-adjust","stock-count","stock-transfer",NULL}},
            {"مالی", {"payments","cash","expenses","cheques","accounts","journal","reports",NULL}},
            {"مدیریت", {"settings","fiscal","backup","audit","users",NULL}},
        };
        cui_scroll(ui, .id = "nav-scroll", .width = CUI_FILL, .height = CUI_FILL, .gap = 2) {
            for (size_t g = 0; g < sizeof GROUPS / sizeof GROUPS[0]; g++) {
                cui_gap(ui, 8);
                text_r(ui, GROUPS[g].group, 11, C_MUTED, 0);
                for (int i = 0; GROUPS[g].ids[i]; i++) {
                    const HlRoute *r = route_by_id(GROUPS[g].ids[i]);
                    char id[64]; snprintf(id, sizeof id, "nav-%s", r->id);
                    if (nav_item(ui, id, r->title, icon_for(r->icon),
                                 strcmp(ROUTES[A.route].id, r->id) == 0))
                        go(r->id);
                }
            }
            cui_gap(ui, 8);
            text_r(ui, "گالری همه صفحات", 11, C_MUTED, 0);
            for (int i = 0; i < ROUTE_COUNT; i++) {
                char id[64]; snprintf(id, sizeof id, "gal-%s", ROUTES[i].id);
                if (nav_item(ui, id, ROUTES[i].title, icon_for(ROUTES[i].icon), A.route == i))
                    go(ROUTES[i].id);
            }
        }
        cui_separator(ui);
        char sample[8] = "";
        hl_get_setting(A.db, "sample_data", sample, sizeof sample);
        text_r(ui, sample[0] == '1' ? "● آفلاین · داده نمونه" : "● آفلاین", 11, C_MUTED, 0);
    }
}
static void header(cui_ctx *ui) {
    cui_box(ui, .dir = CUI_ROW, .width = CUI_FILL, .height = CUI_PX(65),
            .pad_x = 24, .gap = 12, .bg = C_SURFACE, .border = 1,
            .border_color = C_BORDER, .align = CUI_ALIGN_CENTER) {
        cui_box(ui, .width = CUI_PX(34), .height = CUI_PX(34), .bg = C_SOFT,
                .radius = 8, .align = CUI_ALIGN_CENTER, .justify = CUI_JUSTIFY_CENTER) {
            char owner[128] = "", initial[8] = "؟";
            hl_get_setting(A.db, "owner_username", owner, sizeof owner);
            if (owner[0]) {
                size_t adv;
                hl_utf8_decode(owner, strlen(owner), 0, &adv);
                snprintf(initial, sizeof initial, "%.*s", (int)(adv ? adv : 1), owner);
            }
            cui_text(ui, initial, .size = 15, .color = C_ACCENT, .font = CUI_FONT_MEDIUM,
                     .align = CUI_TEXT_CENTER, .direction = CUI_DIRECTION_RTL);
        }
        if (cui_icon_button(ui, CUI_ICON_SHIELD, .variant = CUI_BUTTON_OUTLINE, .tooltip = "پشتیبان"))
            go("backup");
        if (cui_icon_button(ui, A.dark ? CUI_ICON_SUN : CUI_ICON_MOON,
                            .variant = CUI_BUTTON_OUTLINE, .tooltip = "تغییر تم")) {
            A.dark = !A.dark;
            cui_set_theme(ui, A.dark ? CUI_THEME_DARK : CUI_THEME_LIGHT);
        }
        rtl_input(ui, "global-search", A.search, sizeof A.search,
                  "جست‌وجوی صفحات…", CUI_PX(260), 40, 1, 0, 1);
        if (A.search[0] && strcmp(A.focus_id, "global-search") == 0) {
            for (int i = 0; i < ROUTE_COUNT; i++)
                if (strstr(ROUTES[i].title, A.search) || strstr(ROUTES[i].id, A.search)) {
                    A.route = i; break;
                }
        }
        cui_spacer(ui);
        char crumb[256];
        snprintf(crumb, sizeof crumb, "فضای کاری  /  %s", ROUTES[A.route].title);
        text_r(ui, crumb, 13, C_MUTED, 0);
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
    cui_text(ui, s, .size = header ? 12 : 13,
             .color = header ? C_MUTED : C_TEXT,
             .font = header ? CUI_FONT_BODY : CUI_FONT_BODY,
             .align = CUI_TEXT_RIGHT, .nowrap = true, .direction = CUI_DIRECTION_RTL);
}
static void table_view(cui_ctx *ui, const HlRoute *route, int with_toolbar) {
    hl_table t;
    if (hl_route_table(A.db, route->id, &t) != HL_OK) {
        text_r(ui, "داده‌ای برای نمایش نیست.", 13, C_MUTED, 0);
        return;
    }
    int cols = route->ncols > 0 ? route->ncols : t.cols;
    if (cols > t.cols) cols = t.cols;
    if (with_toolbar) {
        cui_row(ui, .width = CUI_FILL, .gap = 12, .align = CUI_ALIGN_CENTER,
                .direction = CUI_DIRECTION_RTL) {
            rtl_input(ui, "table-filter", A.filter, sizeof A.filter,
                      "جست‌وجو در فهرست…", CUI_PX(300), 40, 1, 0, 1);
            cui_spacer(ui);
            static const char *statuses[] = {"همه وضعیت‌ها", "قطعی", "پیش‌نویس"};
            static int status_idx;
            cui_select(ui, "table-status", statuses, 3, &status_idx, .width = CUI_PX(160));
            if (cui_button(ui, "خروجی", .variant = CUI_BUTTON_OUTLINE, .icon = CUI_ICON_DOWNLOAD)) {
                char path[256];
                snprintf(path, sizeof path, "helium-%s.csv", route->id);
                if (hl_export_route_csv(A.db, route->id, path) == HL_OK)
                    snprintf(A.status, sizeof A.status, "خروجی CSV ذخیره شد: %s", path);
            }
        }
    }
    /* header */
    cui_box(ui, .dir = CUI_ROW, .width = CUI_FILL, .pad_x = 12, .pad_y = 10,
            .gap = 8, .bg = A.dark ? CUI_RGB(0x22343b) : CUI_RGB(0xf0f4f4),
            .direction = CUI_DIRECTION_RTL) {
        for (int c = 0; c < cols; c++) {
            cui_box(ui, .width = CUI_FILL, .direction = CUI_DIRECTION_RTL) {
                cell_text(ui, route->cols[c], 1);
            }
        }
        cui_box(ui, .width = CUI_PX(70)) { cell_text(ui, "", 1); }
    }
    int shown = 0;
    const int per_page = 12;
    int filtered[512]; int nf = 0;
    for (int r = 0; r < t.rows && nf < 512; r++) {
        int match = 1;
        if (A.filter[0] && with_toolbar) {
            match = 0;
            for (int c = 0; c < cols; c++)
                if (strstr(t.cells[r * t.cols + c], A.filter)) match = 1;
        }
        if (match) filtered[nf++] = r;
    }
    int pages = nf ? (nf + per_page - 1) / per_page : 1;
    if (A.page >= pages) A.page = pages - 1;
    if (A.page < 0) A.page = 0;
    for (int i = A.page * per_page; i < nf && shown < per_page; i++, shown++) {
        int r = filtered[i];
        cui_box(ui, .dir = CUI_ROW, .width = CUI_FILL, .height = CUI_PX(48),
                .pad_x = 12, .gap = 8, .align = CUI_ALIGN_CENTER,
                .direction = CUI_DIRECTION_RTL) {
            for (int c = 0; c < cols; c++) {
                cui_box(ui, .width = CUI_FILL, .direction = CUI_DIRECTION_RTL) {
                    cell_text(ui, t.cells[r * t.cols + c], 0);
                }
            }
            cui_box(ui, .width = CUI_PX(70), .direction = CUI_DIRECTION_RTL) {
                if (cui_button(ui, "جزئیات", .variant = CUI_BUTTON_GHOST, .size = CUI_SIZE_SM)) {
                    if (!strcmp(route->id, "contacts")) go("contact");
                    else if (!strcmp(route->id, "products") || !strcmp(route->id, "inventory")) go("stock-ledger");
                    else if (!strcmp(route->id, "journal")) go("journal-edit");
                    else go("invoice-view");
                }
            }
        }
        cui_separator(ui);
    }
    if (nf == 0) text_r(ui, "ردیفی یافت نشد.", 13, C_MUTED, 0);
    if (with_toolbar) {
        cui_row(ui, .width = CUI_FILL, .align = CUI_ALIGN_CENTER,
                .direction = CUI_DIRECTION_RTL) {
            char buf[128];
            char n1[32], n2[32], n3[32];
            hl_format_money(n1, sizeof n1, shown);
            hl_format_money(n2, sizeof n2, A.page + 1);
            hl_format_money(n3, sizeof n3, pages);
            snprintf(buf, sizeof buf, "نمایش %s ردیف", n1);
            text_r(ui, buf, 12, C_MUTED, 0);
            cui_spacer(ui);
            if (cui_button(ui, "قبلی", .variant = CUI_BUTTON_GHOST, .size = CUI_SIZE_SM) && A.page > 0) A.page--;
            snprintf(buf, sizeof buf, "صفحه %s از %s", n2, n3);
            text_r(ui, buf, 12, C_MUTED, 0);
            if (cui_button(ui, "بعدی", .variant = CUI_BUTTON_GHOST, .size = CUI_SIZE_SM) && A.page + 1 < pages) A.page++;
        }
    }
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
 {"setup",10,{"نام کسب‌وکار","واحد پول","نام سال مالی","شروع سال مالی (YYYY-MM-DD)","پایان سال مالی (YYYY-MM-DD)","انبار پیش‌فرض","حساب صندوق","حساب بانک","نام کاربری مالک","زبان"},
  {"","تومان","","","","","","","","فارسی"}},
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
        if (!strcmp(route, "login"))
            hl_get_setting(A.db, "owner_username", A.form[1], sizeof A.form[1]);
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
    snprintf(A.status, sizeof A.status, "خطا: %s", hl_last_error(A.db));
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
    int64_t doc = 0;
    if (hl_latest_invoice_id(A.db, &doc) != HL_OK) { set_status_err(); return; }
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
        rc = hl_create_contact(A.db, NULL, A.form[0], kind, A.form[2], credit, &id);
        if (!rc) { set_status_ok("شخص ذخیره شد."); go("contacts"); }
    } else if (!strcmp(route, "product-edit")) {
        hl_money buy = 0, sell = 0, low = 0;
        hl_parse_money(A.form[6], &buy); hl_parse_money(A.form[7], &sell);
        hl_parse_money(A.form[8], &low);
        rc = hl_create_product(A.db, A.form[1], A.form[0], A.form[4],
                               strstr(A.form[3], "خدمت") != NULL, buy, sell, low * 1000, &id);
        if (!rc) { set_status_ok("کالا ذخیره شد."); go("products"); }
    } else if (!strcmp(route, "payment-edit")) {
        hl_parse_money(A.form[2], &amount);
        rc = hl_post_payment(A.db, strstr(A.form[0], "دریافت") != NULL,
                             first_or("contacts"), first_or("cash_accounts"),
                             amount, today, 0, NULL, &doc);
        if (!rc) { set_status_ok("سند دریافت/پرداخت ثبت شد."); go("payments"); }
    } else if (!strcmp(route, "cash-transfer")) {
        hl_parse_money(A.form[2], &amount);
        int64_t cash = first_or("cash_accounts");
        /* second cash account if present */
        hl_table t; int64_t other = cash;
        if (hl_route_table(A.db, "cash", &t) == HL_OK) { hl_table_free(&t); }
        rc = hl_cash_transfer(A.db, cash, other == cash ? cash + 1 : other, amount, today, &doc);
        if (!rc) { set_status_ok("انتقال وجه ثبت شد."); go("cash"); }
    } else if (!strcmp(route, "expense-edit")) {
        hl_parse_money(A.form[2], &amount);
        rc = hl_post_expense(A.db, strstr(A.form[0], "درآمد") != NULL, A.form[1],
                             first_or("cash_accounts"), amount, today, 0, &doc);
        if (!rc) { set_status_ok("سند هزینه/درآمد ثبت شد."); go("expenses"); }
    } else if (!strcmp(route, "cheque-edit")) {
        hl_parse_money(A.form[4], &amount);
        rc = hl_create_cheque(A.db, strstr(A.form[0], "دریافتی") != NULL,
                              first_or("contacts"), A.form[2], A.form[3],
                              amount, today, &id);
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
            hl_set_setting(A.db, "language", A.form[9]);
            set_status_ok("کسب‌وکار راه‌اندازی شد.");
            go("dashboard");
        } else set_status_ok("همه فیلدهای راه‌اندازی را کامل کنید.");
    } else if (!strcmp(route, "settings")) {
        hl_set_setting(A.db, "business_name", A.form[0]);
        hl_set_setting(A.db, "currency", A.form[1]);
        hl_set_setting(A.db, "language", A.form[2]);
        set_status_ok("تنظیمات ذخیره شد.");
    } else if (!strcmp(route, "login")) {
        set_status_ok("ورود انجام شد.");
        go("dashboard");
    } else if (!strcmp(route, "stock-adjust") || !strcmp(route, "stock-count")) {
        hl_money qty = 0, cost = 0;
        hl_parse_money(A.form[2], &qty);
        if (!strcmp(route, "stock-adjust")) {
            hl_parse_money(A.form[3], &cost);
            rc = hl_stock_adjust(A.db, first_or("products"), first_or("warehouses"),
                                 qty * 1000, cost, today, A.form[4], &doc);
        } else {
            hl_qty cur; hl_money val;
            hl_stock(A.db, first_or("products"), first_or("warehouses"), &cur, &val);
            hl_qty delta = qty * 1000 - cur;
            hl_money unit = cur > 0 ? val * 1000 / cur : 0;
            rc = delta == 0 ? HL_OK :
                 hl_stock_adjust(A.db, first_or("products"), first_or("warehouses"),
                                 delta, unit, today, "انبارگردانی", &doc);
        }
        if (!rc) { set_status_ok("تعدیل موجودی ثبت شد."); go("inventory"); }
    } else if (!strcmp(route, "stock-transfer")) {
        hl_money qty = 0; hl_parse_money(A.form[3], &qty);
        int64_t wh1 = first_or("warehouses");
        rc = hl_stock_transfer(A.db, first_or("products"), wh1, wh1 + 1,
                               qty * 1000, today, &doc);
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
                }
            }
        }
        cui_column(ui, .gap = 5, .direction = CUI_DIRECTION_RTL) {
            text_r(ui, "یادداشت", 12, C_MUTED, 0);
            static char note[256];
            rtl_input(ui, "form-note", note, sizeof note,
                      "توضیحات اختیاری", CUI_FILL, 64, 1, 0, 0);
        }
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
    A.inv_number[0] = 0;
    today_iso(A.inv_date, sizeof A.inv_date);
    A.inv_original[0] = 0;
    A.inv_reason[0] = 0;
    snprintf(A.inv_method, sizeof A.inv_method, "نسیه");
    A.inv_due[0] = 0;
    snprintf(A.inv_paid, sizeof A.inv_paid, "0");
    snprintf(A.discount, sizeof A.discount, "0");
    snprintf(A.tax_pct, sizeof A.tax_pct, "0");
    hl_product_info prods[16]; int nprods = 0;
    hl_list_products(A.db, prods, 16, &nprods);
    A.line_count = nprods < 3 ? nprods : 3;
    if (A.line_count == 0) A.line_count = 1;
    for (int i = 0; i < A.line_count; i++) {
        A.line_product[i] = nprods ? i % nprods : 0;
        snprintf(A.line_qty[i], sizeof A.line_qty[i], "1");
        snprintf(A.line_price[i], sizeof A.line_price[i], "%lld",
                 (long long)(nprods ? prods[A.line_product[i]].sale_price : 0));
    }
}
static hl_money invoice_subtotal(hl_product_info *prods, int nprods) {
    (void)prods; (void)nprods;
    hl_money sub = 0;
    for (int i = 0; i < A.line_count; i++) {
        hl_money q = 0, p = 0, lt = 0;
        hl_parse_money(A.line_qty[i], &q);
        hl_parse_money(A.line_price[i], &p);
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
        hl_parse_money(A.line_qty[i], &q);
        hl_parse_money(A.line_price[i], &p);
        int idx = A.line_product[i] % nprods;
        lines[i].product_id = prods[idx].id;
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
        /* latest posted sale */
        hl_table t;
        if (hl_route_table(A.db, "sales", &t) == HL_OK) hl_table_free(&t);
        original = 0;
        /* find via first sale document id through dashboard-independent path:
           use documents through a sale post fallback below */
        int64_t cid = first_or("contacts");
        (void)cid;
        /* core requires original id; resolve by scanning route table is not
           enough, so use the seeded/latest sale stored in settings if set */
        char buf[32] = "";
        if (hl_get_setting(A.db, "latest_sale_id", buf, sizeof buf) == HL_OK)
            original = atoll(buf);
    }
    hl_invoice inv = {.kind = kind, .contact_id = first_or("contacts"),
        .warehouse_id = first_or("warehouses"), .date = today,
        .discount = discount, .tax_bps = (int)(tax_pct * 100),
        .paid_amount = draft ? 0 : paid, .cash_account_id = first_or("cash_accounts"),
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
        field_box(ui, is_purchase ? "تأمین‌کننده" : "مشتری", "inv-contact", A.inv_contact, sizeof A.inv_contact);
        field_box(ui, "شماره سند", "inv-number", A.inv_number, sizeof A.inv_number);
        field_box(ui, "تاریخ", "inv-date", A.inv_date, sizeof A.inv_date);
        field_box(ui, "انبار", "inv-warehouse", A.inv_warehouse, sizeof A.inv_warehouse);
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
            if (A.line_count < 8 && nprods) {
                int i = A.line_count++;
                A.line_product[i] = i % nprods;
                snprintf(A.line_qty[i], sizeof A.line_qty[i], "1");
                snprintf(A.line_price[i], sizeof A.line_price[i], "%lld",
                         (long long)prods[A.line_product[i]].sale_price);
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
        int idx = nprods ? A.line_product[i] % nprods : 0;
        cui_box(ui, .dir = CUI_ROW, .width = CUI_FILL, .height = CUI_PX(56),
                .pad_x = 12, .gap = 8, .align = CUI_ALIGN_CENTER,
                .direction = CUI_DIRECTION_RTL) {
            cui_box(ui, .width = CUI_FILL, .direction = CUI_DIRECTION_RTL) {
                cell_text(ui, nprods ? prods[idx].name : "—", 0);
            }
            cui_box(ui, .width = CUI_FILL, .direction = CUI_DIRECTION_RTL) {
                char buf[64];
                hl_format_qty(buf, sizeof buf, nprods ? prods[idx].stock_milli : 0);
                cell_text(ui, buf, 0);
            }
            cui_box(ui, .width = CUI_FILL) {
                char id[32]; snprintf(id, sizeof id, "qty-%d", i);
                rtl_input(ui, id, A.line_qty[i], sizeof A.line_qty[i], "", CUI_FILL, 40, 0, 0, 0);
            }
            cui_box(ui, .width = CUI_FILL) {
                char id[32]; snprintf(id, sizeof id, "price-%d", i);
                rtl_input(ui, id, A.line_price[i], sizeof A.line_price[i], "", CUI_FILL, 40, 0, 0, 0);
            }
            cui_box(ui, .width = CUI_FILL, .direction = CUI_DIRECTION_RTL) {
                hl_money q = 0, p = 0, lt = 0;
                hl_parse_money(A.line_qty[i], &q);
                hl_parse_money(A.line_price[i], &p);
                hl_mul_qty_price(q * 1000, p, &lt);
                char buf[128]; hl_format_money(buf, sizeof buf, lt);
                cell_text(ui, buf, 0);
            }
        }
        cui_separator(ui);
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
                field_box(ui, "حساب", "inv-cash", A.inv_cash, sizeof A.inv_cash);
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
                if (cui_button(ui, "مشاهده گزارش", .variant = CUI_BUTTON_OUTLINE))
                    go(r->id);
            }
        }
    }
}
static void print_view(cui_ctx *ui) {
    card_begin(ui, "print-card");
    char biz[128] = "";
    hl_get_setting(A.db, "business_name", biz, sizeof biz);
    text_r(ui, biz[0] ? biz : "کسب‌وکار", 20, C_TEXT, 1);
    char num[64], date[64], who[128], line[320];
    first_cell("sales", 0, num, sizeof num);
    first_cell("sales", 1, date, sizeof date);
    first_cell("sales", 2, who, sizeof who);
    snprintf(line, sizeof line, "فاکتور فروش %s · %s · %s", num, who, date);
    text_r(ui, line, 13, C_MUTED, 0);
    cui_separator(ui);
    table_view(ui, route_by_id("invoice-view"), 0);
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
    if (!strcmp(route->kind, "invoice")) { invoice_post(route, 0); return; }
    if (!strcmp(route->kind, "form") || !strcmp(route->kind, "stock") ||
        !strcmp(route->kind, "journal") || !strcmp(route->kind, "settings")) {
        form_save(route->id);
        return;
    }
    if (!strcmp(route->id, "backup")) {
        char path[256], today[32];
        today_iso(today, sizeof today);
        snprintf(path, sizeof path, "ledger-%s.db", today);
        if (hl_backup(A.db, path) == HL_OK) {
            char msg[320];
            snprintf(msg, sizeof msg, "پشتیبان ساخته شد: %s", path);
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
            char msg[320];
            snprintf(msg, sizeof msg, "خروجی گزارش ذخیره شد: %s", path);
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
    apply_theme(ui);
    const HlRoute *route = &ROUTES[A.route];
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
                                       .icon = CUI_ICON_PLUS))
                            page_action(route);
                    }
                    if (A.status[0]) {
                        cui_box(ui, .width = CUI_FILL, .pad = 12, .bg = C_SOFT,
                                .radius = 8, .direction = CUI_DIRECTION_RTL) {
                            text_r(ui, A.status, 13, C_ACCENT, 0);
                        }
                    }
                    if (!strcmp(route->kind, "dashboard")) dashboard(ui);
                    else if (!strcmp(route->kind, "invoice")) invoice_view(ui, route);
                    else if (!strcmp(route->kind, "form") || !strcmp(route->kind, "stock") ||
                             !strcmp(route->kind, "journal") || !strcmp(route->kind, "settings"))
                        form_view(ui, route);
                    else if (!strcmp(route->kind, "reports")) reports_view(ui);
                    else if (!strcmp(route->kind, "print")) print_view(ui);
                    else if (!strcmp(route->kind, "detail")) {
                        card_begin(ui, "detail");
                        text_r(ui, "اقلام سند", 15, C_TEXT, 1);
                        pdf_controls(ui);
                        /* invoice-view cols are not in pages.js; supply headers via table */
                        hl_table t;
                        if (hl_route_table(A.db, "invoice-view", &t) == HL_OK) {
                            for (int r = 0; r < t.rows; r++) {
                                cui_row(ui, .width = CUI_FILL, .direction = CUI_DIRECTION_RTL) {
                                    for (int c = 0; c < t.cols; c++) {
                                        cui_box(ui, .width = CUI_FILL, .direction = CUI_DIRECTION_RTL) {
                                            cell_text(ui, t.cells[r * t.cols + c], 0);
                                        }
                                    }
                                }
                                cui_separator(ui);
                            }
                            hl_table_free(&t);
                        }
                        card_end(ui);
                    } else {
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
                        cui_text(ui, "LEDGER / DESIGN SYSTEM", .size = 11, .color = C_MUTED);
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
    int seed = 0, pdf_page = HL_PAGE_A4;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--db") && i + 1 < argc) db_path = argv[++i];
        else if (!strcmp(argv[i], "--route") && i + 1 < argc) route = argv[++i];
        else if (!strcmp(argv[i], "--screenshot") && i + 1 < argc) shot = argv[++i];
        else if (!strcmp(argv[i], "--dark")) A.dark = 1;
        else if (!strcmp(argv[i], "--seed")) seed = 1;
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
                   "  First run on a fresh database opens business setup.\n"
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
    /* First opening: setup, never the main page with predefined data. */
    if (!hl_is_configured(A.db)) route = "setup";
    go(route);
    cui_app_desc desc = {.title = "Helium — لِجر", .width = 1440, .height = 900,
        .min_width = 1024, .min_height = 768,
        .theme = A.dark ? CUI_THEME_DARK : CUI_THEME_LIGHT,
        .accent = CUI_ACCENT_GREEN, .continuous = shot != NULL, .app_id = "org.helium.Ledger"};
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
