/* Invoice-editor line list logic (pure, unit-tested in tests/test_lines.c).
 *
 * Invariant: a product appears at most once. Adding a product that is
 * already present increases that line's quantity instead of creating a
 * duplicate row; the existing line's unit price and per-item discount
 * percent are kept (quantity merge only). Removing a line removes
 * exactly that index. Changing a line to a new product resets its
 * discount to 0. */
#ifndef HELIUM_INVOICE_LINES_H
#define HELIUM_INVOICE_LINES_H
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    int64_t product_id;
    int product_index; /* index into the product list, for display */
    char qty[32];      /* whole units, as typed (Latin/Persian digits) */
    char price[32];    /* unit price, as typed */
    char discount[32]; /* per-item discount percent, as typed */
} HlEditorLine;

/* Parse a whole-number quantity: Latin/Persian/Arabic digits, separators
 * ignored. Returns 0 on success. */
static inline int hl_editor_parse_qty(const char *text, int64_t *out) {
    if (!text || !out) return -1;
    int neg = 0, any = 0;
    int64_t v = 0;
    for (const unsigned char *p = (const unsigned char *)text; *p;) {
        unsigned cp;
        int len;
        if (*p < 0x80) { cp = *p; len = 1; }
        else if ((*p & 0xE0) == 0xC0) { cp = *p & 0x1F; len = 2; }
        else if ((*p & 0xF0) == 0xE0) { cp = *p & 0x0F; len = 3; }
        else { cp = *p & 0x07; len = 4; }
        for (int i = 1; i < len && p[i]; i++) cp = (cp << 6) | (p[i] & 0x3F);
        p += len;
        int d = -1;
        if (cp >= '0' && cp <= '9') d = (int)(cp - '0');
        else if (cp >= 0x06F0 && cp <= 0x06F9) d = (int)(cp - 0x06F0);
        else if (cp >= 0x0660 && cp <= 0x0669) d = (int)(cp - 0x0660);
        else if (cp == '-') neg = 1;
        else if (cp == '.') break;
        if (d >= 0) { v = v * 10 + d; any = 1; }
    }
    if (!any) return -1;
    *out = neg ? -v : v;
    return 0;
}

static inline int hl_editor_line_find(const HlEditorLine *lines, int count,
                                      int64_t product_id) {
    if (!product_id) return -1;
    for (int i = 0; i < count; i++)
        if (lines[i].product_id == product_id) return i;
    return -1;
}

/* Add add_qty of a product. Merges into the existing line (keeping its
 * price) when the product is already present; otherwise appends a new
 * line with the given price. Returns the line index, or -1 if full. */
static inline int hl_editor_line_add(HlEditorLine *lines, int *count, int cap,
                                     int64_t product_id, int product_index,
                                     int64_t add_qty, const char *price) {
    int existing = hl_editor_line_find(lines, *count, product_id);
    if (existing >= 0) {
        int64_t q = 0;
        hl_editor_parse_qty(lines[existing].qty, &q);
        snprintf(lines[existing].qty, sizeof lines[existing].qty, "%lld",
                 (long long)(q + add_qty));
        return existing;
    }
    if (*count >= cap) return -1;
    int i = (*count)++;
    lines[i].product_id = product_id;
    lines[i].product_index = product_index;
    snprintf(lines[i].qty, sizeof lines[i].qty, "%lld", (long long)add_qty);
    snprintf(lines[i].price, sizeof lines[i].price, "%s", price ? price : "0");
    snprintf(lines[i].discount, sizeof lines[i].discount, "0");
    return i;
}

/* Remove exactly the line at index (never other lines, even ones with the
 * same product/name). Returns 0 on success. */
static inline int hl_editor_line_remove(HlEditorLine *lines, int *count,
                                        int index) {
    if (index < 0 || index >= *count) return -1;
    for (int k = index; k + 1 < *count; k++) lines[k] = lines[k + 1];
    (*count)--;
    return 0;
}

/* Change the product of the line at index. If another line already holds
 * that product, this line's quantity merges into it (keeping that line's
 * price) and this line is removed. Returns the resulting line index. */
static inline int hl_editor_line_set_product(HlEditorLine *lines, int *count,
                                             int index, int64_t product_id,
                                             int product_index,
                                             const char *price) {
    if (index < 0 || index >= *count) return -1;
    int other = hl_editor_line_find(lines, *count, product_id);
    if (other >= 0 && other != index) {
        int64_t q = 0, add = 0;
        hl_editor_parse_qty(lines[other].qty, &q);
        hl_editor_parse_qty(lines[index].qty, &add);
        snprintf(lines[other].qty, sizeof lines[other].qty, "%lld",
                 (long long)(q + add));
        hl_editor_line_remove(lines, count, index);
        return other > index ? other - 1 : other;
    }
    lines[index].product_id = product_id;
    lines[index].product_index = product_index;
    if (price) snprintf(lines[index].price, sizeof lines[index].price, "%s", price);
    snprintf(lines[index].discount, sizeof lines[index].discount, "0");
    return index;
}
#endif
