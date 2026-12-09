/* Invoice PDF export. All document data is read from the database; only
 * UI labels live here. Rendering uses Cairo's PDF surface with Pango
 * shaping so Persian letters join correctly, and Vazirmatn is embedded
 * (subset) by Cairo. Built only when pangocairo/cairo/fontconfig are
 * found (HELIUM_HAVE_PDF); otherwise the API returns a clear error. */
#include "internal.h"
#include "platform.h"

int hl_latest_invoice_id(hl_db *db, int64_t *out_id) {
    int found = 0;
    int64_t id = hl_scalar_i64(db,
        "SELECT id FROM documents WHERE kind IN (1,2,3,4,5) "
        "ORDER BY id DESC LIMIT 1", 0, &found);
    if (!found) return hl_fail(db, HL_ERR_NOT_FOUND, "no invoice document");
    *out_id = id;
    return HL_OK;
}

#ifndef HELIUM_HAVE_PDF
int hl_export_invoice_pdf(hl_db *db, int64_t document_id, const char *path,
                          int page_size) {
    (void)document_id; (void)path; (void)page_size;
    return hl_fail(db, HL_ERR,
        "PDF support not built: pangocairo/cairo/fontconfig not found");
}
int hl_export_report_pdf(hl_db *db, const char *route_id, const char *title,
                         const char *const *headers, int nheaders,
                         const char *from_iso, const char *to_iso,
                         const char *path) {
    (void)route_id; (void)title; (void)headers; (void)nheaders;
    (void)from_iso; (void)to_iso; (void)path;
    return hl_fail(db, HL_ERR,
        "PDF support not built: pangocairo/cairo/fontconfig not found");
}
#else
#include <cairo.h>
#include <cairo-pdf.h>
#include <pango/pangocairo.h>
#include <pango/pangofc-fontmap.h>
#include <fontconfig/fontconfig.h>
#include <math.h>
#include "../helium_mark_asset.h"
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

typedef struct {
    char name[256], unit[64];
    hl_qty qty_milli;
    hl_money unit_price, line_total, discount_amount;
    int discount_bps;
} PdfLine;

typedef struct {
    int kind;
    char number[64], status[32], date[32], due_date[32], note[512];
    char contact_name[256], contact_code[64], contact_phone[64];
    char warehouse[128], business[256], currency[64];
    hl_money total, discount, item_discount, tax, paid;
    int discount_bps;
    PdfLine *lines;
    int nlines;
} PdfDoc;

static void col_text(sqlite3_stmt *st, int c, char *out, size_t cap) {
    const unsigned char *t = sqlite3_column_text(st, c);
    snprintf(out, cap, "%s", t ? (const char *)t : "");
}

static int load_doc(hl_db *db, int64_t doc_id, PdfDoc *d) {
    memset(d, 0, sizeof *d);
    sqlite3_stmt *st = hl_prep(db,
        "SELECT d.kind,d.number,d.status,d.date,COALESCE(d.due_date,''),"
        "d.total,d.discount,d.discount_bps,d.tax,d.note,"
        "COALESCE(c.name,''),COALESCE(c.code,''),"
        "COALESCE(NULLIF(c.mobile,''),COALESCE(c.phone,'')),"
        "COALESCE(w.name,''),"
        "COALESCE((SELECT SUM(amount) FROM payment_allocations "
        "          WHERE document_id=d.id),0)+d.immediate_paid_amount "
        "FROM documents d LEFT JOIN contacts c ON c.id=d.contact_id "
        "LEFT JOIN warehouses w ON w.id=d.warehouse_id WHERE d.id=?1");
    if (!st) return HL_ERR;
    sqlite3_bind_int64(st, 1, doc_id);
    if (sqlite3_step(st) != SQLITE_ROW) {
        sqlite3_finalize(st);
        return hl_fail(db, HL_ERR_NOT_FOUND, "document not found");
    }
    d->kind = sqlite3_column_int(st, 0);
    col_text(st, 1, d->number, sizeof d->number);
    col_text(st, 2, d->status, sizeof d->status);
    col_text(st, 3, d->date, sizeof d->date);
    col_text(st, 4, d->due_date, sizeof d->due_date);
    d->total = sqlite3_column_int64(st, 5);
    d->discount = sqlite3_column_int64(st, 6);
    d->discount_bps = sqlite3_column_int(st, 7);
    d->tax = sqlite3_column_int64(st, 8);
    col_text(st, 9, d->note, sizeof d->note);
    col_text(st, 10, d->contact_name, sizeof d->contact_name);
    col_text(st, 11, d->contact_code, sizeof d->contact_code);
    col_text(st, 12, d->contact_phone, sizeof d->contact_phone);
    col_text(st, 13, d->warehouse, sizeof d->warehouse);
    d->paid = sqlite3_column_int64(st, 14);
    sqlite3_finalize(st);
    if (d->kind < HL_DOC_SALE || d->kind > HL_DOC_QUOTATION)
        return hl_fail(db, HL_ERR_VALIDATION,
                       "document is not an invoice/quotation");
    if (hl_get_setting(db, "business_name", d->business, sizeof d->business) != HL_OK ||
        !d->business[0]) {
        st = hl_prep(db, "SELECT name FROM businesses ORDER BY id LIMIT 1");
        if (st) {
            if (sqlite3_step(st) == SQLITE_ROW)
                col_text(st, 0, d->business, sizeof d->business);
            sqlite3_finalize(st);
        }
    }
    if (hl_get_setting(db, "currency", d->currency, sizeof d->currency) != HL_OK ||
        !d->currency[0])
        snprintf(d->currency, sizeof d->currency, "تومان");
    if (!strcmp(d->currency, "toman")) snprintf(d->currency, sizeof d->currency, "تومان");
    if (!strcmp(d->currency, "rial")) snprintf(d->currency, sizeof d->currency, "ریال");

    st = hl_prep(db,
        "SELECT p.name,p.unit,l.qty_milli,l.unit_price,l.line_total,"
        "l.discount_bps,l.discount_amount "
        "FROM document_lines l JOIN products p ON p.id=l.product_id "
        "WHERE l.document_id=?1 ORDER BY l.id");
    if (!st) return HL_ERR;
    sqlite3_bind_int64(st, 1, doc_id);
    int cap = 0;
    while (sqlite3_step(st) == SQLITE_ROW) {
        if (d->nlines == cap) {
            cap = cap ? cap * 2 : 16;
            d->lines = realloc(d->lines, sizeof(PdfLine) * (size_t)cap);
            if (!d->lines) { sqlite3_finalize(st); return hl_fail(db, HL_ERR, "out of memory"); }
        }
        PdfLine *l = &d->lines[d->nlines++];
        col_text(st, 0, l->name, sizeof l->name);
        col_text(st, 1, l->unit, sizeof l->unit);
        l->qty_milli = sqlite3_column_int64(st, 2);
        l->unit_price = sqlite3_column_int64(st, 3);
        l->line_total = sqlite3_column_int64(st, 4);
        l->discount_bps = sqlite3_column_int(st, 5);
        l->discount_amount = sqlite3_column_int64(st, 6);
        d->item_discount += l->discount_amount;
    }
    sqlite3_finalize(st);
    return HL_OK;
}

