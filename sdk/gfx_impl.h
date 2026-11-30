/* gfx_impl.h: what the gfx_*.c files share. Not for programs. */
#ifndef GFX_IMPL_H
#define GFX_IMPL_H
#include "gfx.h"

/* The first byte of line y. Both factors are 16 bits, which the 68000 multiplies in one
 * instruction; a 32-bit product would be a call into the compiler's library on every line. */
static inline uint8_t *gfx__row(const struct gfx_surface *s, int y)
{
#ifdef __m68k__
    /* Said in the 68000's own words: written in C, the compiler works out that y fits in
     * 16 bits already, drops the cast and calls its 32-bit multiply all the same. */
    int32_t off = y;
    __asm__("muls.w %1,%0" : "+d" (off) : "dm" (s->stride));
    return s->pix + off;
#else
    return s->pix + (int32_t)(int16_t)y * (int32_t)s->stride;
#endif
}

static inline int gfx__read(const struct gfx_surface *s, int x, int y)
{
    const uint8_t *p = gfx__row(s, y);
    if (s->format == GFX_WIDE) { uint8_t b = p[x >> 1]; return (x & 1) ? (b & 15) : (b >> 4); }
    return p[x];
}

/* a long word and a word of pixels, at any even address (all the 68000 asks) */
typedef uint32_t __attribute__((may_alias, aligned(2))) gfx__long;
typedef uint16_t __attribute__((may_alias)) gfx__word;

/* n > 0 bytes of c where n may be large: a rectangle's lines when they are long, or a
 * whole block of lines at once (gfx_core.c). On the 68000 it stores 52 bytes an
 * instruction, at under 3 clocks a byte where gfx__fill's long words take 6. It is a call,
 * and kept out of gfx__fill, because having it in line there slowed every short run. */
void gfx__fill_big(uint8_t *p, int32_t n, int c);
#define GFX__BIG 160                    /* bytes from which the call pays */

/* n > 0 bytes of c: bytes when short, and long words, eight to a turn of the loop, when
 * not. In line everywhere, because on this machine a call and return with three arguments
 * costs about 250 clocks, as much as filling 40 pixels. */
static inline void gfx__fill(uint8_t *p, int n, int c)
{
    if (n < 12) { do *p++ = (uint8_t)c; while (--n); return; }
    if ((uintptr_t)p & 1) { *p++ = (uint8_t)c; n--; }
    uint32_t v = (uint8_t)c;
    v |= v << 8;
    v |= v << 16;
    gfx__long *q = (gfx__long *)(void *)p;
    int longs = n >> 2;
    switch (longs & 7) {                        /* the odd ones first, then eight at a time */
    case 7: *q++ = v; /* fall through */
    case 6: *q++ = v; /* fall through */
    case 5: *q++ = v; /* fall through */
    case 4: *q++ = v; /* fall through */
    case 3: *q++ = v; /* fall through */
    case 2: *q++ = v; /* fall through */
    case 1: *q++ = v; /* fall through */
    case 0: break;
    }
    for (longs >>= 3; longs > 0; longs--) {
        q[0] = v; q[1] = v; q[2] = v; q[3] = v; q[4] = v; q[5] = v; q[6] = v; q[7] = v;
        q += 8;
    }
    p = (uint8_t *)q;
    if (n & 2) { *p++ = (uint8_t)c; *p++ = (uint8_t)c; }
    if (n & 1) *p = (uint8_t)c;
}

/* n > 0 pixels from x on the line whose first byte is row; c is 0..15 on a wide surface. */
static inline void gfx__run_at(uint8_t *row, int wide, int x, int n, int c)
{
    if (!wide) { gfx__fill(row + x, n, c); return; }
    uint8_t *p = row + (x >> 1);
    if (x & 1) {                                /* starts on the right half of a byte */
        *p = (uint8_t)((*p & 0xF0) | c);
        p++;
        if (--n == 0) return;
    }
    if (n >> 1) { gfx__fill(p, n >> 1, c * 0x11); p += n >> 1; }
    if (n & 1) *p = (uint8_t)((*p & 0x0F) | (c << 4));
}

/* Fill pixels x0..x1 (both included) of line y, clipped: what every filled shape is made
 * of. In line, because a call costs more than a short run does. */
static inline void gfx__span(struct gfx_surface *s, int x0, int x1, int y, int c)
{
    if (y < s->cy0 || y >= s->cy1) return;
    if (x0 < s->cx0) x0 = s->cx0;
    if (x1 >= s->cx1) x1 = s->cx1 - 1;
    if (x0 > x1) return;
    int wide = s->format == GFX_WIDE;
    gfx__run_at(gfx__row(s, y), wide, x0, x1 - x0 + 1, wide ? c & 15 : c);
}

static inline int gfx__read_at(const uint8_t *row, int wide, int x)
{
    if (!wide) return row[x];
    uint8_t b = row[x >> 1];
    return (x & 1) ? (b & 15) : (b >> 4);
}

static inline void gfx__plot_at(uint8_t *row, int wide, int x, int c)     /* c is 0..15 on a wide surface */
{
    if (!wide) row[x] = (uint8_t)c;
    else {
        uint8_t *p = row + (x >> 1);
        *p = (x & 1) ? (uint8_t)((*p & 0xF0) | c) : (uint8_t)((*p & 0x0F) | (c << 4));
    }
}

/* n > 0 bytes that do not overlap. Short rows (a sprite's) by words or bytes here; a call
 * to memcpy costs more than they do. */
void *memcpy(void *, const void *, __SIZE_TYPE__);
static inline void gfx__copy(uint8_t *d, const uint8_t *s, int n)
{
    if (n > 40) { memcpy(d, s, (__SIZE_TYPE__)n); return; }
    if (!(((uintptr_t)d | (uintptr_t)s) & 1)) {
        const gfx__word *sw = (const gfx__word *)(const void *)s;
        gfx__word *dw = (gfx__word *)(void *)d;
        for (int k = n >> 1; k > 0; k--) *dw++ = *sw++;
        if (n & 1) *(uint8_t *)dw = *(const uint8_t *)sw;
        return;
    }
    do *d++ = *s++; while (--n);
}

#endif
