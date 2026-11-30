/* gfx_core.c: surfaces, the clip rectangle, runs of pixels, rectangles, the pen and lines
 * (gfx.h). The short pieces every shape is made of are in line in gfx_impl.h. */
#include <string.h>
#include "gfx_impl.h"

int gfx_stride(int w, int format)
{
    return format == GFX_WIDE ? (w + 1) >> 1 : w;
}

void gfx_buffer(struct gfx_surface *s, void *mem, int w, int h, int format)
{
    s->pix = mem;
    s->w = (int16_t)w;
    s->h = (int16_t)h;
    s->format = format == GFX_WIDE ? GFX_WIDE : GFX_COLOR;
    s->stride = (int16_t)gfx_stride(w, s->format);
    s->pen_w = s->pen_h = 1;
    s->font = s->format == GFX_WIDE ? GFX_FONT_8X10 : GFX_FONT_6X10;
    s->text_kx = s->text_ky = 1;
    gfx_unclip(s);
}

void gfx_unclip(struct gfx_surface *s)
{
    s->cx0 = s->cy0 = 0;
    s->cx1 = s->w;
    s->cy1 = s->h;
}

void gfx_clip(struct gfx_surface *s, int x, int y, int w, int h)
{
    int32_t x1 = (int32_t)x + w, y1 = (int32_t)y + h;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x1 > s->w) x1 = s->w;
    if (y1 > s->h) y1 = s->h;
    if (x1 < x) x1 = x;                         /* empty: nothing is drawn */
    if (y1 < y) y1 = y;
    s->cx0 = (int16_t)x; s->cy0 = (int16_t)y;
    s->cx1 = (int16_t)x1; s->cy1 = (int16_t)y1;
}

void gfx_pen(struct gfx_surface *s, int w, int h)
{
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    if (w > GFX_PEN_MAX) w = GFX_PEN_MAX;
    if (h > GFX_PEN_MAX) h = GFX_PEN_MAX;
    s->pen_w = (uint8_t)w;
    s->pen_h = (uint8_t)h;
}

void gfx_aspect(const struct gfx_surface *s, int *num, int *den)
{
    *num = s->format == GFX_WIDE ? 3 : 6;
    *den = 7;
}

#ifdef __m68k__
uint8_t *gfx__fill52(uint8_t *p, uint32_t v, int32_t n);
/* gfx__fill52: as many whole 52-byte pieces as fit in n bytes at p (even), filled with the
 * long word v; returns where that got to. d1-d7 and a1-a6 all hold the value,
 * and each movem stores the thirteen of them. The result comes back in a0 and d0, as the
 * compiler expects of a pointer. */
__asm__(
    "	.text\n"
    "	.even\n"
    "	.globl	gfx__fill52\n"
    "gfx__fill52:\n"
    "	movem.l	%d2-%d7/%a2-%a6,-(%sp)\n"
    "	movea.l	48(%sp),%a0\n"                 /* p */
    "	move.l	52(%sp),%d1\n"                 /* v */
    "	move.l	56(%sp),%d0\n"                 /* n */
    "	move.l	%d1,%d2\n	move.l	%d1,%d3\n	move.l	%d1,%d4\n"
    "	move.l	%d1,%d5\n	move.l	%d1,%d6\n	move.l	%d1,%d7\n"
    "	movea.l	%d1,%a1\n	movea.l	%d1,%a2\n	movea.l	%d1,%a3\n"
    "	movea.l	%d1,%a4\n	movea.l	%d1,%a5\n	movea.l	%d1,%a6\n"
    "	bra.s	2f\n"
    "1:	movem.l	%d1-%d7/%a1-%a6,(%a0)\n"       /* 13 longs = 52 bytes */
    "	lea	52(%a0),%a0\n"
    "2:	sub.l	#52,%d0\n"
    "	bcc.s	1b\n"
    "	move.l	%a0,%d0\n"
    "	movem.l	(%sp)+,%d2-%d7/%a2-%a6\n"
    "	rts\n");
#endif