/* Register Vazirmatn TTFs with fontconfig so Pango finds the family and
 * Cairo embeds (subsets) it into the PDF. Search mirrors the UI font
 * search: $HELIUM_FONT_DIR, ./assets/fonts, installed share dir, build
 * font dir, system dirs. */
static const char *vazirmatn_files[] = {"Vazirmatn-Regular.ttf",
                                        "Vazirmatn-Medium.ttf",
                                        "Vazirmatn-Bold.ttf", NULL};

/* Paths of the Vazirmatn files successfully handed to fontconfig, for
 * the Pango push below (at most one entry per file; deduped by path). */
static char vazirmatn_added[3][1200];
static int vazirmatn_added_n = 0;

static void note_vazirmatn_added(const char *path) {
    for (int i = 0; i < vazirmatn_added_n; i++)
        if (!strcmp(vazirmatn_added[i], path)) return;
    if (vazirmatn_added_n < 3) {
        snprintf(vazirmatn_added[vazirmatn_added_n],
                 sizeof vazirmatn_added[0], "%s", path);
        vazirmatn_added_n++;
    }
}

static int add_vazirmatn_files(FcConfig *config, const char *const *dirs) {
    int found = 0;
    for (int i = 0; i < 9; i++) {
        if (!dirs[i] || !dirs[i][0]) continue;
        for (int f = 0; vazirmatn_files[f]; f++) {
            char path[1200];
            snprintf(path, sizeof path, "%s/%s", dirs[i], vazirmatn_files[f]);
            if (FcConfigAppFontAddFile(config, (const FcChar8 *)path)) {
                found = 1;
                note_vazirmatn_added(path);
            }
        }
    }
    return found;
}

/* Can fontconfig actually resolve family "Vazirmatn" (bold) to one of
 * our files? Adding a file can report success while matching still
 * falls back: CI run #26 on Windows printed "Fontconfig error: Cannot
 * load default config file" and Pango fell back to Sans for every size,
 * even though the files were added and the export otherwise succeeded.
 * Probe the match the way Pango will do it, so a silent fallback turns
 * into a loud, diagnosable failure instead of a wrong-font PDF. */
static int vazirmatn_matchable(void) {
    FcPattern *pat = FcPatternCreate();
    if (!pat) return 0;
    FcPatternAddString(pat, FC_FAMILY, (const FcChar8 *)"Vazirmatn");
    FcPatternAddInteger(pat, FC_WEIGHT, FC_WEIGHT_BOLD);
    FcConfigSubstitute(NULL, pat, FcMatchPattern);
    FcDefaultSubstitute(pat);
    FcResult res;
    FcPattern *m = FcFontMatch(NULL, pat, &res);
    int ok = 0;
    if (m) {
        FcChar8 *file = NULL;
        if (FcPatternGetString(m, FC_FILE, 0, &file) == FcResultMatch && file)
            ok = strstr((const char *)file, "Vazirmatn") != NULL;
        FcPatternDestroy(m);
    }
    FcPatternDestroy(pat);
    return ok;
}

/* Push the bundled Vazirmatn files into Pango's own font map and make
 * the map rebuild its fontset. Registering with fontconfig is not
 * enough: CI run #28 (Windows, Pango 1.58) still fell back to Sans for
 * every size even though FcFontMatch resolved Vazirmatn — the raw
 * fontconfig match and Pango's font map disagree. Reproduced locally
 * (Pango 1.52): a layout created before the fonts are registered keeps
 * resolving to the fallback even after registration, until
 * pango_fc_font_map_cache_clear() — the map caches its fontset at
 * first use and never re-reads fontconfig on its own. So after
 * registering, force the map to know about our files: load them
 * straight into the map (Pango >= 1.56) and clear any cached fontset.
 * This runs once, inside register_vazirmatn(), before any layout
 * exists in the normal flow — and it also repairs the case where a
 * map already exists (e.g. the app created one for the UI). */
