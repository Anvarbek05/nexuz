#include "zip.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "deflate.h"

#define DOS_TIME 0x0000u            /* 00:00:00 */
#define DOS_DATE 0x5C21u            /* 2026-01-01. A fixed date: the same input always gives the same file. */

static void put16(Buf *b, unsigned v) { buf_putc(b, (int)(v & 0xFF)); buf_putc(b, (int)((v >> 8) & 0xFF)); }
static void put32(Buf *b, unsigned long v) { put16(b, (unsigned)(v & 0xFFFF)); put16(b, (unsigned)((v >> 16) & 0xFFFF)); }

void zip_init(Zip *z) { buf_init(&z->out); z->entries = NULL; z->count = z->cap = 0; z->failed = 0; }

void zip_free(Zip *z) { buf_free(&z->out); free(z->entries); z->entries = NULL; z->count = z->cap = 0; }

void zip_add(Zip *z, const char *name, const void *data, size_t len) {
    if (z->failed) return;
    size_t name_len = strlen(name);
    if (name_len >= sizeof(((ZipEntry *)0)->name) || len > 0xFFFFFFF0ul || z->count >= 60000) { z->failed = 1; return; }
    if (z->count == z->cap) {
        size_t cap = z->cap ? z->cap * 2 : 16;
        ZipEntry *e = realloc(z->entries, cap * sizeof *e);
        if (!e) { z->failed = 1; return; }
        z->entries = e; z->cap = cap;
    }
    ZipEntry *e = &z->entries[z->count];
    memcpy(e->name, name, name_len + 1);
    e->usize = (unsigned long)len;
    e->crc = crc32_of(data, len);
    e->offset = (unsigned long)z->out.len;

    Buf packed;
    buf_init(&packed);
    deflate_fixed(data, len, &packed);
    int use_deflate = !packed.failed && packed.len < len;
    e->method = use_deflate ? 8 : 0;
    e->csize = (unsigned long)(use_deflate ? packed.len : len);

    put32(&z->out, 0x04034B50ul);               /* local file header */
    put16(&z->out, 20);                         /* version needed */
    put16(&z->out, 0);                          /* flags */
    put16(&z->out, (unsigned)e->method);
    put16(&z->out, DOS_TIME);
    put16(&z->out, DOS_DATE);
    put32(&z->out, e->crc);
    put32(&z->out, e->csize);
    put32(&z->out, e->usize);
    put16(&z->out, (unsigned)name_len);
    put16(&z->out, 0);                          /* extra field length */
    buf_put(&z->out, name, name_len);
    if (use_deflate) buf_put(&z->out, packed.data, packed.len);
    else buf_put(&z->out, data, len);
    buf_free(&packed);
    z->count++;
    if (z->out.failed) z->failed = 1;
}

void zip_finish(Zip *z) {
    if (z->failed) return;
    unsigned long start = (unsigned long)z->out.len;
    for (size_t i = 0; i < z->count; i++) {
        ZipEntry *e = &z->entries[i];
        size_t name_len = strlen(e->name);
        put32(&z->out, 0x02014B50ul);           /* central directory header */
        put16(&z->out, 20);                     /* version made by */
        put16(&z->out, 20);                     /* version needed */
        put16(&z->out, 0);
        put16(&z->out, (unsigned)e->method);
        put16(&z->out, DOS_TIME);
        put16(&z->out, DOS_DATE);
        put32(&z->out, e->crc);
        put32(&z->out, e->csize);
        put32(&z->out, e->usize);
        put16(&z->out, (unsigned)name_len);
        put16(&z->out, 0); put16(&z->out, 0);   /* extra, comment */
        put16(&z->out, 0); put16(&z->out, 0);   /* disk number, internal attributes */
        put32(&z->out, 0);                      /* external attributes */
        put32(&z->out, e->offset);
        buf_put(&z->out, e->name, name_len);
    }
    unsigned long size = (unsigned long)z->out.len - start;
    put32(&z->out, 0x06054B50ul);               /* end of central directory */
    put16(&z->out, 0); put16(&z->out, 0);
    put16(&z->out, (unsigned)z->count); put16(&z->out, (unsigned)z->count);
    put32(&z->out, size);
    put32(&z->out, start);
    put16(&z->out, 0);
    if (z->out.failed) z->failed = 1;
}