void gfx__fill_big(uint8_t *p, int32_t n, int c)
{
    if (n <= 0) return;
#ifdef __m68k__
    if (n >= 64) {
        if ((uintptr_t)p & 1) { *p++ = (uint8_t)c; n--; }
        uint32_t v = (uint8_t)c;
        v |= v << 8;
        v |= v << 16;
        uint8_t *q = gfx__fill52(p, v, n);
        n -= (int32_t)(q - p);
        p = q;
        if (n == 0) return;
    }
#else
    while (n > 30000) { gfx__fill(p, 30000, c); p += 30000; n -= 30000; }
#endif
    gfx__fill(p, (int)n, c);                    /* what is left: under 52 bytes on the 68000 */
}

/* ---- exact pixels ---- */

void gfx_pixel(struct gfx_surface *s, int x, int y, int c)
{
    if (x < s->cx0 || x >= s->cx1 || y < s->cy0 || y >= s->cy1) return;
    int wide = s->format == GFX_WIDE;
    gfx__plot_at(gfx__row(s, y), wide, x, wide ? c & 15 : c);
}

int gfx_get(const struct gfx_surface *s, int x, int y)
{
    if (x < 0 || x >= s->w || y < 0 || y >= s->h) return -1;
    return gfx__read(s, x, y);
}

void gfx_frect(struct gfx_surface *s, int x, int y, int w, int h, int c)
{
    int32_t x1 = (int32_t)x + w, y1 = (int32_t)y + h;      /* one past the end */
    if (x < s->cx0) x = s->cx0;
    if (y < s->cy0) y = s->cy0;
    if (x1 > s->cx1) x1 = s->cx1;
    if (y1 > s->cy1) y1 = s->cy1;
    if (x >= x1 || y >= y1) return;
    int wide = s->format == GFX_WIDE, n = (int)(x1 - x), lines = (int)(y1 - y), stride = s->stride;
    uint8_t *row = gfx__row(s, y);
    if (wide) c &= 15;
    else if (n == 1) {                          /* a vertical line: a byte a line */
        row += x;
        do { *row = (uint8_t)c; row += stride; } while (--lines);
        return;
    }
    if (n == stride * (wide ? 2 : 1)) {         /* whole lines, one after another: one run of bytes */
        gfx__fill_big(row, (int32_t)(gfx__row(s, y + lines) - row), wide ? c * 0x11 : c);
        return;
    }
    if (!wide && n >= GFX__BIG) {
        row += x;
        do { gfx__fill_big(row, n, c); row += stride; } while (--lines);
        return;
    }
    do { gfx__run_at(row, wide, x, n, c); row += stride; } while (--lines);
}

void gfx_clear(struct gfx_surface *s, int c)
{
    gfx_frect(s, s->cx0, s->cy0, s->cx1 - s->cx0, s->cy1 - s->cy0, c);
}

void gfx_hline(struct gfx_surface *s, int x, int y, int n, int c)
{
    if (n > 0) gfx__span(s, x, x + n - 1, y, c);
}

void gfx_vline(struct gfx_surface *s, int x, int y, int n, int c)
{
    gfx_frect(s, x, y, 1, n, c);
}

/* ---- the pen ---- */

/* The pen at one point. Inside the clip, on a color surface, it is a few bytes written
 * here; otherwise it is a rectangle like any other. */
static inline void stamp(struct gfx_surface *s, int x, int y, int pw, int ph, int c)
{
    if (s->format != GFX_WIDE && x >= s->cx0 && y >= s->cy0 && x + pw <= s->cx1 && y + ph <= s->cy1) {
        uint8_t *p = gfx__row(s, y) + x;
        int skip = s->stride - pw;
        do {
            int k = pw;
            do *p++ = (uint8_t)c; while (--k);
            p += skip;
        } while (--ph);
        return;
    }
    gfx_frect(s, x, y, pw, ph, c);
}

void gfx_dot(struct gfx_surface *s, int x, int y, int c)
{
    if (s->pen_w == 1 && s->pen_h == 1) gfx_pixel(s, x, y, c);
    else gfx_frect(s, x, y, s->pen_w, s->pen_h, c);
}