static void push_vazirmatn_to_pango(void) {
    PangoFontMap *map = pango_cairo_font_map_get_default();
    if (!map) return;
#ifdef PANGO_VERSION_CHECK
#if PANGO_VERSION_CHECK(1, 56, 0)
    for (int i = 0; i < vazirmatn_added_n; i++) {
        GError *err = NULL;
        if (!pango_font_map_add_font_file(map, vazirmatn_added[i], &err)) {
            fprintf(stderr, "helium: WARNING: Pango could not load %s: %s\n",
                    vazirmatn_added[i],
                    err ? err->message : "unknown error");
            g_clear_error(&err);
        }
    }
#endif
#endif
    if (PANGO_IS_FC_FONT_MAP(map))
        pango_fc_font_map_cache_clear(PANGO_FC_FONT_MAP(map));
}

/* Diagnostic: ask Pango itself what "Vazirmatn Bold 20" resolves to and
 * say so loudly if it is not Vazirmatn. On a working setup this prints
 * nothing; on CI it pinpoints whether the map or fontconfig is at
 * fault, without needing a PDF inspection. */
static void warn_if_pango_misses_vazirmatn(void) {
    PangoFontMap *map = pango_cairo_font_map_get_default();
    if (!map) return;
    PangoContext *ctx = pango_context_new();
    if (!ctx) return;
    pango_context_set_font_map(ctx, map);
    PangoFontDescription *desc =
        pango_font_description_from_string("Vazirmatn Bold 20");
    PangoFont *font = pango_font_map_load_font(map, ctx, desc);
    if (font) {
        PangoFontDescription *fd = pango_font_describe(font);
        char *s = pango_font_description_to_string(fd);
        if (s && !strstr(s, "Vazirmatn"))
            fprintf(stderr,
                    "helium: WARNING: Pango resolves Vazirmatn Bold 20 to '%s'\n",
                    s);
        g_free(s);
        pango_font_description_free(fd);
        g_object_unref(font);
    }
    pango_font_description_free(desc);
    g_object_unref(ctx);
}

static int register_vazirmatn(void) {
    static int done = 0, found = 0;
    if (done) return found;
    done = 1;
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
    FcInit();
    found = add_vazirmatn_files(NULL, dirs);
    if (!found || !vazirmatn_matchable()) {
    /* The default fontconfig config cannot resolve our fonts. This is
     * the normal state on Windows: vcpkg's fontconfig ships no usable
     * fonts.conf (its default config path is deliberately invalid), so
     * FcInit() cannot load one. Build an explicit config holding only
     * our bundled files and make it the process-wide current config,
     * then check again. This only triggers when the default config is
     * already unusable for our fonts, so behaviour on a working
     * Linux/macOS setup is unchanged. */
    fprintf(stderr, "helium: fontconfig default config cannot resolve "
                    "Vazirmatn; using explicit config\n");
    FcConfig *cfg = FcConfigCreate();
    if (cfg) {
        if (add_vazirmatn_files(cfg, dirs)) {
            FcConfigSetCurrent(cfg);
            if (vazirmatn_matchable()) {
                found = 1;
            } else {
            fprintf(stderr, "helium: WARNING: Vazirmatn still not "
                            "matchable with explicit fontconfig config\n");
            }
        } else {
            FcConfigDestroy(cfg);
            fprintf(stderr, "helium: WARNING: no Vazirmatn files found "
                            "for explicit fontconfig config\n");
        }
    }
    }
    if (found) {
        push_vazirmatn_to_pango();
        warn_if_pango_misses_vazirmatn();
    }
    return found;
}

typedef struct { double r, g, b; } Color;
static const Color C_TEXT = {0x11 / 255.0, 0x18 / 255.0, 0x27 / 255.0};
static const Color C_MUTED = {0x6b / 255.0, 0x72 / 255.0, 0x80 / 255.0};
static const Color C_ACCENT = {0x16 / 255.0, 0xa3 / 255.0, 0x4a / 255.0};
static const Color C_BORDER = {0xe5 / 255.0, 0xe7 / 255.0, 0xeb / 255.0};
static const Color C_SOFT = {0xf0 / 255.0, 0xf4 / 255.0, 0xf4 / 255.0};

typedef struct {
    cairo_t *cr;
    double W, H, margin, scale;
    int page;
} Pdf;

/* Draw one shaped text box; returns its height in points. */
static double draw_text(Pdf *p, const char *text, double x, double y,
                        double w, double size, int bold, Color color,
                        PangoAlignment align) {
    PangoLayout *layout = pango_cairo_create_layout(p->cr);
    PangoContext *ctx = pango_layout_get_context(layout);
    pango_context_set_base_dir(ctx, PANGO_DIRECTION_RTL);
    char desc[64];
    snprintf(desc, sizeof desc, "Vazirmatn %s %.1f",
             bold ? "Bold" : "Regular", size * p->scale);
    PangoFontDescription *fd = pango_font_description_from_string(desc);
    pango_layout_set_font_description(layout, fd);
    pango_font_description_free(fd);
    pango_layout_set_text(layout, text, -1);
    pango_layout_set_width(layout, (int)(w * PANGO_SCALE));
    pango_layout_set_alignment(layout, align);
    pango_layout_set_wrap(layout, PANGO_WRAP_WORD_CHAR);
    int pw = 0, ph = 0;
    pango_layout_get_pixel_size(layout, &pw, &ph);
    cairo_set_source_rgb(p->cr, color.r, color.g, color.b);
    cairo_move_to(p->cr, x, y);
    pango_cairo_show_layout(p->cr, layout);
    g_object_unref(layout);
    return ph > 0 ? ph : size * p->scale * 1.4;
}

