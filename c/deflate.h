/* Compression (DEFLATE, RFC 1951) written from scratch, so the program needs no zlib.
 * Method: LZ77 matching (32 KB window, hash chains) + the fixed Huffman codes of the standard. */
#ifndef NX_DEFLATE_H
#define NX_DEFLATE_H
#include <stddef.h>
#include "buf.h"

/* Append the compressed form of in[0..n) to out (one final block). */
void deflate_fixed(const unsigned char *in, size_t n, Buf *out);

unsigned long crc32_of(const unsigned char *p, size_t n);

#endif
