/* carimg.h - Car Image Plus picture engine (C, freestanding: only memcpy/memset/malloc/free from the host).
 *
 * The same code runs on the head unit (carimage-tool, QNX ARM) and on the PC (tests). It:
 *   - decodes any non-damaged PNG (colour types 0, 2, 3, 4, 6, bit depths 1-16, tRNS, Adam7) to RGBA 8 bit,
 *     checking every chunk CRC and the zlib Adler-32 (own inflate, no libz);
 *   - finds the car in a picture (box of the pixels with alpha above a threshold);
 *   - fits a picture into the factory picture's place: the car of the new picture is scaled (premultiplied alpha,
 *     area average when it shrinks, bilinear when it grows) to the size of the factory car, centred on it
 *     horizontally and standing on the same bottom line;
 *   - writes the plainest PNG (signature, IHDR RGBA 8 bit, one IDAT, IEND; own deflate, fixed Huffman codes),
 *     which is decoded again and must give exactly the same pixels.
 * Integer arithmetic only. Divisions by a variable go through ci_udiv (no compiler helper needed).
 */
#ifndef CARIMG_H
#define CARIMG_H

typedef unsigned char ci_u8;
typedef unsigned short ci_u16;
typedef unsigned int ci_u32;

#ifdef CI_HOST
#include <stdlib.h>
#include <string.h>
#define ci_malloc(n) malloc(n)
#define ci_free(p) free(p)
#define ci_memcpy(d, s, n) memcpy(d, s, n)
#define ci_memset(d, c, n) memset(d, c, n)
#else
#ifdef __cplusplus
extern "C" {
#endif
void* malloc(unsigned);
void free(void*);
void* memcpy(void*, const void*, unsigned);
void* memset(void*, int, unsigned);
#ifdef __cplusplus
}
#endif
#define ci_malloc(n) malloc(n)
#define ci_free(p) free(p)
#define ci_memcpy(d, s, n) memcpy(d, s, n)
#define ci_memset(d, c, n) memset(d, c, n)
#endif

/* limits: a picture bigger than this is refused (memory of the head unit) */
#define CI_MAX_SIDE 4096u
#define CI_MAX_PIXELS (4u * 1024u * 1024u)

/* errors (ci_error_text gives the Italian text) */
enum {
    CI_OK = 0, CI_E_NOT_PNG, CI_E_CRC, CI_E_HEADER, CI_E_TOO_BIG, CI_E_FORMAT, CI_E_ZLIB, CI_E_DATA, CI_E_MEMORY,
    CI_E_PALETTE, CI_E_EMPTY, CI_E_OPAQUE, CI_E_VERIFY
};

typedef struct { ci_u32 w, h; ci_u8* px; } ci_img;            /* RGBA 8 bit, straight alpha, rows top to bottom */
typedef struct { ci_u32 x0, y0, x1, y1; } ci_box;             /* x1, y1 excluded */

/* ------------------------------------------------------------------------------------------------ arithmetic */
static ci_u32 ci_udiv(ci_u32 n, ci_u32 d) {
    ci_u32 q = 0, r = 0;
    int i;
    if (d == 0) return 0;
    for (i = 31; i >= 0; --i) {
        r = (r << 1) | ((n >> i) & 1u);
        if (r >= d) { r -= d; q |= 1u << i; }
    }
    return q;
}
/* (a * b) / d, 32-bit only (no 64-bit helpers on the head unit): the callers keep a * b below 2^32 (sides of at
 * most 4096 pixels times a factory picture side of at most 4096); 0 if it would not fit */
static ci_u32 ci_muldiv(ci_u32 a, ci_u32 b, ci_u32 d) {
    if (d == 0 || (b && a > ci_udiv(0xFFFFFFFFu, b))) return 0;
    return ci_udiv(a * b, d);
}

static const char* ci_error_text(int e) {
    switch (e) {
    case CI_OK: return "ok";
    case CI_E_NOT_PNG: return "non e' un file PNG";
    case CI_E_CRC: return "file PNG rovinato (controllo CRC non superato)";
    case CI_E_HEADER: return "intestazione PNG non valida";
    case CI_E_TOO_BIG: return "immagine troppo grande (al massimo 4096 pixel per lato e 4 milioni di pixel in tutto)";
    case CI_E_FORMAT: return "formato PNG non previsto";
    case CI_E_ZLIB: return "dati compressi del PNG rovinati";
    case CI_E_DATA: return "dati dei pixel del PNG incompleti o rovinati";
    case CI_E_MEMORY: return "memoria insufficiente";
    case CI_E_PALETTE: return "tavolozza dei colori mancante o rovinata";
    case CI_E_EMPTY: return "immagine vuota: nessun pixel visibile";
    case CI_E_OPAQUE: return "sfondo non trasparente: serve un PNG con l'auto scontornata (sfondo trasparente)";
    case CI_E_VERIFY: return "il PNG scritto non ridà gli stessi pixel";
    default: return "errore sconosciuto";
    }
}

/* the same errors in at most 30 characters, for a row of the iDrive (the head unit cuts longer texts) */
static inline const char* ci_error_short(int e) {
    switch (e) {
    case CI_OK: return "ok";
    case CI_E_NOT_PNG: return "non e' un PNG";
    case CI_E_CRC: case CI_E_ZLIB: case CI_E_DATA: return "PNG rovinato";
    case CI_E_HEADER: case CI_E_FORMAT: case CI_E_PALETTE: return "PNG di tipo non previsto";
    case CI_E_TOO_BIG: return "troppo grande (max 4096 px)";
    case CI_E_MEMORY: return "memoria insufficiente";
    case CI_E_EMPTY: return "immagine vuota";
    case CI_E_OPAQUE: return "sfondo non trasparente";
    case CI_E_VERIFY: return "errore di scrittura";
    default: return "errore sconosciuto";
    }
}
/* the same texts in English (carimage-tool --lang en) */
static inline const char* ci_error_text_en(int e) {
    switch (e) {
    case CI_OK: return "ok";
    case CI_E_NOT_PNG: return "not a PNG file";
    case CI_E_CRC: return "damaged PNG file (CRC check failed)";
    case CI_E_HEADER: return "PNG header not valid";
    case CI_E_TOO_BIG: return "picture too big (4096 pixels per side and 4 million pixels at most)";
    case CI_E_FORMAT: return "PNG format not supported";
    case CI_E_ZLIB: return "damaged compressed data in the PNG";
    case CI_E_DATA: return "PNG pixel data missing or damaged";
    case CI_E_MEMORY: return "out of memory";
    case CI_E_PALETTE: return "colour palette missing or damaged";
    case CI_E_EMPTY: return "empty picture: no visible pixel";
    case CI_E_OPAQUE: return "background not transparent: a PNG with the car cut out is needed (transparent background)";
    case CI_E_VERIFY: return "the PNG written does not give back the same pixels";
    default: return "unknown error";
    }
}
static inline const char* ci_error_short_en(int e) {
    switch (e) {
    case CI_OK: return "ok";
    case CI_E_NOT_PNG: return "not a PNG";
    case CI_E_CRC: case CI_E_ZLIB: case CI_E_DATA: return "damaged PNG";
    case CI_E_HEADER: case CI_E_FORMAT: case CI_E_PALETTE: return "PNG type not supported";
    case CI_E_TOO_BIG: return "too big (4096 px at most)";
    case CI_E_MEMORY: return "out of memory";
    case CI_E_EMPTY: return "empty picture";
    case CI_E_OPAQUE: return "background not clear";
    case CI_E_VERIFY: return "write error";
    default: return "unknown error";
    }
}

