#include "deflate.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------- CRC-32 (the checksum a zip file stores) */
static uint32_t crc_table[256];
static int crc_ready;

static void crc_init(void) {
    for (uint32_t n = 0; n < 256; n++) {
        uint32_t c = n;
        for (int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
        crc_table[n] = c;
    }
    crc_ready = 1;
}

unsigned long crc32_of(const unsigned char *p, size_t n) {
    if (!crc_ready) crc_init();
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; i++) c = crc_table[(c ^ p[i]) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

/* ---------------------------------------------------------------- bit writer (DEFLATE packs bits starting from the lowest) */
typedef struct { Buf *out; uint32_t acc; int bits; } Bits;

static void put_bits(Bits *w, uint32_t value, int count) {      /* value's lowest `count` bits, lowest bit first */
    w->acc |= value << w->bits;
    w->bits += count;
    while (w->bits >= 8) { buf_putc(w->out, (int)(w->acc & 0xFF)); w->acc >>= 8; w->bits -= 8; }
}

static uint32_t reverse(uint32_t v, int count) {                 /* Huffman codes are sent from their highest bit */
    uint32_t r = 0;
    for (int i = 0; i < count; i++) { r = (r << 1) | (v & 1); v >>= 1; }
    return r;
}

/* The fixed Huffman code for literal/length symbols 0..287 (RFC 1951, section 3.2.6). */
static void put_symbol(Bits *w, int sym) {
    if (sym < 144)      put_bits(w, reverse(0x30 + (uint32_t)sym, 8), 8);
    else if (sym < 256) put_bits(w, reverse(0x190 + (uint32_t)(sym - 144), 9), 9);
    else if (sym < 280) put_bits(w, reverse((uint32_t)(sym - 256), 7), 7);
    else                put_bits(w, reverse(0xC0 + (uint32_t)(sym - 280), 8), 8);
}

static const int len_base[29]   = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
static const int len_extra[29]  = {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
static const int dist_base[30]  = {1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
static const int dist_extra[30] = {0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};

static void put_match(Bits *w, int length, int distance) {
    int lc = 28;
    while (len_base[lc] > length) lc--;
    put_symbol(w, 257 + lc);
    if (len_extra[lc]) put_bits(w, (uint32_t)(length - len_base[lc]), len_extra[lc]);
    int dc = 29;
    while (dist_base[dc] > distance) dc--;
    put_bits(w, reverse((uint32_t)dc, 5), 5);                    /* distance codes are 5 bits, sent from the highest */
    if (dist_extra[dc]) put_bits(w, (uint32_t)(distance - dist_base[dc]), dist_extra[dc]);
}

/* ---------------------------------------------------------------- LZ77 */
#define WINDOW 32768
#define HASH_BITS 15
#define MAX_MATCH 258
#define MIN_MATCH 3
#define MAX_CHAIN 48

static uint32_t hash3(const unsigned char *p) {
    return (((uint32_t)p[0] << 10) ^ ((uint32_t)p[1] << 5) ^ p[2]) & ((1u << HASH_BITS) - 1);
}

void deflate_fixed(const unsigned char *in, size_t n, Buf *out) {
    Bits w = { out, 0, 0 };
    put_bits(&w, 1, 1);                                          /* BFINAL = 1: this is the last (only) block */
    put_bits(&w, 1, 2);                                          /* BTYPE  = 01: fixed Huffman codes */

    long *head = malloc(sizeof(long) * (1u << HASH_BITS));
    long *prev = malloc(sizeof(long) * WINDOW);
    if (!head || !prev) { free(head); free(prev); out->failed = 1; return; }
    for (size_t i = 0; i < (1u << HASH_BITS); i++) head[i] = -1;

    size_t pos = 0;
    while (pos < n) {
        int best_len = 0, best_dist = 0;
        if (pos + MIN_MATCH <= n) {
            uint32_t h = hash3(in + pos);
            long cand = head[h];
            int chain = MAX_CHAIN;
            size_t max_len = n - pos < MAX_MATCH ? n - pos : MAX_MATCH;
            while (cand >= 0 && pos - (size_t)cand <= WINDOW && chain-- > 0) {
                size_t l = 0;
                while (l < max_len && in[(size_t)cand + l] == in[pos + l]) l++;
                if ((int)l > best_len) {
                    best_len = (int)l; best_dist = (int)(pos - (size_t)cand);
                    if (l == max_len) break;
                }
                long next = prev[(size_t)cand % WINDOW];
                if (next >= cand) break;                          /* a stale link: stop */
                cand = next;
            }
        }
        size_t step = 1;
        if (best_len >= MIN_MATCH) { put_match(&w, best_len, best_dist); step = (size_t)best_len; }
        else put_symbol(&w, in[pos]);
        for (size_t k = 0; k < step; k++) {                      /* remember every position we passed */
            size_t p = pos + k;
            if (p + MIN_MATCH <= n) {
                uint32_t h = hash3(in + p);
                prev[p % WINDOW] = head[h];
                head[h] = (long)p;
            }
        }
        pos += step;
    }
    put_symbol(&w, 256);                                         /* end of block */
    if (w.bits > 0) put_bits(&w, 0, 8 - w.bits);                 /* pad to a whole byte */
    free(head); free(prev);
}
