/* UTF-8 logical-order text editing helpers for the custom RTL field.
 * Buffers always store logical order; CUI shaping handles visual order
 * when drawing. A "cluster" is a base codepoint plus following combining
 * marks (Arabic diacritics), so backspace never orphans a diacritic and
 * never splits a UTF-8 sequence. ZWNJ is its own cluster. */
#ifndef HL_TEXT_EDIT_H
#define HL_TEXT_EDIT_H
#include <stddef.h>
#include <string.h>

static inline unsigned hl_utf8_decode(const char *s, size_t len, size_t pos,
                                      size_t *adv) {
    if (pos >= len) { *adv = 0; return 0; }
    unsigned char c = (unsigned char)s[pos];
    unsigned cp; size_t n;
    if (c < 0x80) { cp = c; n = 1; }
    else if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; n = 2; }
    else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; n = 3; }
    else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; n = 4; }
    else { *adv = 1; return 0xFFFD; }
    if (pos + n > len) { *adv = 1; return 0xFFFD; }
    for (size_t i = 1; i < n; i++) {
        unsigned char cc = (unsigned char)s[pos + i];
        if ((cc & 0xC0) != 0x80) { *adv = 1; return 0xFFFD; }
        cp = (cp << 6) | (cc & 0x3F);
    }
    *adv = n;
    return cp;
}
static inline int hl_cp_is_combining(unsigned cp) {
    return (cp >= 0x064B && cp <= 0x0652) || cp == 0x0670 ||
           (cp >= 0x0610 && cp <= 0x061A) || (cp >= 0x064B && cp <= 0x065F) ||
           cp == 0x06D6 || cp == 0x06DC || cp == 0x06DF || cp == 0x06E1 ||
           cp == 0x06E8 || cp == 0x06EA || cp == 0x06ED;
}
/* Offset of the cluster starting at or after pos (pos itself if aligned). */
static inline size_t hl_utf8_next_cluster(const char *s, size_t pos) {
    size_t len = strlen(s);
    if (pos >= len) return len;
    size_t adv;
    hl_utf8_decode(s, len, pos, &adv);
    pos += adv ? adv : 1;
    while (pos < len) {
        unsigned cp = hl_utf8_decode(s, len, pos, &adv);
        if (!hl_cp_is_combining(cp)) break;
        pos += adv ? adv : 1;
    }
    return pos;
}
/* Offset of the start of the cluster before pos. */
static inline size_t hl_utf8_prev_cluster(const char *s, size_t pos) {
    size_t len = strlen(s);
    if (pos > len) pos = len;
    if (pos == 0) return 0;
    size_t p = 0, prev = 0;
    while (p < pos) {
        prev = p;
        p = hl_utf8_next_cluster(s, p);
        if (p <= prev) break;
    }
    return prev;
}
/* Insert text at *cursor; returns 1 if inserted (fits). Cursor advances. */
static inline int hl_text_insert(char *buf, size_t cap, size_t *cursor,
                                 const char *text) {
    size_t len = strlen(buf), tlen = strlen(text);
    if (*cursor > len) *cursor = len;
    if (len + tlen + 1 > cap) return 0;
    memmove(buf + *cursor + tlen, buf + *cursor, len - *cursor + 1);
    memcpy(buf + *cursor, text, tlen);
    *cursor += tlen;
    return 1;
}
static inline void hl_text_delete_range(char *buf, size_t *cursor,
                                        size_t from, size_t to) {
    size_t len = strlen(buf);
    if (from > len) from = len;
    if (to > len) to = len;
    if (from >= to) return;
    memmove(buf + from, buf + to, len - to + 1);
    *cursor = from;
}
/* Backspace: delete cluster before cursor. Returns 1 if deleted. */
static inline int hl_text_backspace(char *buf, size_t *cursor) {
    if (*cursor == 0) return 0;
    size_t from = hl_utf8_prev_cluster(buf, *cursor);
    hl_text_delete_range(buf, cursor, from, *cursor);
    return 1;
}
/* Delete: remove cluster at cursor. Returns 1 if deleted. */
static inline int hl_text_delete(char *buf, size_t *cursor) {
    size_t len = strlen(buf);
    if (*cursor >= len) return 0;
    size_t to = hl_utf8_next_cluster(buf, *cursor);
    size_t cur = *cursor;
    hl_text_delete_range(buf, cursor, cur, to);
    *cursor = cur;
    return 1;
}
#endif