/* Pixel width of one shaped line (for mixed-direction brand text,
 * where Pango alignment alone does not right-align as expected). */
static double text_width(Pdf *p, const char *text, double size, int bold) {
    PangoLayout *layout = pango_cairo_create_layout(p->cr);
    char desc[64];
    snprintf(desc, sizeof desc, "Vazirmatn %s %.1f",
             bold ? "Bold" : "Regular", size * p->scale);
    PangoFontDescription *fd = pango_font_description_from_string(desc);
    pango_layout_set_font_description(layout, fd);
    pango_font_description_free(fd);
    pango_layout_set_text(layout, text, -1);
    int pw = 0, ph = 0;
    pango_layout_get_pixel_size(layout, &pw, &ph);
    g_object_unref(layout);
    return pw;
}

static void hline(Pdf *p, double x, double y, double w, Color color) {
    cairo_set_source_rgb(p->cr, color.r, color.g, color.b);
    cairo_set_line_width(p->cr, 0.7);
    cairo_move_to(p->cr, x, y);
    cairo_line_to(p->cr, x + w, y);
    cairo_stroke(p->cr);
}

/* Approved Helium logo (New Layouts v2, shared embedded asset).
 * Decoded from base64 in memory and handed to Cairo as a PNG stream;
 * any failure returns NULL so the invoice still renders with the
 * Helium text branding alone. */
typedef struct { const unsigned char *data; size_t len, pos; } PngReader;
static cairo_status_t png_read(void *closure, unsigned char *data,
                               unsigned int length) {
    PngReader *r = closure;
    if (r->pos + length > r->len) return CAIRO_STATUS_READ_ERROR;
    memcpy(data, r->data + r->pos, length);
    r->pos += length;
    return CAIRO_STATUS_SUCCESS;
}
static cairo_surface_t *helium_logo_surface(void) {
    size_t cap = strlen(HL_HELIUM_LOGO_PNG_B64) * 3 / 4 + 4;
    unsigned char *png = malloc(cap);
    if (!png) return NULL;
    size_t out = 0;
    int val = 0, bits = -8;
    for (const char *c = HL_HELIUM_LOGO_PNG_B64; *c; c++) {
        int d;
        if (*c >= 'A' && *c <= 'Z') d = *c - 'A';
        else if (*c >= 'a' && *c <= 'z') d = *c - 'a' + 26;
        else if (*c >= '0' && *c <= '9') d = *c - '0' + 52;
        else if (*c == '+') d = 62;
        else if (*c == '/') d = 63;
        else if (*c == '=') break;
        else continue;
        val = (val << 6) | d; bits += 6;
        if (bits >= 0) {
            png[out++] = (unsigned char)(val >> bits);
            val &= (1 << bits) - 1; bits -= 8;
        }
    }
    PngReader r = {png, out, 0};
    cairo_surface_t *img =
        cairo_image_surface_create_from_png_stream(png_read, &r);
    free(png);
    if (cairo_surface_status(img) != CAIRO_STATUS_SUCCESS ||
        cairo_image_surface_get_width(img) <= 0 ||
        cairo_image_surface_get_height(img) <= 0) {
        cairo_surface_destroy(img);
        return NULL;
    }
    return img;
}
/* Draw the logo inside (x,y,w,h), preserving aspect ratio. */
static void draw_logo(Pdf *p, cairo_surface_t *img,
                      double x, double y, double w, double h) {
    if (!img) return;
    double iw = cairo_image_surface_get_width(img);
    double ih = cairo_image_surface_get_height(img);
    double sc = w / iw < h / ih ? w / iw : h / ih;
    double dw = iw * sc, dh = ih * sc;
    cairo_save(p->cr);
    cairo_translate(p->cr, x + (w - dw) / 2, y + (h - dh) / 2);
    cairo_scale(p->cr, sc, sc);
    cairo_set_source_surface(p->cr, img, 0, 0);
    cairo_paint(p->cr);
    cairo_restore(p->cr);
}

static void footer(Pdf *p) {
    char num[32], buf[64];
    hl_format_money(num, sizeof num, p->page);
    snprintf(buf, sizeof buf, "صفحه %s", num);
    draw_text(p, buf, p->margin, p->H - p->margin * 0.75,
              p->W - 2 * p->margin, 8, 0, C_MUTED, PANGO_ALIGN_CENTER);
}

static void new_page(Pdf *p) {
    footer(p);
    cairo_show_page(p->cr);
    p->page++;
}

static const char *kind_title(int kind) {
    switch (kind) {
    case HL_DOC_SALE: return "فاکتور فروش";
    case HL_DOC_PURCHASE: return "فاکتور خرید";
    case HL_DOC_RETURN_SALE: return "برگشت از فروش";
    case HL_DOC_RETURN_PURCHASE: return "برگشت از خرید";
    default: return "پیش‌فاکتور";
    }
}
static const char *status_fa(const char *status) {
    if (!strcmp(status, "posted")) return "قطعی";
    if (!strcmp(status, "draft")) return "پیش‌نویس";
    if (!strcmp(status, "void")) return "باطل";
    return status;
}

