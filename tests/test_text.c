#include "../src/ui/text_edit.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    /* Persian word: logical order preserved, clusters are whole letters. */
    char buf[128] = "کتاب فارسی";
    size_t len = strlen(buf);
    size_t cur = len;
    assert(hl_text_backspace(buf, &cur) == 1);      /* removes ی */
    assert(strcmp(buf, "کتاب فارس") == 0 && cur == strlen(buf));
    assert(hl_utf8_prev_cluster(buf, strlen(buf)) < strlen(buf));

    /* ZWNJ word می‌خواهم: backspace steps letter by letter, never splits
     * a UTF-8 sequence; buffer stays valid logical order. */
    char z[128] = "می‌خواهم";
    cur = strlen(z);
    int steps = 0;
    while (hl_text_backspace(z, &cur)) {
        steps++;
        assert(cur == strlen(z));
        assert(steps < 32);
    }
    assert(z[0] == 0 && steps >= 7);

    /* Combining diacritic joins its base cluster. */
    char d[64] = "بَ"; /* beh + fatha */
    assert(hl_utf8_next_cluster(d, 0) == strlen(d));
    cur = strlen(d);
    assert(hl_text_backspace(d, &cur) == 1 && d[0] == 0);

    /* Insert at cursor in mixed Persian/Latin/digits. */
    char m[128] = "متن HDMI ۲۵۰";
    cur = strlen("متن ");
    assert(hl_text_insert(m, sizeof m, &cur, "USB ") == 1);
    assert(strcmp(m, "متن USB HDMI ۲۵۰") == 0);
    /* Delete forward removes one cluster. */
    cur = 0;
    assert(hl_text_delete(m, &cur) == 1);
    assert(strncmp(m, "تن", strlen("تن")) == 0);

    /* Capacity guard. */
    char small[8] = "متن";
    cur = strlen(small);
    assert(hl_text_insert(small, sizeof small, &cur, "فارسی") == 0);
    assert(strcmp(small, "متن") == 0);

    printf("text edit helpers ok\n");
    return 0;
}
