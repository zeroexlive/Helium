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
#else
#include <cairo.h>
#include <cairo-pdf.h>
#include <pango/pangocairo.h>
#include <fontconfig/fontconfig.h>
#include <math.h>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

typedef struct {
    char name[256], unit[64];
    hl_qty qty_milli;
    hl_money unit_price, line_total;
} PdfLine;

typedef struct {
    int kind;
    char number[64], status[32], date[32], due_date[32], note[512];
    char contact_name[256], contact_code[64], contact_phone[64];
    char warehouse[128], business[256], currency[64];
    hl_money total, discount, tax, paid;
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
        "d.total,d.discount,d.tax,d.note,"
        "COALESCE(c.name,''),COALESCE(c.code,''),"
        "COALESCE(NULLIF(c.mobile,''),COALESCE(c.phone,'')),"
        "COALESCE(w.name,''),"
        "COALESCE((SELECT SUM(amount) FROM payment_allocations "
        "          WHERE document_id=d.id),0) "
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
    d->tax = sqlite3_column_int64(st, 7);
    col_text(st, 8, d->note, sizeof d->note);
    col_text(st, 9, d->contact_name, sizeof d->contact_name);
    col_text(st, 10, d->contact_code, sizeof d->contact_code);
    col_text(st, 11, d->contact_phone, sizeof d->contact_phone);
    col_text(st, 12, d->warehouse, sizeof d->warehouse);
    d->paid = sqlite3_column_int64(st, 13);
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
        "SELECT p.name,p.unit,l.qty_milli,l.unit_price,l.line_total "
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
    }
    sqlite3_finalize(st);
    return HL_OK;
}

/* Register Vazirmatn TTFs with fontconfig so Pango finds the family and
 * Cairo embeds (subsets) it into the PDF. Search mirrors the UI font
 * search: $HELIUM_FONT_DIR, ./assets/fonts, installed share dir, build
 * font dir, system dirs. */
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
    static const char *files[] = {"Vazirmatn-Regular.ttf",
                                  "Vazirmatn-Medium.ttf",
                                  "Vazirmatn-Bold.ttf", NULL};
    FcInit();
    for (int i = 0; i < 9; i++) {
        if (!dirs[i] || !dirs[i][0]) continue;
        for (int f = 0; files[f]; f++) {
            char path[1200];
            snprintf(path, sizeof path, "%s/%s", dirs[i], files[f]);
            if (FcConfigAppFontAddFile(NULL, (const FcChar8 *)path))
                found = 1;
        }
    }
    return found;
}

typedef struct { double r, g, b; } Color;
static const Color C_TEXT = {0x17 / 255.0, 0x2b / 255.0, 0x2b / 255.0};
static const Color C_MUTED = {0x64 / 255.0, 0x77 / 255.0, 0x78 / 255.0};
static const Color C_ACCENT = {0x08 / 255.0, 0x7f / 255.0, 0x70 / 255.0};
static const Color C_BORDER = {0xe2 / 255.0, 0xe8 / 255.0, 0xe7 / 255.0};
static const Color C_SOFT = {0xf0 / 255.0, 0xf4 / 255.0, 0xf4 / 255.0};
static const Color C_WHITE = {1, 1, 1};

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