int hl_export_invoice_pdf(hl_db *db, int64_t document_id, const char *path,
                          int page_size) {
    if (!path || !*path)
        return hl_fail(db, HL_ERR_VALIDATION, "empty PDF path");
    PdfDoc d;
    int rc = load_doc(db, document_id, &d);
    if (rc != HL_OK) { free(d.lines); return rc; }
    if (!register_vazirmatn()) {
        free(d.lines);
        return hl_fail(db, HL_ERR,
            "Vazirmatn font not found (set HELIUM_FONT_DIR)");
    }
    double W, H, margin, scale;
    int thermal = page_size == HL_PAGE_THERMAL80;
    if (page_size == HL_PAGE_A5)      { W = 420.94; H = 595.28; margin = 36; scale = 0.92; }
    else if (thermal) {
        W = 226.77; margin = 14; scale = 0.85;
        H = 430 + d.nlines * 24 + 220; /* receipt-length page */
    } else                            { W = 595.28; H = 841.89; margin = 48; scale = 1.0; }

    cairo_surface_t *surface = cairo_pdf_surface_create(path, W, H);
    if (cairo_surface_status(surface) != CAIRO_STATUS_SUCCESS) {
        cairo_surface_destroy(surface);
        free(d.lines);
        return hl_fail(db, HL_ERR, "cannot create PDF file");
    }
    char title[256];
    snprintf(title, sizeof title, "%s %s", kind_title(d.kind), d.number);
    cairo_pdf_surface_set_metadata(surface, CAIRO_PDF_METADATA_TITLE, title);
    cairo_pdf_surface_set_metadata(surface, CAIRO_PDF_METADATA_CREATOR, "Helium");
    Pdf p = {.cr = cairo_create(surface), .W = W, .H = H,
             .margin = margin, .scale = scale, .page = 1};
    double cw = W - 2 * margin;         /* content width */
    double right = W - margin;
    double y = margin;

    /* Header: provided Helium logo + "Helium · هلیوم" + the user's
     * business name (from DB) + invoice title. A4/A5: logo/text on
     * the right (RTL), number/date on the left. Thermal: stacked and
     * centered so nothing overlaps on the narrow receipt. */
    cairo_surface_t *logo_img = helium_logo_surface();
    char buf[768], date_fa[64];
    hl_fmt_date_fa(date_fa, sizeof date_fa, d.date);
    const char *biz = d.business[0] ? d.business : "کسب‌وکار";
    if (thermal) {
        double logo_w = cw * 0.72, logo_h = logo_w * 166.0 / 640.0;
        draw_logo(&p, logo_img, margin + (cw - logo_w) / 2, y, logo_w, logo_h);
        y += logo_h + 4 * scale;
        y += draw_text(&p, "Helium · هلیوم", margin, y, cw, 13, 1,
                       C_ACCENT, PANGO_ALIGN_CENTER) + 2 * scale;
        y += draw_text(&p, biz, margin, y, cw, 15, 1,
                       C_TEXT, PANGO_ALIGN_CENTER) + 2 * scale;
        y += draw_text(&p, kind_title(d.kind), margin, y, cw, 17, 1,
                       C_TEXT, PANGO_ALIGN_CENTER) + 4 * scale;
        snprintf(buf, sizeof buf, "شماره: %s · تاریخ: %s", d.number, date_fa);
        y += draw_text(&p, buf, margin, y, cw, 11, 0,
                       C_MUTED, PANGO_ALIGN_CENTER) + 8 * scale;
    } else {
        double logo_w = 150 * scale, logo_h = logo_w * 166.0 / 640.0 + 20 * scale;
        double meta_w = cw * 0.30;
        double title_w = cw - logo_w - 12 * scale - meta_w - 8 * scale;
        double tx = right - logo_w - 12 * scale - title_w;
        draw_logo(&p, logo_img, right - logo_w, y, logo_w, logo_h);
        draw_text(&p, kind_title(d.kind), tx, y - 2,
                  title_w, 20, 1, C_TEXT, PANGO_ALIGN_RIGHT);
        draw_text(&p, biz, tx, y + 29 * scale,
                  title_w, 13, 1, C_TEXT, PANGO_ALIGN_RIGHT);
        {
            double bw = text_width(&p, "Helium · هلیوم", 11, 0);
            draw_text(&p, "Helium · هلیوم",
                      right - logo_w - 12 * scale - bw, y + 48 * scale,
                      bw + 2, 11, 0, C_ACCENT, PANGO_ALIGN_LEFT);
        }
        snprintf(buf, sizeof buf, "شماره: %s", d.number);
        draw_text(&p, buf, margin, y, meta_w, 11, 0, C_TEXT, PANGO_ALIGN_LEFT);
        snprintf(buf, sizeof buf, "تاریخ: %s", date_fa);
        draw_text(&p, buf, margin, y + 18 * scale, meta_w, 11, 0, C_TEXT,
                  PANGO_ALIGN_LEFT);
        y += logo_h + 14 * scale;
    }
    if (logo_img) cairo_surface_destroy(logo_img);
    hline(&p, margin, y, cw, C_BORDER);
    y += 12 * scale;

    const char *who_label = d.kind == HL_DOC_PURCHASE ? "فروشنده" :
                            d.kind == HL_DOC_SALE || d.kind == HL_DOC_QUOTATION
                                ? "خریدار" : "طرف حساب";
    snprintf(buf, sizeof buf, "%s: %s%s%s%s%s", who_label,
             d.contact_name[0] ? d.contact_name : "—",
             d.contact_code[0] ? " · کد " : "", d.contact_code,
             d.contact_phone[0] ? " · " : "", d.contact_phone);
    y += draw_text(&p, buf, margin, y, cw, 12, 0, C_TEXT, PANGO_ALIGN_RIGHT) + 4;
    snprintf(buf, sizeof buf, "وضعیت: %s%s%s%s%s", status_fa(d.status),
             d.due_date[0] ? " · سررسید: " : "",
             d.due_date[0] ? (hl_fmt_date_fa(date_fa, sizeof date_fa, d.due_date), date_fa) : "",
             d.warehouse[0] ? " · انبار: " : "", d.warehouse);
    y += draw_text(&p, buf, margin, y, cw, 11, 0, C_MUTED, PANGO_ALIGN_RIGHT) + 12 * scale;

    /* Lines table, RTL columns: شرح | تعداد | قیمت واحد |
     * تخفیف ٪ (only when some line has one) | جمع خالص */
    int show_line_discount = d.item_discount > 0;
    double col_total = cw * (thermal ? 0.23 : 0.20);
    double col_unit = cw * (thermal ? 0.19 : 0.18);
    double col_qty = cw * (thermal ? 0.11 : 0.12);
    double col_disc = show_line_discount ? cw * (thermal ? 0.16 : 0.13) : 0;
    double cell_size = thermal ? (show_line_discount ? 9 : 10) : 12;
    double col_desc = cw - col_total - col_unit - col_qty - col_disc;
    double x_desc = right - col_desc;
    double x_qty = x_desc - col_qty;
    double x_unit = x_qty - col_unit;
    double x_disc = x_unit - col_disc;
    double x_total = margin;
    double row_h = 26 * scale;
    /* table header (repeated on each new page) */
    #define TABLE_HEADER() do { \
        cairo_set_source_rgb(p.cr, C_SOFT.r, C_SOFT.g, C_SOFT.b); \
        cairo_rectangle(p.cr, margin, y, cw, row_h); cairo_fill(p.cr); \
        draw_text(&p, "شرح", x_desc + 4, y + 4 * scale, col_desc - 8, thermal ? 10 : 11, 0, C_MUTED, PANGO_ALIGN_RIGHT); \
        draw_text(&p, "تعداد", x_qty + 2, y + 4 * scale, col_qty - 4, thermal ? 8 : 11, 0, C_MUTED, PANGO_ALIGN_CENTER); \
        draw_text(&p, thermal ? "قیمت" : "قیمت واحد", x_unit + 4, y + 4 * scale, col_unit - 8, thermal ? 10 : 11, 0, C_MUTED, PANGO_ALIGN_LEFT); \
        if (show_line_discount) \
            draw_text(&p, thermal ? "تخفیف" : "تخفیف ٪", x_disc + 2, y + 4 * scale, col_disc - 4, thermal ? 8 : 11, 0, C_MUTED, PANGO_ALIGN_CENTER); \
        draw_text(&p, thermal ? "جمع" : "جمع خالص", x_total + 4, y + 4 * scale, col_total - 8, thermal ? 10 : 11, 0, C_MUTED, PANGO_ALIGN_LEFT); \
        y += row_h; \
    } while (0)
    TABLE_HEADER();
    hl_money subtotal = 0;
    for (int i = 0; i < d.nlines; i++) {
        PdfLine *l = &d.lines[i];
        subtotal += l->line_total;
        if (!thermal && y + row_h > H - margin * 1.6) {
            new_page(&p);
            y = margin;
            TABLE_HEADER();
        }
        char qty[64], unit[64], tot[64], desc[320];
        hl_format_qty(qty, sizeof qty, l->qty_milli);
        hl_format_money(unit, sizeof unit, l->unit_price);
        hl_format_money(tot, sizeof tot, l->line_total);
        snprintf(desc, sizeof desc, "%s", l->name);
        draw_text(&p, desc, x_desc + 4, y + 4 * scale, col_desc - 8, thermal ? 9.5 : 12, 0,
                  C_TEXT, PANGO_ALIGN_RIGHT);
        draw_text(&p, qty, x_qty + 2, y + 4 * scale, col_qty - 4, cell_size, 0,
                  C_TEXT, PANGO_ALIGN_CENTER);
        draw_text(&p, unit, x_unit + 4, y + 4 * scale, col_unit - 8, cell_size, 0,
                  C_TEXT, PANGO_ALIGN_LEFT);
        if (show_line_discount) {
            char pct[48];
            hl_format_percent_bps(pct, sizeof pct, l->discount_bps);
            draw_text(&p, pct, x_disc + 2, y + 4 * scale, col_disc - 4,
                      thermal ? 8 : cell_size, 0, C_TEXT,
                      PANGO_ALIGN_CENTER);
        }
        draw_text(&p, tot, x_total + 4, y + 4 * scale, col_total - 8, cell_size, 0,
                  C_TEXT, PANGO_ALIGN_LEFT);
        y += row_h;
        hline(&p, margin, y, cw, C_BORDER);
    }
    #undef TABLE_HEADER
    y += 14 * scale;

    /* Totals block; move to a fresh page if it would overflow. */
    int total_rows = 3 + (d.discount > 0) + (d.tax > 0) +
                     (d.item_discount > 0 ? 2 : 0);
    if (!thermal && y + total_rows * row_h + 90 * scale > H - margin * 1.6) {
        new_page(&p);
        y = margin;
    }
    typedef struct { const char *label; hl_money value; int bold; Color color; } TotalRow;
    TotalRow rows[8];
    int nr = 0;
    if (d.item_discount > 0) {
        rows[nr++] = (TotalRow){thermal ? "جمع اقلام"
                                        : "جمع اقلام (بدون تخفیف قلم)",
                                subtotal + d.item_discount, 0, C_TEXT};
        rows[nr++] = (TotalRow){thermal ? "تخفیف اقلام"
                                        : "مجموع تخفیف اقلام",
                                d.item_discount, 0, C_TEXT};
        rows[nr++] = (TotalRow){thermal ? "پس از تخفیف اقلام"
                                        : "جمع پس از تخفیف اقلام",
                                subtotal, 0, C_TEXT};
    } else {
        rows[nr++] = (TotalRow){"جمع اقلام", subtotal, 0, C_TEXT};
    }
    char discount_label[96];
    {
        char pct[48];
        hl_format_percent_bps(pct, sizeof pct, d.discount_bps);
        snprintf(discount_label, sizeof discount_label, "تخفیف کل %s", pct);
    }
    if (d.discount > 0) rows[nr++] = (TotalRow){discount_label, d.discount, 0, C_TEXT};
    if (d.tax > 0) rows[nr++] = (TotalRow){"مالیات", d.tax, 0, C_TEXT};
    rows[nr++] = (TotalRow){"مبلغ نهایی", d.total, 1, C_ACCENT};
    rows[nr++] = (TotalRow){"پرداخت‌شده", d.paid, 0, C_TEXT};
    rows[nr++] = (TotalRow){"مانده", d.total - d.paid, 0, C_TEXT};
    for (int i = 0; i < nr; i++) {
        char val[96];
        hl_format_money(val, sizeof val, rows[i].value);
        if (rows[i].bold)
            snprintf(buf, sizeof buf, "%s %s", val, d.currency);
        else
            snprintf(buf, sizeof buf, "%s", val);
        draw_text(&p, rows[i].label, margin + cw * 0.45, y, cw * 0.55,
                  rows[i].bold ? (thermal ? 12 : 14) : (thermal ? 10 : 12),
                  rows[i].bold, rows[i].color, PANGO_ALIGN_RIGHT);
        draw_text(&p, buf, margin, y, cw * (thermal ? 0.48 : 0.42),
                  rows[i].bold ? (thermal ? 12 : 15) : (thermal ? 10 : 12),
                  rows[i].bold, rows[i].color, PANGO_ALIGN_LEFT);
        y += row_h;
        if (i + 1 < nr) hline(&p, margin, y - 4 * scale, cw, C_BORDER);
    }
    if (d.note[0]) {
        y += 8 * scale;
        snprintf(buf, sizeof buf, "توضیحات: %s", d.note);
        y += draw_text(&p, buf, margin, y, cw, 11, 0, C_MUTED,
                       PANGO_ALIGN_RIGHT) + 6;
    }
    y += 26 * scale;
    if (!thermal && y + 30 * scale > H - margin * 1.6) { new_page(&p); y = margin + 10; }
    draw_text(&p, "مهر و امضا فروشنده", margin + cw * 0.55, y, cw * 0.45, 11, 0,
              C_MUTED, PANGO_ALIGN_RIGHT);
    draw_text(&p, "امضا خریدار", margin, y, cw * 0.45, 11, 0,
              C_MUTED, PANGO_ALIGN_LEFT);

    footer(&p);
    cairo_show_page(p.cr);
    cairo_destroy(p.cr);
    cairo_surface_finish(surface);
    cairo_status_t st = cairo_surface_status(surface);
    cairo_surface_destroy(surface);
    free(d.lines);
    if (st != CAIRO_STATUS_SUCCESS)
        return hl_fail(db, HL_ERR, "PDF rendering failed");
    return HL_OK;
}

