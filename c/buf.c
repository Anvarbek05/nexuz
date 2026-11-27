#include "buf.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void buf_init(Buf *b) { b->data = NULL; b->len = b->cap = 0; b->failed = 0; }

void buf_free(Buf *b) { free(b->data); buf_init(b); }

static int grow(Buf *b, size_t extra) {
    if (b->failed) return 0;
    if (extra > BUF_LIMIT || b->len > BUF_LIMIT - extra) { b->failed = 1; return 0; }
    size_t need = b->len + extra;
    if (need <= b->cap) return 1;
    size_t cap = b->cap ? b->cap : 256;
    while (cap < need) cap *= 2;                       /* cannot overflow: need <= 256 MB */
    unsigned char *p = realloc(b->data, cap);
    if (!p) { b->failed = 1; return 0; }
    b->data = p; b->cap = cap;
    return 1;
}

void buf_put(Buf *b, const void *p, size_t n) {
    if (n == 0 || !grow(b, n)) return;
    memcpy(b->data + b->len, p, n);
    b->len += n;
}

void buf_puts(Buf *b, const char *s) { buf_put(b, s, strlen(s)); }

void buf_putc(Buf *b, int c) { unsigned char ch = (unsigned char)c; buf_put(b, &ch, 1); }

void buf_printf(Buf *b, const char *fmt, ...) {
    char tmp[512];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(tmp, sizeof tmp, fmt, ap);
    va_end(ap);
    if (n < 0 || (size_t)n >= sizeof tmp) { b->failed = 1; return; }   /* we only print short fixed things */
    buf_put(b, tmp, (size_t)n);
}
