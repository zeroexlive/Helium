/* Responsive layout: breakpoints from *effective* width.
 *
 * Effective width = viewport width / zoom factor, so 1024px at 200%
 * zoom (512 effective) gets the small layout and 1920px at 50%
 * (3840 effective) gets the wide one. All layout decisions in the UI
 * derive from this single classification:
 *
 *   small    effective < 760    drawer navigation (hamburger), stacked
 *                               header/forms/cards, 3 table columns
 *   compact  effective < 1024   icons-only sidebar, stacked panels,
 *                               4 table columns
 *   medium   effective < 1280   narrowed expanded sidebar, 5 columns
 *   wide     effective >= 1280  full sidebar, all columns
 *
 * Table columns have a per-route priority rank (0 = most important).
 * Narrower breakpoints show only the highest-priority columns; the
 * UI says so explicitly and row details / CSV export still carry
 * every column, so nothing is silently truncated away.
 */
#ifndef HELIUM_RESPONSIVE_H
#define HELIUM_RESPONSIVE_H

#include <string.h>

typedef enum {
    HL_BP_SMALL = 0,
    HL_BP_COMPACT,
    HL_BP_MEDIUM,
    HL_BP_WIDE
} HlBreakpoint;

#define HL_BP_SMALL_MAX 760.0f
#define HL_BP_COMPACT_MAX 1024.0f
#define HL_BP_MEDIUM_MAX 1280.0f

/* Minimum window the shell is designed and verified for. */
#define HL_MIN_WINDOW_W 720
#define HL_MIN_WINDOW_H 520

static inline float hl_effective_width(float viewport_w, int zoom_percent) {
    if (viewport_w <= 0) return 0;
    if (zoom_percent < 50) zoom_percent = 50;
    if (zoom_percent > 200) zoom_percent = 200;
    return viewport_w * 100.0f / (float)zoom_percent;
}
static inline HlBreakpoint hl_breakpoint_for(float viewport_w,
                                             int zoom_percent) {
    float eff = hl_effective_width(viewport_w, zoom_percent);
    if (eff <= 0) return HL_BP_WIDE; /* unknown viewport: assume roomy */
    if (eff < HL_BP_SMALL_MAX) return HL_BP_SMALL;
    if (eff < HL_BP_COMPACT_MAX) return HL_BP_COMPACT;
    if (eff < HL_BP_MEDIUM_MAX) return HL_BP_MEDIUM;
    return HL_BP_WIDE;
}
static inline const char *hl_breakpoint_name(HlBreakpoint bp) {
    switch (bp) {
    case HL_BP_SMALL: return "small";
    case HL_BP_COMPACT: return "compact";
    case HL_BP_MEDIUM: return "medium";
    default: return "wide";
    }
}

/* Sidebar presentation per breakpoint. */
typedef enum {
    HL_NAV_DRAWER = 0, /* hidden; hamburger opens an overlay sheet */
    HL_NAV_ICONS,      /* icons-only rail */
    HL_NAV_EXPANDED    /* labels, width capped at medium */
} HlNavMode;
static inline HlNavMode hl_nav_mode(HlBreakpoint bp, int user_collapsed) {
    if (bp == HL_BP_SMALL) return HL_NAV_DRAWER;
    if (bp == HL_BP_COMPACT || user_collapsed) return HL_NAV_ICONS;
    return HL_NAV_EXPANDED;
}

/* Page padding (effective px) and card padding per breakpoint. */
static inline float hl_page_pad(HlBreakpoint bp) {
    return bp == HL_BP_SMALL ? 12 : bp == HL_BP_COMPACT ? 16 :
           bp == HL_BP_MEDIUM ? 24 : 32;
}
static inline float hl_card_pad(HlBreakpoint bp) {
    return bp == HL_BP_SMALL ? 12 : bp == HL_BP_COMPACT ? 16 : 20;
}

/* Dialog width: preferred, but never wider than the viewport. */
static inline float hl_dialog_width(float preferred, float viewport_w) {
    float cap = viewport_w > 0 ? viewport_w - 32 : preferred;
    if (cap < 260) cap = 260;
    return preferred < cap ? preferred : cap;
}

/* How many columns of an auto-fit grid fit in effective content
 * width, between 1 and max_cols. Mirrors the CUI grid behaviour so
 * tests can pin the intended counts. */
static inline int hl_grid_columns(float eff_content_w, float min_col_w,
                                  float gap, int max_cols) {
    if (max_cols < 1) max_cols = 1;
    if (eff_content_w <= 0 || min_col_w <= 0) return max_cols;
    int n = (int)((eff_content_w + gap) / (min_col_w + gap));
    if (n < 1) n = 1;
    if (n > max_cols) n = max_cols;
    return n;
}