/* ------------------------------------------------------------------------------------------------ checksums */
static ci_u32 ci_crc_table[256];
static int ci_crc_ready = 0;
static void ci_crc_init(void) {
    ci_u32 n, c;
    int k;
    if (ci_crc_ready) return;
    for (n = 0; n < 256; ++n) {
        c = n;
        for (k = 0; k < 8; ++k) c = (c & 1u) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
        ci_crc_table[n] = c;
    }
    ci_crc_ready = 1;
}
static ci_u32 ci_crc(ci_u32 crc, const ci_u8* p, ci_u32 n) {
    ci_u32 c = crc ^ 0xFFFFFFFFu, i;
    ci_crc_init();
    for (i = 0; i < n; ++i) c = ci_crc_table[(c ^ p[i]) & 0xFFu] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}
static ci_u32 ci_adler(const ci_u8* p, ci_u32 n) {
    ci_u32 a = 1, b = 0, i = 0;
    while (i < n) {
        ci_u32 k = n - i < 3800 ? n - i : 3800;     /* 255 * 3800 + 65520 stays far below 2^32 for b too */
        ci_u32 j;
        for (j = 0; j < k; ++j) { a += p[i + j]; b += a; }
        i += k;
        a %= 65521u;
        b %= 65521u;
    }
    return (b << 16) | a;
}
static ci_u32 ci_be32(const ci_u8* p) {
    return ((ci_u32)p[0] << 24) | ((ci_u32)p[1] << 16) | ((ci_u32)p[2] << 8) | p[3];
}
static void ci_put32(ci_u8* p, ci_u32 v) {
    p[0] = (ci_u8)(v >> 24); p[1] = (ci_u8)(v >> 16); p[2] = (ci_u8)(v >> 8); p[3] = (ci_u8)v;
}

/* ------------------------------------------------------------------------------------------------ inflate */
typedef struct { ci_u16 counts[16]; ci_u16 symbols[288]; } ci_huff;
typedef struct {
    const ci_u8* in; ci_u32 in_n, pos; ci_u32 bitbuf; int bitcnt;
    ci_u8* out; ci_u32 out_n, out_pos; int err;
} ci_inf;