void gfx_line(struct gfx_surface *s, int x0, int y0, int x1, int y1, int c)
{
    int pw = s->pen_w, ph = s->pen_h;
    if (y0 == y1) {                             /* the common cases as rectangles */
        if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
        gfx_frect(s, x0, y0, x1 - x0 + pw, ph, c);
        return;
    }
    if (x0 == x1) {
        if (y0 > y1) { int t = y0; y0 = y1; y1 = t; }
        gfx_frect(s, x0, y0, pw, y1 - y0 + ph, c);
        return;
    }
    /* Bresenham, always from the upper end, so a line is the same pixels whichever way
     * round its ends are given. */
    if (y0 > y1) { int t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; }
    int32_t dx = (int32_t)x1 - x0, dy = (int32_t)y1 - y0;
    int sx = dx < 0 ? -1 : 1;
    if (dx < 0) dx = -dx;
    int plain = pw == 1 && ph == 1;
    int32_t major = dx >= dy ? dx : dy, minor = dx >= dy ? dy : dx, e = major >> 1;
    int32_t n = major + 1;                      /* pixels */
    if (plain && x0 >= s->cx0 && x0 < s->cx1 && x1 >= s->cx0 && x1 < s->cx1 && y0 >= s->cy0 && y1 < s->cy1) {
        /* all of it is inside: no test at each pixel, and the address is stepped */
        int wide = s->format == GFX_WIDE, stride = s->stride;
        uint8_t *row = gfx__row(s, y0);
        if (!wide) {
            uint8_t *p = row + x0;
            if (dx >= dy) {                     /* one pixel a column */
                do { *p = (uint8_t)c; p += sx; if ((e -= minor) < 0) { e += major; p += stride; } } while (--n);
            } else {                            /* one pixel a line */
                do { *p = (uint8_t)c; p += stride; if ((e -= minor) < 0) { e += major; p += sx; } } while (--n);
            }
            return;
        }
        c &= 15;
        if (dx >= dy) {
            do { gfx__plot_at(row, 1, x0, c); x0 += sx; if ((e -= minor) < 0) { e += major; row += stride; } } while (--n);
        } else {
            do { gfx__plot_at(row, 1, x0, c); row += stride; if ((e -= minor) < 0) { e += major; x0 += sx; } } while (--n);
        }
        return;
    }
    if (!plain && s->format != GFX_WIDE) {
        /* a pen on a color surface, all of it inside: the same, a few bytes at each point */
        int xa = x0 < x1 ? x0 : x1, xb = x0 < x1 ? x1 : x0;
        if (xa >= s->cx0 && xb + pw <= s->cx1 && y0 >= s->cy0 && y1 + ph <= s->cy1) {
            int stride = s->stride, flat = dx >= dy;
            uint8_t *p = gfx__row(s, y0) + x0;
            do {
                uint8_t *q = p;
                int j = ph;
                do { int k = pw; do *q++ = (uint8_t)c; while (--k); q += stride - pw; } while (--j);
                if (flat) { p += sx; if ((e -= minor) < 0) { e += major; p += stride; } }
                else      { p += stride; if ((e -= minor) < 0) { e += major; p += sx; } }
            } while (--n);
            return;
        }
    }
    if (dx >= dy) {
        do {
            if (plain) gfx_pixel(s, x0, y0, c); else stamp(s, x0, y0, pw, ph, c);
            x0 += sx;
            if ((e -= minor) < 0) { e += major; y0++; }
        } while (--n);
    } else {
        do {
            if (plain) gfx_pixel(s, x0, y0, c); else stamp(s, x0, y0, pw, ph, c);
            y0++;
            if ((e -= minor) < 0) { e += major; x0 += sx; }
        } while (--n);
    }
}

void gfx_rect(struct gfx_surface *s, int x, int y, int w, int h, int c)
{
    int pw = s->pen_w, ph = s->pen_h;
    if (w <= 0 || h <= 0) return;
    if (w <= 2 * pw || h <= 2 * ph) { gfx_frect(s, x, y, w, h, c); return; }   /* the sides meet */
    gfx_frect(s, x, y, w, ph, c);
    gfx_frect(s, x, y + h - ph, w, ph, c);
    gfx_frect(s, x, y + ph, pw, h - 2 * ph, c);
    gfx_frect(s, x + w - pw, y + ph, pw, h - 2 * ph, c);
}

void gfx_poly(struct gfx_surface *s, const struct gfx_point *p, int n, int c)
{
    for (int i = 0; i < n; i++) {
        const struct gfx_point *q = &p[i + 1 == n ? 0 : i + 1];
        gfx_line(s, p[i].x, p[i].y, q->x, q->y, c);
    }
}