/* Maximum data columns shown per breakpoint (actions always shown). */
static inline int hl_table_max_cols(HlBreakpoint bp) {
    return bp == HL_BP_SMALL ? 3 : bp == HL_BP_COMPACT ? 4 :
           bp == HL_BP_MEDIUM ? 5 : 6;
}

/* Priority rank of a table column (0 = keep first). Route-specific
 * where the natural column order is not the importance order;
 * identity/key columns (number, name, amount, status) win. */
static inline int hl_col_priority(const char *route, int col) {
    static const struct { const char *route; int rank[6]; } P[] = {
        /* شماره سند، تاریخ، طرف حساب، مبلغ، مانده، وضعیت */
        {"sales",     {0, 4, 1, 2, 5, 3}},
        {"purchases", {0, 4, 1, 2, 5, 3}},
        {"returns",   {0, 4, 1, 2, 5, 3}},
        /* کد، نام شخص، شماره تماس، نوع، مانده حساب، وضعیت */
        {"contacts",  {3, 0, 5, 4, 1, 2}},
        /* کد کالا، بارکد، نام کالا، واحد، موجودی، قیمت فروش، وضعیت
         * (7 columns: rank array holds the first 6; col 6 handled
         * below) */
        {"products",  {3, 4, 0, 6, 1, 2}},
        /* کالا، انبار، موجودی، حداقل، بهای واحد، ارزش موجودی */
        {"inventory", {0, 4, 1, 5, 3, 2}},
        /* کد، نام انبار، نوع، تعداد اقلام، وضعیت */
        {"warehouses", {2, 0, 4, 3, 1, 5}},
        /* تاریخ، سند، ورود، خروج، مانده، بهای واحد */
        {"stock-ledger", {4, 0, 2, 3, 1, 5}},
        /* شماره، تاریخ، شخص، نوع، مبلغ، حساب */
        {"payments",  {0, 4, 1, 3, 2, 5}},
        /* نام حساب، نوع، موجودی، وضعیت */
        {"cash",      {0, 3, 1, 2, 4, 5}},
        /* تاریخ، شرح، نوع، مبلغ، حساب */
        {"expenses",  {3, 0, 4, 1, 2, 5}},
        /* شماره، شخص، نوع، سررسید، مبلغ، وضعیت */
        {"cheques",   {0, 1, 5, 4, 2, 3}},
        /* کد، نام حساب، گروه، ماهیت */
        {"accounts",  {0, 1, 3, 2, 4, 5}},
        /* شماره، تاریخ، شرح، بدهکار، بستانکار، وضعیت */
        {"journal",   {0, 4, 1, 2, 3, 5}},
        /* نام فایل، تاریخ، حجم، وضعیت */
        {"backup",    {0, 2, 3, 1, 4, 5}},
        /* زمان، کاربر، سند، عملیات، دلیل */
        {"audit",     {3, 4, 0, 1, 2, 5}},
        /* تاریخ، سند، شرح، بدهکار، بستانکار، مانده (contact ledger) */
        {"contact",   {4, 0, 3, 1, 2, 5}},
        /* شماره سند، تاریخ، نوع، مبلغ، وضعیت (contact documents) */
        {"contact-docs", {0, 3, 4, 1, 2, 5}},
        /* کد حساب، حساب، بدهکار، بستانکار، شخص، حساب نقدی */
        {"journal-detail", {3, 0, 1, 2, 4, 5}},
        /* کالا، تعداد، قیمت واحد، تخفیف ٪، مبلغ تخفیف، جمع خالص */
        {"doc-lines", {0, 1, 5, 3, 2, 4}},
        /* تاریخ، حساب، بدهکار، بستانکار */
        {"report-ledger", {3, 0, 1, 2, 4, 5}},
    };
    if (col < 0) return 99;
    if (route && !strcmp(route, "products") && col == 6) return 5;
    if (col > 5) return col;
    if (route) {
        for (size_t i = 0; i < sizeof P / sizeof P[0]; i++)
            if (!strcmp(route, P[i].route)) return P[i].rank[col];
    }
    return col; /* default: natural order is the priority order */
}
static inline int hl_col_visible(const char *route, int col, int ncols,
                                 HlBreakpoint bp) {
    if (col < 0 || col >= ncols) return 0;
    if (ncols <= hl_table_max_cols(bp)) return 1;
    return hl_col_priority(route, col) < hl_table_max_cols(bp);
}
static inline int hl_visible_col_count(const char *route, int ncols,
                                       HlBreakpoint bp) {
    int n = 0;
    for (int c = 0; c < ncols; c++)
        if (hl_col_visible(route, c, ncols, bp)) n++;
    return n;
}

#endif