static int ci_bits(ci_inf* s, int need) {
    ci_u32 v;
    while (s->bitcnt < need) {
        if (s->pos >= s->in_n) { s->err = 1; return 0; }
        s->bitbuf |= (ci_u32)s->in[s->pos++] << s->bitcnt;
        s->bitcnt += 8;
    }
    v = s->bitbuf & ((1u << need) - 1u);
    s->bitbuf >>= need;
    s->bitcnt -= need;
    return (int)v;
}
/* builds a canonical code; 0 if the lengths are not a valid (complete or single-code) set */
static int ci_build(ci_huff* h, const ci_u8* lengths, int n) {
    ci_u16 offs[16];
    int i, left = 1;
    for (i = 0; i < 16; ++i) h->counts[i] = 0;
    for (i = 0; i < n; ++i) h->counts[lengths[i]]++;
    h->counts[0] = 0;
    for (i = 1; i < 16; ++i) {
        left <<= 1;
        left -= h->counts[i];
        if (left < 0) return 0;      /* over-subscribed */
    }
    offs[1] = 0;
    for (i = 1; i < 15; ++i) offs[i + 1] = (ci_u16)(offs[i] + h->counts[i]);
    for (i = 0; i < n; ++i)
        if (lengths[i]) h->symbols[offs[lengths[i]]++] = (ci_u16)i;
    return 1;
}
static int ci_decode(ci_inf* s, const ci_huff* h) {
    int code = 0, first = 0, index = 0, len;
    for (len = 1; len < 16; ++len) {
        code |= ci_bits(s, 1);
        if (s->err) return -1;
        {
            int count = h->counts[len];
            if (code - count < first) return h->symbols[index + (code - first)];
            index += count;
            first += count;
            first <<= 1;
            code <<= 1;
        }
    }
    s->err = 1;
    return -1;
}
static const ci_u16 ci_lbase[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
static const ci_u8 ci_lext[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
static const ci_u16 ci_dbase[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
static const ci_u8 ci_dext[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

static int ci_codes(ci_inf* s, const ci_huff* lit, const ci_huff* dist) {
    for (;;) {
        int sym = ci_decode(s, lit);
        if (sym < 0) return 0;
        if (sym < 256) {
            if (s->out_pos >= s->out_n) return 0;
            s->out[s->out_pos++] = (ci_u8)sym;
        } else if (sym == 256) {
            return 1;
        } else {
            ci_u32 len, d, k;
            sym -= 257;
            if (sym >= 29) return 0;
            len = ci_lbase[sym] + (ci_u32)ci_bits(s, ci_lext[sym]);
            sym = ci_decode(s, dist);
            if (sym < 0 || sym >= 30) return 0;
            d = ci_dbase[sym] + (ci_u32)ci_bits(s, ci_dext[sym]);
            if (s->err || d > s->out_pos || s->out_pos + len > s->out_n) return 0;
            for (k = 0; k < len; ++k) { s->out[s->out_pos] = s->out[s->out_pos - d]; s->out_pos++; }
        }
    }
}
/* zlib stream -> out (exactly out_n bytes expected); returns CI_OK or CI_E_ZLIB */
static int ci_inflate_zlib(const ci_u8* in, ci_u32 in_n, ci_u8* out, ci_u32 out_n) {
    ci_inf s;
    ci_huff lit, dist;
    int last;
    if (in_n < 6) return CI_E_ZLIB;
    if ((in[0] & 0x0F) != 8 || (in[0] >> 4) > 7 || ((ci_u32)in[0] * 256u + in[1]) % 31u != 0 || (in[1] & 0x20)) return CI_E_ZLIB;
    ci_memset(&s, 0, sizeof s);
    s.in = in; s.in_n = in_n - 4; s.pos = 2; s.out = out; s.out_n = out_n;
    do {
        int type;
        last = ci_bits(&s, 1);
        type = ci_bits(&s, 2);
        if (s.err) return CI_E_ZLIB;
        if (type == 0) {
            ci_u32 len, nlen;
            s.bitbuf = 0; s.bitcnt = 0;
            if (s.pos + 4 > s.in_n) return CI_E_ZLIB;
            len = in[s.pos] | ((ci_u32)in[s.pos + 1] << 8);
            nlen = in[s.pos + 2] | ((ci_u32)in[s.pos + 3] << 8);
            s.pos += 4;
            if (len != (~nlen & 0xFFFFu) || s.pos + len > s.in_n || s.out_pos + len > out_n) return CI_E_ZLIB;
            ci_memcpy(out + s.out_pos, in + s.pos, len);
            s.pos += len; s.out_pos += len;
        } else if (type == 1) {
            ci_u8 l[288];
            int i;
            for (i = 0; i < 144; ++i) l[i] = 8;
            for (; i < 256; ++i) l[i] = 9;
            for (; i < 280; ++i) l[i] = 7;
            for (; i < 288; ++i) l[i] = 8;
            ci_build(&lit, l, 288);
            for (i = 0; i < 30; ++i) l[i] = 5;
            ci_build(&dist, l, 30);
            if (!ci_codes(&s, &lit, &dist)) return CI_E_ZLIB;
        } else if (type == 2) {
            static const ci_u8 order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
            ci_u8 l[320];
            ci_huff cl;
            int nlit = ci_bits(&s, 5) + 257, ndist = ci_bits(&s, 5) + 1, ncode = ci_bits(&s, 4) + 4, i;
            if (s.err || nlit > 286 || ndist > 30) return CI_E_ZLIB;
            for (i = 0; i < 19; ++i) l[order[i]] = 0;
            for (i = 0; i < ncode; ++i) l[order[i]] = (ci_u8)ci_bits(&s, 3);
            if (s.err || !ci_build(&cl, l, 19)) return CI_E_ZLIB;
            i = 0;
            while (i < nlit + ndist) {
                int sym = ci_decode(&s, &cl), rep = 0, val = 0;
                if (sym < 0) return CI_E_ZLIB;
                if (sym < 16) { l[i++] = (ci_u8)sym; continue; }
                if (sym == 16) { if (i == 0) return CI_E_ZLIB; val = l[i - 1]; rep = 3 + ci_bits(&s, 2); }
                else if (sym == 17) rep = 3 + ci_bits(&s, 3);
                else rep = 11 + ci_bits(&s, 7);
                if (s.err || i + rep > nlit + ndist) return CI_E_ZLIB;
                while (rep--) l[i++] = (ci_u8)val;
            }
            if (l[256] == 0) return CI_E_ZLIB;
            if (!ci_build(&lit, l, nlit) || !ci_build(&dist, l + nlit, ndist)) return CI_E_ZLIB;
            if (!ci_codes(&s, &lit, &dist)) return CI_E_ZLIB;
        } else {
            return CI_E_ZLIB;
        }
        if (s.err) return CI_E_ZLIB;
    } while (!last);
    if (s.out_pos != out_n) return CI_E_DATA;
    /* Adler-32 after the deflate data (byte aligned) */
    if (s.pos + 4 > in_n) return CI_E_ZLIB;
    if (ci_be32(in + s.pos) != ci_adler(out, out_n)) return CI_E_ZLIB;
    return CI_OK;
}

/* ------------------------------------------------------------------------------------------------ PNG decode */
static ci_u8 ci_paeth(int a, int b, int c) {
    int p = a + b - c, pa = p > a ? p - a : a - p, pb = p > b ? p - b : b - p, pc = p > c ? p - c : c - p;
    if (pa <= pb && pa <= pc) return (ci_u8)a;
    if (pb <= pc) return (ci_u8)b;
    return (ci_u8)c;
}
/* reverses the row filters of one pass in place; 0 on a bad filter type */
static int ci_unfilter(ci_u8* raw, ci_u32 w, ci_u32 h, ci_u32 bpp_bits) {
    ci_u32 stride = (w * bpp_bits + 7) >> 3, bpp = bpp_bits < 8 ? 1 : bpp_bits >> 3, y, x;
    ci_u8* prev = 0;
    for (y = 0; y < h; ++y) {
        ci_u8* row = raw + y * (stride + 1);
        ci_u8 f = row[0];
        ci_u8* c = row + 1;
        if (f > 4) return 0;
        for (x = 0; x < stride; ++x) {
            int a = x >= bpp ? c[x - bpp] : 0, b = prev ? prev[x] : 0, d = (prev && x >= bpp) ? prev[x - bpp] : 0;
            switch (f) {
            case 1: c[x] = (ci_u8)(c[x] + a); break;
            case 2: c[x] = (ci_u8)(c[x] + b); break;
            case 3: c[x] = (ci_u8)(c[x] + ((a + b) >> 1)); break;
            case 4: c[x] = (ci_u8)(c[x] + ci_paeth(a, b, d)); break;
            default: break;
            }
        }
        prev = c;
    }
    return 1;
}
typedef struct {
    ci_u32 w, h; int depth, ctype, interlace;
    ci_u8 pal[256 * 4]; int npal; int has_trns; ci_u16 trns[3];
} ci_hdr;
static int ci_channels(int ctype) {
    switch (ctype) { case 0: return 1; case 2: return 3; case 3: return 1; case 4: return 2; case 6: return 4; default: return 0; }
}
/* one sample (0..255) */
static ci_u32 ci_sample(const ci_u8* row, ci_u32 i, int depth) {
    if (depth == 8) return row[i];
    if (depth == 16) return row[i * 2];
    {
        ci_u32 bit = i * (ci_u32)depth, v = (row[bit >> 3] >> (8 - depth - (bit & 7))) & ((1u << depth) - 1u);
        if (depth == 1) return v * 255u;
        if (depth == 2) return v * 85u;
        return v * 17u;
    }
}
static ci_u32 ci_sample_raw(const ci_u8* row, ci_u32 i, int depth) {    /* exact value, for tRNS and palette index */
    if (depth == 8) return row[i];
    if (depth == 16) return ((ci_u32)row[i * 2] << 8) | row[i * 2 + 1];
    {
        ci_u32 bit = i * (ci_u32)depth;
        return (row[bit >> 3] >> (8 - depth - (bit & 7))) & ((1u << depth) - 1u);
    }
}
/* one filtered-out row of the pass -> RGBA pixels at (x0 + k*dx, y) */
static int ci_put_row(const ci_hdr* hd, const ci_u8* row, ci_u32 pw, ci_img* im, ci_u32 y, ci_u32 x0, ci_u32 dx) {
    int ch = ci_channels(hd->ctype);
    ci_u32 k;
    for (k = 0; k < pw; ++k) {
        ci_u8* o = im->px + ((y * im->w) + x0 + k * dx) * 4;
        ci_u32 s0 = k * (ci_u32)ch;
        switch (hd->ctype) {
        case 0: {
            ci_u32 g = ci_sample(row, s0, hd->depth);
            o[0] = o[1] = o[2] = (ci_u8)g;
            o[3] = (hd->has_trns && ci_sample_raw(row, s0, hd->depth) == hd->trns[0]) ? 0 : 255;
            break;
        }
        case 2:
            o[0] = (ci_u8)ci_sample(row, s0, hd->depth);
            o[1] = (ci_u8)ci_sample(row, s0 + 1, hd->depth);
            o[2] = (ci_u8)ci_sample(row, s0 + 2, hd->depth);
            o[3] = (hd->has_trns && ci_sample_raw(row, s0, hd->depth) == hd->trns[0] &&
                    ci_sample_raw(row, s0 + 1, hd->depth) == hd->trns[1] && ci_sample_raw(row, s0 + 2, hd->depth) == hd->trns[2]) ? 0 : 255;
            break;
        case 3: {
            ci_u32 ix = ci_sample_raw(row, s0, hd->depth);
            if ((int)ix >= hd->npal) return 0;
            o[0] = hd->pal[ix * 4]; o[1] = hd->pal[ix * 4 + 1]; o[2] = hd->pal[ix * 4 + 2]; o[3] = hd->pal[ix * 4 + 3];
            break;
        }
        case 4:
            o[0] = o[1] = o[2] = (ci_u8)ci_sample(row, s0, hd->depth);
            o[3] = (ci_u8)ci_sample(row, s0 + 1, hd->depth);
            break;
        default:
            o[0] = (ci_u8)ci_sample(row, s0, hd->depth);
            o[1] = (ci_u8)ci_sample(row, s0 + 1, hd->depth);
            o[2] = (ci_u8)ci_sample(row, s0 + 2, hd->depth);
            o[3] = (ci_u8)ci_sample(row, s0 + 3, hd->depth);
            break;
        }
    }
    return 1;
}

/* Only the header: size and format (for the lists). Returns CI_OK and fills w, h, depth, ctype. */
static int ci_png_info(const ci_u8* d, ci_u32 n, ci_u32* w, ci_u32* h, int* depth, int* ctype, int* interlace) {
    static const ci_u8 sig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    int i;
    if (n < 33) return CI_E_NOT_PNG;
    for (i = 0; i < 8; ++i) if (d[i] != sig[i]) return CI_E_NOT_PNG;
    if (ci_be32(d + 8) != 13 || d[12] != 'I' || d[13] != 'H' || d[14] != 'D' || d[15] != 'R') return CI_E_HEADER;
    if (ci_be32(d + 29) != ci_crc(0, d + 12, 17)) return CI_E_CRC;
    *w = ci_be32(d + 16); *h = ci_be32(d + 20); *depth = d[24]; *ctype = d[25]; *interlace = d[28];
    return CI_OK;
}

/* Full decode with every check. out->px is allocated with ci_malloc (ci_free it). */
static int ci_png_decode(const ci_u8* d, ci_u32 n, ci_img* out) {
    ci_hdr hd;
    ci_u32 off = 8, zlen = 0, rawlen = 0, i;
    ci_u8* z = 0;
    ci_u8* raw = 0;
    int r, seen_iend = 0, idat_done = 0, seen_idat = 0, ch;
    static const ci_u32 ax0[7] = {0, 4, 0, 2, 0, 1, 0}, ay0[7] = {0, 0, 4, 0, 2, 0, 1};
    static const ci_u32 adx[7] = {8, 8, 4, 4, 2, 2, 1}, ady[7] = {8, 8, 8, 4, 4, 2, 2};
    out->w = out->h = 0; out->px = 0;
    ci_memset(&hd, 0, sizeof hd);
    r = ci_png_info(d, n, &hd.w, &hd.h, &hd.depth, &hd.ctype, &hd.interlace);
    if (r) return r;
    if (hd.w == 0 || hd.h == 0) return CI_E_HEADER;
    if (hd.w > CI_MAX_SIDE || hd.h > CI_MAX_SIDE || hd.w * hd.h > CI_MAX_PIXELS) return CI_E_TOO_BIG;
    ch = ci_channels(hd.ctype);
    if (!ch || d[26] != 0 || d[27] != 0 || hd.interlace > 1) return CI_E_FORMAT;
    if (!((hd.depth == 8 || hd.depth == 16) || ((hd.ctype == 0 || hd.ctype == 3) && (hd.depth == 1 || hd.depth == 2 || hd.depth == 4))))
        return CI_E_FORMAT;
    if (hd.ctype == 3 && hd.depth == 16) return CI_E_FORMAT;
    /* first pass over the chunks: CRCs, palette, tRNS, total IDAT length */
    while (off + 12 <= n) {
        ci_u32 len = ci_be32(d + off);
        const ci_u8* t = d + off + 4;
        if (len > n - off - 12) return CI_E_CRC;
        if (ci_be32(d + off + 8 + len) != ci_crc(0, t, len + 4)) return CI_E_CRC;
        if (t[0] == 'I' && t[1] == 'E' && t[2] == 'N' && t[3] == 'D') { seen_iend = 1; break; }
        if (t[0] == 'I' && t[1] == 'D' && t[2] == 'A' && t[3] == 'T') {
            if (idat_done) return CI_E_FORMAT;
            seen_idat = 1;
            zlen += len;
        } else {
            if (seen_idat) idat_done = 1;
            if (t[0] == 'P' && t[1] == 'L' && t[2] == 'T' && t[3] == 'E') {
                if (len % 3 || len / 3 > 256 || len == 0) return CI_E_PALETTE;
                hd.npal = (int)(len / 3);
                for (i = 0; i < (ci_u32)hd.npal; ++i) {
                    hd.pal[i * 4] = t[4 + i * 3]; hd.pal[i * 4 + 1] = t[5 + i * 3]; hd.pal[i * 4 + 2] = t[6 + i * 3]; hd.pal[i * 4 + 3] = 255;
                }
            } else if (t[0] == 't' && t[1] == 'R' && t[2] == 'N' && t[3] == 'S') {
                if (hd.ctype == 3) {
                    for (i = 0; i < len && i < 256; ++i) hd.pal[i * 4 + 3] = t[4 + i];
                } else if (hd.ctype == 0 && len >= 2) {
                    hd.has_trns = 1; hd.trns[0] = (ci_u16)((t[4] << 8) | t[5]);
                } else if (hd.ctype == 2 && len >= 6) {
                    hd.has_trns = 1;
                    hd.trns[0] = (ci_u16)((t[4] << 8) | t[5]); hd.trns[1] = (ci_u16)((t[6] << 8) | t[7]); hd.trns[2] = (ci_u16)((t[8] << 8) | t[9]);
                }
            } else if (!(t[0] & 0x20) && !(t[0] == 'I' && t[1] == 'H' && t[2] == 'D' && t[3] == 'R')) {
                return CI_E_FORMAT;   /* unknown critical chunk */
            }
        }
        off += 12 + len;
    }
    if (!seen_iend || !seen_idat || zlen == 0) return CI_E_DATA;
    if (hd.ctype == 3 && hd.npal == 0) return CI_E_PALETTE;
    if (hd.depth == 16 && hd.has_trns) {     /* tRNS of 16-bit pictures is compared on 16-bit values: keep */
    } else if (hd.depth < 16 && hd.has_trns) {
        /* samples are compared at their own depth: nothing to change */
    }
    /* size of the filtered data */
    {
        ci_u32 bits = (ci_u32)hd.depth * (ci_u32)ch, p;
        if (!hd.interlace) {
            rawlen = hd.h * (((hd.w * bits + 7) >> 3) + 1);
        } else {
            for (p = 0; p < 7; ++p) {
                ci_u32 pw = hd.w > ax0[p] ? ci_udiv(hd.w - ax0[p] + adx[p] - 1, adx[p]) : 0;
                ci_u32 ph = hd.h > ay0[p] ? ci_udiv(hd.h - ay0[p] + ady[p] - 1, ady[p]) : 0;
                if (pw && ph) rawlen += ph * (((pw * bits + 7) >> 3) + 1);
            }
        }
    }
    z = (ci_u8*)ci_malloc(zlen);
    raw = (ci_u8*)ci_malloc(rawlen);
    out->px = (ci_u8*)ci_malloc(hd.w * hd.h * 4);
    if (!z || !raw || !out->px) { r = CI_E_MEMORY; goto fail; }
    /* second pass: the IDAT data in one buffer */
    off = 8; zlen = 0;
    while (off + 12 <= n) {
        ci_u32 len = ci_be32(d + off);
        const ci_u8* t = d + off + 4;
        if (t[0] == 'I' && t[1] == 'E' && t[2] == 'N' && t[3] == 'D') break;
        if (t[0] == 'I' && t[1] == 'D' && t[2] == 'A' && t[3] == 'T') { ci_memcpy(z + zlen, t + 4, len); zlen += len; }
        off += 12 + len;
    }
    r = ci_inflate_zlib(z, zlen, raw, rawlen);
    if (r) goto fail;
    out->w = hd.w; out->h = hd.h;
    {
        ci_u32 bits = (ci_u32)hd.depth * (ci_u32)ch, p, y;
        ci_u8* q = raw;
        for (p = 0; p < 7; ++p) {
            ci_u32 x0 = hd.interlace ? ax0[p] : 0, y0 = hd.interlace ? ay0[p] : 0, dx = hd.interlace ? adx[p] : 1, dy = hd.interlace ? ady[p] : 1;
            ci_u32 pw = hd.w > x0 ? ci_udiv(hd.w - x0 + dx - 1, dx) : 0, ph = hd.h > y0 ? ci_udiv(hd.h - y0 + dy - 1, dy) : 0;
            ci_u32 stride = ((pw * bits + 7) >> 3) + 1;
            if (pw && ph) {
                if (!ci_unfilter(q, pw, ph, bits)) { r = CI_E_DATA; goto fail; }
                for (y = 0; y < ph; ++y)
                    if (!ci_put_row(&hd, q + y * stride + 1, pw, out, y0 + y * dy, x0, dx)) { r = CI_E_PALETTE; goto fail; }
                q += ph * stride;
            }
            if (!hd.interlace) break;
        }
    }
    ci_free(z);
    ci_free(raw);
    return CI_OK;
fail:
    if (z) ci_free(z);
    if (raw) ci_free(raw);
    if (out->px) ci_free(out->px);
    out->px = 0; out->w = out->h = 0;
    return r;
}

/* ------------------------------------------------------------------------------------------------ deflate (fixed Huffman) */
typedef struct { ci_u8* buf; ci_u32 cap, n; ci_u32 bitbuf; int bitcnt; int err; } ci_bw;
static void ci_put(ci_bw* w, ci_u32 v, int nbits) {       /* LSB first */
    w->bitbuf |= v << w->bitcnt;
    w->bitcnt += nbits;
    while (w->bitcnt >= 8) {
        if (w->n >= w->cap) { w->err = 1; return; }
        w->buf[w->n++] = (ci_u8)w->bitbuf;
        w->bitbuf >>= 8;
        w->bitcnt -= 8;
    }
}
static void ci_put_rev(ci_bw* w, ci_u32 code, int len) {  /* Huffman codes go MSB first */
    ci_u32 r = 0;
    int i;
    for (i = 0; i < len; ++i) r |= ((code >> i) & 1u) << (len - 1 - i);
    ci_put(w, r, len);
}
static void ci_put_lit(ci_bw* w, int sym) {
    if (sym < 144) ci_put_rev(w, 0x30u + (ci_u32)sym, 8);
    else if (sym < 256) ci_put_rev(w, 0x190u + (ci_u32)(sym - 144), 9);
    else if (sym < 280) ci_put_rev(w, (ci_u32)(sym - 256), 7);
    else ci_put_rev(w, 0xC0u + (ci_u32)(sym - 280), 8);
}
static void ci_put_match(ci_bw* w, ci_u32 len, ci_u32 dist) {
    int i;
    for (i = 28; i >= 0; --i) if (len >= ci_lbase[i]) break;
    ci_put_lit(w, 257 + i);
    if (ci_lext[i]) ci_put(w, len - ci_lbase[i], ci_lext[i]);
    for (i = 29; i >= 0; --i) if (dist >= ci_dbase[i]) break;
    ci_put_rev(w, (ci_u32)i, 5);
    if (ci_dext[i]) ci_put(w, dist - ci_dbase[i], ci_dext[i]);
}
/* zlib stream of data into a new buffer; returns its length (0 on failure). One fixed-Huffman block. */
static ci_u32 ci_deflate_zlib(const ci_u8* data, ci_u32 n, ci_u8** out) {
    enum { HBITS = 15, HSIZE = 1 << 15, WIN = 32768, MAXCHAIN = 48 };
    ci_bw w;
    ci_u32* head = (ci_u32*)ci_malloc(HSIZE * 4);
    ci_u32* prev = (ci_u32*)ci_malloc(WIN * 4);
    ci_u32 i = 0, k;
    ci_memset(&w, 0, sizeof w);
    w.cap = n + (n >> 3) + 1024;               /* fixed codes never take more than 9/8 of the input + header */
    w.buf = (ci_u8*)ci_malloc(w.cap);
    *out = 0;
    if (!head || !prev || !w.buf) { if (head) ci_free(head); if (prev) ci_free(prev); if (w.buf) ci_free(w.buf); return 0; }
    for (k = 0; k < HSIZE; ++k) head[k] = 0xFFFFFFFFu;
    w.buf[0] = 0x78; w.buf[1] = 0x9C; w.n = 2;
    ci_put(&w, 1, 1);           /* last block */
    ci_put(&w, 1, 2);           /* fixed Huffman */
    while (i < n) {
        ci_u32 best_len = 0, best_dist = 0;
        if (i + 2 < n) {
            ci_u32 h = (((ci_u32)data[i] << 10) ^ ((ci_u32)data[i + 1] << 5) ^ data[i + 2]) & (HSIZE - 1);
            ci_u32 cand = head[h];
            int chain = MAXCHAIN;
            while (cand != 0xFFFFFFFFu && i - cand <= WIN - 1 && chain-- > 0) {
                ci_u32 l = 0, maxl = n - i < 258 ? n - i : 258;
                while (l < maxl && data[cand + l] == data[i + l]) ++l;
                if (l > best_len) { best_len = l; best_dist = i - cand; if (l == maxl) break; }
                {
                    ci_u32 nx = prev[cand & (WIN - 1)];
                    if (nx == 0xFFFFFFFFu || nx >= cand) break;
                    cand = nx;
                }
            }
            prev[i & (WIN - 1)] = head[h];
            head[h] = i;
        }
        if (best_len >= 3) {
            ci_put_match(&w, best_len, best_dist);
            for (k = 1; k < best_len; ++k) {           /* the skipped positions go in the hash too */
                ci_u32 p = i + k;
                if (p + 2 < n) {
                    ci_u32 h = (((ci_u32)data[p] << 10) ^ ((ci_u32)data[p + 1] << 5) ^ data[p + 2]) & (HSIZE - 1);
                    prev[p & (WIN - 1)] = head[h];
                    head[h] = p;
                }
            }
            i += best_len;
        } else {
            ci_put_lit(&w, data[i]);
            ++i;
        }
        if (w.err) break;
    }
    ci_put_lit(&w, 256);
    if (w.bitcnt) ci_put(&w, 0, 8 - w.bitcnt);
    ci_free(head);
    ci_free(prev);
    if (w.err || w.n + 4 > w.cap) { ci_free(w.buf); return 0; }
    ci_put32(w.buf + w.n, ci_adler(data, n));
    w.n += 4;
    *out = w.buf;
    return w.n;
}

/* ------------------------------------------------------------------------------------------------ PNG encode */
static ci_u32 ci_chunk(ci_u8* out, ci_u32 n, const char* type, const ci_u8* data, ci_u32 len) {
    ci_put32(out + n, len);
    out[n + 4] = (ci_u8)type[0]; out[n + 5] = (ci_u8)type[1]; out[n + 6] = (ci_u8)type[2]; out[n + 7] = (ci_u8)type[3];
    if (len) ci_memcpy(out + n + 8, data, len);
    ci_put32(out + n + 8 + len, ci_crc(0, out + n + 4, len + 4));
    return n + 12 + len;
}
/* RGBA picture -> the plainest PNG (signature, IHDR, IDAT, IEND), checked by decoding it again.
 * *out allocated with ci_malloc. Returns CI_OK. */
static int ci_png_encode(const ci_img* im, ci_u8** out, ci_u32* out_n) {
    ci_u32 stride = im->w * 4, rawn = im->h * (stride + 1), y, x, zn;
    ci_u8* raw = (ci_u8*)ci_malloc(rawn);
    ci_u8* z = 0;
    ci_u8* png;
    ci_u8 ihdr[13];
    ci_u32 n;
    *out = 0; *out_n = 0;
    if (!raw) return CI_E_MEMORY;
    for (y = 0; y < im->h; ++y) {
        const ci_u8* c = im->px + y * stride;
        const ci_u8* p = y ? im->px + (y - 1) * stride : 0;
        ci_u32 best = 0xFFFFFFFFu;
        int bf = 0, f;
        for (f = 0; f < 5; ++f) {                   /* the filter with the smallest sum of |signed bytes| */
            ci_u32 sum = 0;
            for (x = 0; x < stride && sum < best; ++x) {
                int a = x >= 4 ? c[x - 4] : 0, b = p ? p[x] : 0, d = (p && x >= 4) ? p[x - 4] : 0, v;
                switch (f) {
                case 0: v = c[x]; break;
                case 1: v = c[x] - a; break;
                case 2: v = c[x] - b; break;
                case 3: v = c[x] - ((a + b) >> 1); break;
                default: v = c[x] - ci_paeth(a, b, d); break;
                }
                v &= 0xFF;
                sum += (ci_u32)(v < 128 ? v : 256 - v);
            }
            if (sum < best) { best = sum; bf = f; }
        }
        {
            ci_u8* o = raw + y * (stride + 1);
            o[0] = (ci_u8)bf;
            for (x = 0; x < stride; ++x) {
                int a = x >= 4 ? c[x - 4] : 0, b = p ? p[x] : 0, d = (p && x >= 4) ? p[x - 4] : 0, v;
                switch (bf) {
                case 0: v = c[x]; break;
                case 1: v = c[x] - a; break;
                case 2: v = c[x] - b; break;
                case 3: v = c[x] - ((a + b) >> 1); break;
                default: v = c[x] - ci_paeth(a, b, d); break;
                }
                o[1 + x] = (ci_u8)v;
            }
        }
    }
    zn = ci_deflate_zlib(raw, rawn, &z);
    ci_free(raw);
    if (!zn) return CI_E_MEMORY;
    png = (ci_u8*)ci_malloc(8 + 25 + 12 + zn + 12);
    if (!png) { ci_free(z); return CI_E_MEMORY; }
    {
        static const ci_u8 sig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
        ci_memcpy(png, sig, 8);
    }
    ci_put32(ihdr, im->w); ci_put32(ihdr + 4, im->h);
    ihdr[8] = 8; ihdr[9] = 6; ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;
    n = ci_chunk(png, 8, "IHDR", ihdr, 13);
    n = ci_chunk(png, n, "IDAT", z, zn);
    n = ci_chunk(png, n, "IEND", 0, 0);
    ci_free(z);
    /* proof: the written file gives back exactly the same pixels */
    {
        ci_img back;
        int r = ci_png_decode(png, n, &back);
        ci_u32 i, tot = im->w * im->h * 4;
        int same = r == CI_OK && back.w == im->w && back.h == im->h;
        for (i = 0; same && i < tot; ++i) if (back.px[i] != im->px[i]) same = 0;
        if (back.px) ci_free(back.px);
        if (!same) { ci_free(png); return CI_E_VERIFY; }
    }
    *out = png;
    *out_n = n;
    return CI_OK;
}

/* ------------------------------------------------------------------------------------------------ the car in a picture */
/* box of the pixels with alpha > thr; 0 if none */
static int ci_bbox(const ci_img* im, ci_u8 thr, ci_box* b) {
    ci_u32 x, y;
    int any = 0;
    b->x0 = im->w; b->y0 = im->h; b->x1 = 0; b->y1 = 0;
    for (y = 0; y < im->h; ++y) {
        const ci_u8* r = im->px + y * im->w * 4;
        for (x = 0; x < im->w; ++x)
            if (r[x * 4 + 3] > thr) {
                any = 1;
                if (x < b->x0) b->x0 = x;
                if (x + 1 > b->x1) b->x1 = x + 1;
                if (y < b->y0) b->y0 = y;
                if (y + 1 > b->y1) b->y1 = y + 1;
            }
    }
    return any;
}
/* 1 if at least 2% of the pixels are fully transparent (a cut-out car on a transparent background) */
static int ci_transparent(const ci_img* im) {
    ci_u32 i, tot = im->w * im->h, n = 0;
    for (i = 0; i < tot; ++i) if (im->px[i * 4 + 3] == 0) ++n;
    return n * 50u >= tot;
}

/* weights of one axis: for every output pixel the first source pixel, how many, and weights summing to 16384 */
typedef struct { ci_u32* first; ci_u32* count; ci_u16* w; ci_u32 maxn; } ci_axis;
static void ci_axis_free(ci_axis* a) {
    if (a->first) ci_free(a->first);
    if (a->count) ci_free(a->count);
    if (a->w) ci_free(a->w);
}
static int ci_axis_make(ci_axis* a, ci_u32 src, ci_u32 dst) {
    ci_u32 i;
    a->maxn = dst < src ? ci_udiv(src + dst - 1, dst) + 1 : 2;
    a->first = (ci_u32*)ci_malloc(dst * 4);
    a->count = (ci_u32*)ci_malloc(dst * 4);
    a->w = (ci_u16*)ci_malloc(dst * a->maxn * 2);
    if (!a->first || !a->count || !a->w) { ci_axis_free(a); a->first = 0; a->count = 0; a->w = 0; return 0; }
    for (i = 0; i < dst; ++i) {
        ci_u16* wt = a->w + i * a->maxn;
        if (dst < src) {
            /* area average: output pixel i covers [i*src, (i+1)*src) in units of 1/dst of a source pixel */
            ci_u32 lo = i * src, hi = (i + 1) * src, j0 = ci_udiv(lo, dst), j, n = 0, sum = 0, big = 0;
            for (j = j0; j * dst < hi && j < src && n < a->maxn; ++j) {
                ci_u32 s0 = j * dst, s1 = s0 + dst, ov = (s1 < hi ? s1 : hi) - (s0 > lo ? s0 : lo);
                wt[n] = (ci_u16)ci_udiv(ov * 16384u + (src >> 1), src);
                sum += wt[n];
                if (wt[n] > wt[big]) big = n;
                ++n;
            }
            if (n) wt[big] = (ci_u16)(wt[big] + 16384u - sum);   /* exact total */
            a->first[i] = j0;
            a->count[i] = n;
        } else {
            /* bilinear: centre of output pixel i in source units is (2i+1)*src/(2dst) - 1/2 */
            ci_u32 c2 = (2 * i + 1) * src, half = dst;       /* centre*2dst + dst; compared with j*2dst + dst */
            ci_u32 j0, frac;
            if (c2 <= half) { a->first[i] = 0; a->count[i] = 1; wt[0] = 16384; continue; }
            c2 -= half;                                      /* (centre - 1/2) * 2dst, >= 0 */
            j0 = ci_udiv(c2, 2 * dst);
            frac = c2 - j0 * 2 * dst;
            if (j0 + 1 >= src) { a->first[i] = src - 1; a->count[i] = 1; wt[0] = 16384; continue; }
            wt[1] = (ci_u16)ci_udiv(frac * 16384u + dst, 2 * dst);
            wt[0] = (ci_u16)(16384u - wt[1]);
            a->first[i] = j0;
            a->count[i] = 2;
        }
    }
    return 1;
}
/* resample a region of src (premultiplied inside) to dw x dh; result straight-alpha RGBA */
static int ci_resample(const ci_img* src, const ci_box* r, ci_u32 dw, ci_u32 dh, ci_img* out) {
    ci_u32 sw = r->x1 - r->x0, sh = r->y1 - r->y0, x, y, k, c;
    ci_axis ax, ay;
    ci_u32* mid;
    ci_memset(&ax, 0, sizeof ax);
    ci_memset(&ay, 0, sizeof ay);
    out->w = dw; out->h = dh; out->px = (ci_u8*)ci_malloc(dw * dh * 4);
    mid = (ci_u32*)ci_malloc(dw * sh * 4 * 4);
    if (!out->px || !mid || !ci_axis_make(&ax, sw, dw) || !ci_axis_make(&ay, sh, dh)) {
        if (out->px) ci_free(out->px);
        if (mid) ci_free(mid);
        ci_axis_free(&ax); ci_axis_free(&ay);
        out->px = 0;
        return CI_E_MEMORY;
    }
    /* horizontal pass on premultiplied values; mid keeps value*64 (max 255*64) */
    for (y = 0; y < sh; ++y) {
        const ci_u8* row = src->px + ((r->y0 + y) * src->w + r->x0) * 4;
        for (x = 0; x < dw; ++x) {
            ci_u32 acc[4] = {0, 0, 0, 0};
            const ci_u16* wt = ax.w + x * ax.maxn;
            for (k = 0; k < ax.count[x]; ++k) {
                const ci_u8* p = row + (ax.first[x] + k) * 4;
                ci_u32 a = p[3], ww = wt[k];
                acc[0] += ww * ((p[0] * a + 127u) / 255u);
                acc[1] += ww * ((p[1] * a + 127u) / 255u);
                acc[2] += ww * ((p[2] * a + 127u) / 255u);
                acc[3] += ww * a;
            }
            for (c = 0; c < 4; ++c) mid[(y * dw + x) * 4 + c] = (acc[c] + 128u) >> 8;   /* *16384 -> *64 */
        }
    }
    /* vertical pass, then back to straight alpha */
    for (y = 0; y < dh; ++y) {
        const ci_u16* wt = ay.w + y * ay.maxn;
        for (x = 0; x < dw; ++x) {
            ci_u32 acc[4] = {0, 0, 0, 0};
            ci_u8* o = out->px + (y * dw + x) * 4;
            for (k = 0; k < ay.count[y]; ++k) {
                const ci_u32* m = mid + ((ay.first[y] + k) * dw + x) * 4;
                ci_u32 ww = wt[k];
                acc[0] += ww * m[0]; acc[1] += ww * m[1]; acc[2] += ww * m[2]; acc[3] += ww * m[3];
            }
            {
                ci_u32 a = (acc[3] + (1u << 19)) >> 20, v;            /* *16384*64 -> /2^20 */
                if (a > 255) a = 255;
                o[3] = (ci_u8)a;
                for (c = 0; c < 3; ++c) {
                    if (!a) { o[c] = 0; continue; }
                    v = (acc[c] + (1u << 19)) >> 20;                  /* premultiplied, 0..255 */
                    v = ci_udiv(v * 255u + (a >> 1), a);
                    o[c] = (ci_u8)(v > 255 ? 255 : v);
                }
            }
        }
    }
    ci_free(mid);
    ci_axis_free(&ax); ci_axis_free(&ay);
    return CI_OK;
}

/* The car of src placed like the car of the factory picture (same size of picture tw x th):
 * scale = the largest that keeps the car (alpha > solid_thr) inside the factory car's box, centred horizontally on
 * it, standing on its bottom line. Everything visible of src (alpha > 0) is scaled with the car. */
#define CI_SOLID 128
static int ci_fit(const ci_img* src, const ci_box* factory_car, ci_u32 tw, ci_u32 th, ci_img* out) {
    ci_box car, all;
    ci_u32 cw, chh, fw, fh, num, den, dw, dh, x, y;
    int ox, oy;
    ci_img part;
    int r;
    out->px = 0; out->w = tw; out->h = th;
    if (!ci_bbox(src, CI_SOLID, &car) || !ci_bbox(src, 0, &all)) return CI_E_EMPTY;
    if (!ci_transparent(src)) return CI_E_OPAQUE;
    cw = car.x1 - car.x0; chh = car.y1 - car.y0;
    fw = factory_car->x1 - factory_car->x0; fh = factory_car->y1 - factory_car->y0;
    if (!cw || !chh || !fw || !fh) return CI_E_EMPTY;
    /* scale = num/den: width-limited or height-limited */
    if (fw * chh <= fh * cw) { num = fw; den = cw; }             /* both below 4096 * 4096 */
    else { num = fh; den = chh; }
    dw = ci_muldiv(all.x1 - all.x0, num, den);
    dh = ci_muldiv(all.y1 - all.y0, num, den);
    if (dw < 1) dw = 1;
    if (dh < 1) dh = 1;
    if (dw > 4 * tw || dh > 4 * th) return CI_E_TOO_BIG;
    r = ci_resample(src, &all, dw, dh, &part);
    if (r) return r;
    /* where the car lands: its centre on the factory car's centre, its bottom on the factory car's bottom */
    {
        int car_cx_in_part = (int)ci_muldiv((car.x0 - all.x0) * 2 + cw, num, den);  /* *2 */
        int car_bottom_in_part = (int)ci_muldiv(car.y1 - all.y0, num, den);
        ox = (int)(factory_car->x0 + factory_car->x1) / 2 - car_cx_in_part / 2;
        oy = (int)factory_car->y1 - car_bottom_in_part;
    }
    out->px = (ci_u8*)ci_malloc(tw * th * 4);
    if (!out->px) { ci_free(part.px); return CI_E_MEMORY; }
    ci_memset(out->px, 0, tw * th * 4);
    for (y = 0; y < dh; ++y) {
        int ty = oy + (int)y;
        if (ty < 0 || ty >= (int)th) continue;
        for (x = 0; x < dw; ++x) {
            int tx = ox + (int)x;
            if (tx < 0 || tx >= (int)tw) continue;
            ci_memcpy(out->px + ((ci_u32)ty * tw + (ci_u32)tx) * 4, part.px + (y * dw + x) * 4, 4);
        }
    }
    ci_free(part.px);
    return CI_OK;
}

#endif