static void hline(Pdf *p, double x, double y, double w, Color color) {
    cairo_set_source_rgb(p->cr, color.r, color.g, color.b);
    cairo_set_line_width(p->cr, 0.7);
    cairo_move_to(p->cr, x, y);
    cairo_line_to(p->cr, x + w, y);
    cairo_stroke(p->cr);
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
        H = 340 + d.nlines * 24 + 220; /* receipt-length page */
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

    /* Header: logo mark + title/business on the right, number/date left. */
    double logo = 40 * scale;
    cairo_set_source_rgb(p.cr, C_ACCENT.r, C_ACCENT.g, C_ACCENT.b);
    double lx = right - logo, ly = y;
    double r = 9 * scale;
    cairo_new_sub_path(p.cr);
    cairo_arc(p.cr, lx + logo - r, ly + r, r, -M_PI / 2, 0);
    cairo_arc(p.cr, lx + logo - r, ly + logo - r, r, 0, M_PI / 2);
    cairo_arc(p.cr, lx + r, ly + logo - r, r, M_PI / 2, M_PI);
    cairo_arc(p.cr, lx + r, ly + r, r, M_PI, 3 * M_PI / 2);
    cairo_close_path(p.cr);
    cairo_fill(p.cr);
    cairo_set_source_rgb(p.cr, C_WHITE.r, C_WHITE.g, C_WHITE.b);
    cairo_rectangle(p.cr, lx + logo * 0.22, ly + logo * 0.22,
                    logo * 0.17, logo * 0.56);
    cairo_rectangle(p.cr, lx + logo * 0.52, ly + logo * 0.22,
                    logo * 0.26, logo * 0.24);
    cairo_rectangle(p.cr, lx + logo * 0.52, ly + logo * 0.54,
                    logo * 0.26, logo * 0.24);
    cairo_fill(p.cr);

    double title_w = cw * 0.55;
    draw_text(&p, kind_title(d.kind), right - logo - 12 - title_w, y - 2,
              title_w, 20, 1, C_TEXT, PANGO_ALIGN_RIGHT);
    draw_text(&p, d.business[0] ? d.business : "کسب‌وکار",
              right - logo - 12 - title_w, y + 28 * scale,
              title_w, 11, 0, C_MUTED, PANGO_ALIGN_RIGHT);
    char buf[768], date_fa[64];
    hl_fmt_date_fa(date_fa, sizeof date_fa, d.date);
    snprintf(buf, sizeof buf, "شماره: %s", d.number);
    draw_text(&p, buf, margin, y, cw * 0.34, 11, 0, C_TEXT, PANGO_ALIGN_LEFT);
    snprintf(buf, sizeof buf, "تاریخ: %s", date_fa);
    draw_text(&p, buf, margin, y + 18 * scale, cw * 0.34, 11, 0, C_TEXT,
              PANGO_ALIGN_LEFT);
    y += logo + 14 * scale;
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

    /* Lines table, RTL columns: شرح | تعداد | قیمت واحد | جمع */
    double col_total = cw * 0.22, col_unit = cw * 0.20, col_qty = cw * 0.14;
    double col_desc = cw - col_total - col_unit - col_qty;
    double x_desc = right - col_desc;
    double x_qty = x_desc - col_qty;
    double x_unit = x_qty - col_unit;
    double x_total = margin;
    double row_h = 26 * scale;
    /* table header (repeated on each new page) */
    #define TABLE_HEADER() do { \
        cairo_set_source_rgb(p.cr, C_SOFT.r, C_SOFT.g, C_SOFT.b); \
        cairo_rectangle(p.cr, margin, y, cw, row_h); cairo_fill(p.cr); \
        draw_text(&p, "شرح", x_desc + 4, y + 4 * scale, col_desc - 8, 11, 0, C_MUTED, PANGO_ALIGN_RIGHT); \
        draw_text(&p, "تعداد", x_qty + 2, y + 4 * scale, col_qty - 4, 11, 0, C_MUTED, PANGO_ALIGN_CENTER); \
        draw_text(&p, "قیمت واحد", x_unit + 4, y + 4 * scale, col_unit - 8, 11, 0, C_MUTED, PANGO_ALIGN_LEFT); \
        draw_text(&p, "جمع", x_total + 4, y + 4 * scale, col_total - 8, 11, 0, C_MUTED, PANGO_ALIGN_LEFT); \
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
        draw_text(&p, desc, x_desc + 4, y + 4 * scale, col_desc - 8, 12, 0,
                  C_TEXT, PANGO_ALIGN_RIGHT);
        draw_text(&p, qty, x_qty + 2, y + 4 * scale, col_qty - 4, 12, 0,
                  C_TEXT, PANGO_ALIGN_CENTER);
        draw_text(&p, unit, x_unit + 4, y + 4 * scale, col_unit - 8, 12, 0,
                  C_TEXT, PANGO_ALIGN_LEFT);
        draw_text(&p, tot, x_total + 4, y + 4 * scale, col_total - 8, 12, 0,
                  C_TEXT, PANGO_ALIGN_LEFT);
        y += row_h;
        hline(&p, margin, y, cw, C_BORDER);
    }
    #undef TABLE_HEADER
    y += 14 * scale;

    /* Totals block; move to a fresh page if it would overflow. */
    int total_rows = 3 + (d.discount > 0) + (d.tax > 0);
    if (!thermal && y + total_rows * row_h + 90 * scale > H - margin * 1.6) {
        new_page(&p);
        y = margin;
    }
    typedef struct { const char *label; hl_money value; int bold; Color color; } TotalRow;
    TotalRow rows[6];
    int nr = 0;
    rows[nr++] = (TotalRow){"جمع اقلام", subtotal, 0, C_TEXT};
    if (d.discount > 0) rows[nr++] = (TotalRow){"تخفیف", d.discount, 0, C_TEXT};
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
                  rows[i].bold ? 14 : 12, rows[i].bold, rows[i].color,
                  PANGO_ALIGN_RIGHT);
        draw_text(&p, buf, margin, y, cw * 0.42,
                  rows[i].bold ? 15 : 12, rows[i].bold, rows[i].color,
                  PANGO_ALIGN_LEFT);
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
#endif
