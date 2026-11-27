/* A growing byte buffer. If memory runs out (or the size limit is reached) the buffer remembers it in `failed`
 * and ignores further writes, so the caller can check once at the end instead of after every call. */
#ifndef NX_BUF_H
#define NX_BUF_H
#include <stddef.h>

#define BUF_LIMIT ((size_t)256 * 1024 * 1024)   /* nothing we build may grow beyond 256 MB */

typedef struct {
    unsigned char *data;
    size_t len, cap;
    int failed;
} Buf;

void buf_init(Buf *b);
void buf_free(Buf *b);
void buf_put(Buf *b, const void *p, size_t n);
void buf_puts(Buf *b, const char *s);
void buf_putc(Buf *b, int c);
void buf_printf(Buf *b, const char *fmt, ...);

#endif
