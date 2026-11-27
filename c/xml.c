#include "xml.h"

/* Decode one UTF-8 character at s[i]. Returns its length in bytes and stores the code point,
 * or returns 0 if the bytes are not valid UTF-8 (overlong forms, surrogates and values above U+10FFFF are invalid). */
static size_t decode(const unsigned char *s, size_t n, size_t i, unsigned long *cp) {
    unsigned char c = s[i];
    size_t need;
    unsigned long v, min;
    if (c < 0x80) { *cp = c; return 1; }
    if (c >= 0xC2 && c <= 0xDF) { need = 1; v = c & 0x1F; min = 0x80; }
    else if (c >= 0xE0 && c <= 0xEF) { need = 2; v = c & 0x0F; min = 0x800; }
    else if (c >= 0xF0 && c <= 0xF4) { need = 3; v = c & 0x07; min = 0x10000; }
    else return 0;
    if (n - i <= need) return 0;
    for (size_t k = 1; k <= need; k++) {
        if ((s[i + k] & 0xC0) != 0x80) return 0;
        v = (v << 6) | (s[i + k] & 0x3F);
    }
    if (v < min || v > 0x10FFFF || (v >= 0xD800 && v <= 0xDFFF)) return 0;
    *cp = v;
    return need + 1;
}

static int xml_legal(unsigned long cp) {
    return cp == 0x9 || cp == 0xA || cp == 0xD || (cp >= 0x20 && cp <= 0xD7FF) ||
           (cp >= 0xE000 && cp <= 0xFFFD) || (cp >= 0x10000 && cp <= 0x10FFFF);
}

void xml_text(Buf *out, const char *str, size_t n, int attr) {
    const unsigned char *s = (const unsigned char *)str;
    size_t i = 0;
    while (i < n) {
        unsigned long cp;
        size_t len = decode(s, n, i, &cp);
        if (len == 0) { buf_puts(out, "\xEF\xBF\xBD"); i++; continue; }   /* U+FFFD for one bad byte */
        if (xml_legal(cp)) {
            switch (cp) {
                case '&': buf_puts(out, "&amp;"); break;
                case '<': buf_puts(out, "&lt;"); break;
                case '>': buf_puts(out, "&gt;"); break;
                case '"': buf_puts(out, attr ? "&quot;" : "\""); break;
                default: buf_put(out, s + i, len);
            }
        }
        i += len;
    }
}

size_t utf8_chars(const char *str, size_t n) {
    size_t count = 0;
    for (size_t i = 0; i < n; i++)
        if (((unsigned char)str[i] & 0xC0) != 0x80) count++;
    return count;
}

size_t utf8_prefix(const char *str, size_t n, size_t chars) {
    size_t seen = 0, i = 0;
    for (; i < n; i++) {
        if (((unsigned char)str[i] & 0xC0) != 0x80) {
            if (seen == chars) break;
            seen++;
        }
    }
    return i;
}