/* ---- Report PDF: same branding/font machinery as invoice PDF. ---- */
int hl_export_report_pdf(hl_db *db, const char *route_id, const char *title,
                         const char *const *headers, int nheaders,
                         const char *from_iso, const char *to_iso,
                         const char *path) {
    if (!path || !*path)
        return hl_fail(db, HL_ERR_VALIDATION, "empty PDF path");
    hl_table t;
    int rc = hl_report_table(db, route_id, from_iso, to_iso, &t);
    if (rc != HL_OK) return rc;
    if (!register_vazirmatn()) {
        hl_table_free(&t);
        return hl_fail(db, HL_ERR,
            "Vazirmatn font not found (set HELIUM_FONT_DIR)");
    }
    char business[256] = "";
    if (hl_get_setting(db, "business_name", business, sizeof business) != HL_OK ||
        !business[0]) {
        sqlite3_stmt *st = hl_prep(db, "SELECT name FROM businesses ORDER BY id LIMIT 1");
        if (st) {
            if (sqlite3_step(st) == SQLITE_ROW)
                col_text(st, 0, business, sizeof business);
            sqlite3_finalize(st);
        }
    }
    int landscape = t.cols > 4;
    double W = landscape ? 841.89 : 595.28;
    double H = landscape ? 595.28 : 841.89;
    double margin = 42, scale = 1.0;
    cairo_surface_t *surface = cairo_pdf_surface_create(path, W, H);
    if (cairo_surface_status(surface) != CAIRO_STATUS_SUCCESS) {
        cairo_surface_destroy(surface);
        hl_table_free(&t);
        return hl_fail(db, HL_ERR, "cannot create PDF file");
    }
    const char *report_title = title && *title ? title : "گزارش";
    cairo_pdf_surface_set_metadata(surface, CAIRO_PDF_METADATA_TITLE, report_title);
    cairo_pdf_surface_set_metadata(surface, CAIRO_PDF_METADATA_CREATOR, "Helium");
    Pdf p = {.cr = cairo_create(surface), .W = W, .H = H,
             .margin = margin, .scale = scale, .page = 1};
    double cw = W - 2 * margin, right = W - margin, y = margin;
    char buf[768];

    /* Header: logo + Helium · هلیوم + business (right, RTL),
     * generated date on the left. */
    cairo_surface_t *logo_img = helium_logo_surface();
    double logo_w = 150, logo_h = logo_w * 166.0 / 640.0 + 14;
    draw_logo(&p, logo_img, right - logo_w, y, logo_w, logo_h);
    if (logo_img) cairo_surface_destroy(logo_img);
    double title_w = cw - logo_w - 12 - cw * 0.28;
    double tx = right - logo_w - 12 - title_w;
    draw_text(&p, report_title, tx, y - 2, title_w, 19, 1, C_TEXT,
              PANGO_ALIGN_RIGHT);
    draw_text(&p, business[0] ? business : "کسب‌وکار", tx, y + 27, title_w,
              13, 1, C_TEXT, PANGO_ALIGN_RIGHT);
    {
        double bw = text_width(&p, "Helium · هلیوم", 11, 0);
        draw_text(&p, "Helium · هلیوم", right - logo_w - 12 - bw, y + 45,
                  bw + 2, 11, 0, C_ACCENT, PANGO_ALIGN_LEFT);
    }
    {
        time_t now = time(NULL);
        struct tm tmv;
        char iso[32] = "", fa[64] = "";
        hl_plat_localtime(&now, &tmv);
        snprintf(iso, sizeof iso, "%04d-%02d-%02d",
                 tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday);
        hl_fmt_date_fa(fa, sizeof fa, iso);
        snprintf(buf, sizeof buf, "تاریخ تهیه: %s", fa);
        draw_text(&p, buf, margin, y, cw * 0.28, 11, 0, C_MUTED,
                  PANGO_ALIGN_LEFT);
    }
    y += logo_h + 12;
    hline(&p, margin, y, cw, C_BORDER);
    y += 10;

    /* Selected range in Jalali. Snapshot reports are as-of end date. */
    {
        const char *from = from_iso ? from_iso : "";
        const char *to = to_iso ? to_iso : "";
        char from_fa[64] = "", to_fa[64] = "";
        if (from[0]) hl_fmt_date_fa(from_fa, sizeof from_fa, from);
        if (to[0]) hl_fmt_date_fa(to_fa, sizeof to_fa, to);
        if (hl_report_is_snapshot(route_id)) {
            if (to[0]) snprintf(buf, sizeof buf, "وضعیت تا تاریخ %s", to_fa);
            else snprintf(buf, sizeof buf, "همه دوره‌ها (آخرین وضعیت)");
        } else if (from[0] && to[0])
            snprintf(buf, sizeof buf, "بازه: از %s تا %s", from_fa, to_fa);
        else if (from[0])
            snprintf(buf, sizeof buf, "بازه: از %s به بعد", from_fa);
        else if (to[0])
            snprintf(buf, sizeof buf, "بازه: تا %s", to_fa);
        else
            snprintf(buf, sizeof buf, "همه دوره‌ها");
        y += draw_text(&p, buf, margin, y, cw, 12, 0, C_MUTED,
                       PANGO_ALIGN_RIGHT) + 10;
    }

    /* Table, RTL: first column rightmost, wider than the rest. */
    int cols = t.cols > 0 ? t.cols : 1;
    double weights[16];
    double wsum = 0;
    for (int c = 0; c < cols && c < 16; c++) {
        weights[c] = c == 0 && cols > 2 ? 1.6 : 1.0;
        wsum += weights[c];
    }
    double col_x[16], col_w[16];
    {
        double x = right;
        for (int c = 0; c < cols && c < 16; c++) {
            col_w[c] = cw * weights[c] / wsum;
            x -= col_w[c];
            col_x[c] = x;
        }
    }
    double row_h = 25;
    #define REPORT_HEADER() do { \
        cairo_set_source_rgb(p.cr, C_SOFT.r, C_SOFT.g, C_SOFT.b); \
        cairo_rectangle(p.cr, margin, y, cw, row_h); cairo_fill(p.cr); \
        for (int c = 0; c < cols && c < 16; c++) \
            draw_text(&p, headers && c < nheaders && headers[c] ? headers[c] : "", \
                      col_x[c] + 4, y + 4, col_w[c] - 8, 11, 1, C_MUTED, \
                      c == 0 ? PANGO_ALIGN_RIGHT : PANGO_ALIGN_CENTER); \
        y += row_h; \
    } while (0)
    REPORT_HEADER();
    if (t.rows == 0) {
        draw_text(&p, "داده‌ای در این بازه نیست.", margin, y + 4, cw, 12, 0,
                  C_MUTED, PANGO_ALIGN_CENTER);
        y += row_h;
        hline(&p, margin, y, cw, C_BORDER);
    }
    for (int r = 0; r < t.rows; r++) {
        if (y + row_h > H - margin * 1.6) {
            new_page(&p);
            y = margin;
            REPORT_HEADER();
        }
        for (int c = 0; c < cols && c < 16; c++)
            draw_text(&p, t.cells[r * t.cols + c], col_x[c] + 4, y + 4,
                      col_w[c] - 8, 11, 0, C_TEXT,
                      c == 0 ? PANGO_ALIGN_RIGHT : PANGO_ALIGN_CENTER);
        y += row_h;
        hline(&p, margin, y, cw, C_BORDER);
    }
    #undef REPORT_HEADER
    footer(&p);
    cairo_show_page(p.cr);
    cairo_destroy(p.cr);
    cairo_surface_finish(surface);
    cairo_status_t st = cairo_surface_status(surface);
    cairo_surface_destroy(surface);
    hl_table_free(&t);
    if (st != CAIRO_STATUS_SUCCESS)
        return hl_fail(db, HL_ERR, "PDF rendering failed");
    return HL_OK;
}
#endif
