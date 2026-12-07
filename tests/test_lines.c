/* Invoice-editor line merge/remove logic (src/ui/invoice_lines.h). */
#include "../src/ui/invoice_lines.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    HlEditorLine lines[8];
    int count = 0;
    memset(lines, 0, sizeof lines);

    /* Adding the same product twice: one row, quantity 2. */
    assert(hl_editor_line_add(lines, &count, 8, 42, 0, 1, "320000") == 0);
    assert(hl_editor_line_add(lines, &count, 8, 42, 0, 1, "999999") == 0);
    assert(count == 1);
    assert(strcmp(lines[0].qty, "2") == 0);
    /* Merge keeps the existing unit price. */
    assert(strcmp(lines[0].price, "320000") == 0);
    /* New lines default to 0% item discount; merge preserves it. */
    assert(strcmp(lines[0].discount, "0") == 0);
    snprintf(lines[0].discount, sizeof lines[0].discount, "12.5");
    assert(hl_editor_line_add(lines, &count, 8, 42, 0, 1, "1") == 0);
    assert(strcmp(lines[0].discount, "12.5") == 0);
    assert(strcmp(lines[0].qty, "3") == 0);

    /* A different product appends; re-adding it merges by added quantity. */
    assert(hl_editor_line_add(lines, &count, 8, 7, 1, 3, "250000") == 1);
    assert(hl_editor_line_add(lines, &count, 8, 7, 1, 2, "250000") == 1);
    assert(count == 2);
    assert(strcmp(lines[1].qty, "5") == 0);

    /* Persian-digit quantity merges numerically. */
    snprintf(lines[1].qty, sizeof lines[1].qty, "۵");
    assert(hl_editor_line_add(lines, &count, 8, 7, 1, 1, "250000") == 1);
    assert(strcmp(lines[1].qty, "6") == 0);

    /* Removing one line removes exactly that line. */
    assert(hl_editor_line_remove(lines, &count, 0) == 0);
    assert(count == 1);
    assert(lines[0].product_id == 7);
    assert(hl_editor_line_remove(lines, &count, 5) == -1);
    assert(count == 1);

    /* Changing a line's product to one already present merges + removes. */
    count = 0;
    hl_editor_line_add(lines, &count, 8, 42, 0, 2, "320000");
    hl_editor_line_add(lines, &count, 8, 7, 1, 3, "250000");
    assert(hl_editor_line_set_product(lines, &count, 1, 42, 0, "111") == 0);
    assert(count == 1);
    assert(strcmp(lines[0].qty, "5") == 0);
    assert(strcmp(lines[0].price, "320000") == 0);
    /* Merging into an existing line keeps its item discount. */
    assert(strcmp(lines[0].discount, "0") == 0);

    /* Changing to a new product just replaces it. */
    hl_editor_line_add(lines, &count, 8, 9, 2, 1, "100");
    snprintf(lines[1].discount, sizeof lines[1].discount, "10");
    assert(hl_editor_line_set_product(lines, &count, 1, 11, 3, "200") == 1);
    /* Changing to a new product resets the item discount. */
    assert(strcmp(lines[1].discount, "0") == 0);
    assert(count == 2 && lines[1].product_id == 11);
    assert(strcmp(lines[1].price, "200") == 0);

    /* Full list rejects a new product but still merges an existing one. */
    HlEditorLine small[1];
    int scount = 0;
    memset(small, 0, sizeof small);
    assert(hl_editor_line_add(small, &scount, 1, 1, 0, 1, "10") == 0);
    assert(hl_editor_line_add(small, &scount, 1, 2, 1, 1, "10") == -1);
    assert(hl_editor_line_add(small, &scount, 1, 1, 0, 1, "10") == 0);
    assert(scount == 1 && strcmp(small[0].qty, "2") == 0);

    printf("lines ok\n");
    return 0;
}
