/* A small ZIP writer: everything stays in memory, then zip_finish() gives the whole archive. */
#ifndef NX_ZIP_H
#define NX_ZIP_H
#include <stddef.h>
#include "buf.h"

typedef struct {
    char name[96];
    unsigned long crc, csize, usize, offset;
    int method;                     /* 0 = stored, 8 = deflated */
} ZipEntry;

typedef struct {
    Buf out;
    ZipEntry *entries;
    size_t count, cap;
    int failed;
} Zip;

void zip_init(Zip *z);
void zip_free(Zip *z);
void zip_add(Zip *z, const char *name, const void *data, size_t len);   /* compresses when that makes it smaller */
void zip_finish(Zip *z);                                                /* writes the central directory */

#endif
