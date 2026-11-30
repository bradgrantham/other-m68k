/* gfx_blit.c: copying rectangles between surfaces, and sprites (gfx.h). */
#include <stdlib.h>
#include <string.h>
#include "gfx_impl.h"

/* Cut the copy down to what is inside src and inside dst's clip. 0 if nothing is left. */
static int trim(const struct gfx_surface *dst, int *dx, int *dy, const struct gfx_surface *src, int *sx, int *sy, int *w, int *h)
{
    int d;
    if ((d = -*sx) > 0)              { *sx += d; *dx += d; *w -= d; }      /* left of src */
    if ((d = -*sy) > 0)              { *sy += d; *dy += d; *h -= d; }
    if ((d = dst->cx0 - *dx) > 0)    { *sx += d; *dx += d; *w -= d; }      /* left of the clip */
    if ((d = dst->cy0 - *dy) > 0)    { *sy += d; *dy += d; *h -= d; }
    if ((d = *sx + *w - src->w) > 0)   *w -= d;
    if ((d = *sy + *h - src->h) > 0)   *h -= d;
    if ((d = *dx + *w - dst->cx1) > 0) *w -= d;
    if ((d = *dy + *h - dst->cy1) > 0) *h -= d;
    return *w > 0 && *h > 0;
}

static inline void put_wide(uint8_t *row, int x, int v)
{
    uint8_t *p = row + (x >> 1);
    *p = (x & 1) ? (uint8_t)((*p & 0xF0) | v) : (uint8_t)((*p & 0x0F) | (v << 4));
}

static inline int get_wide(const uint8_t *row, int x)
{
    uint8_t b = row[x >> 1];
    return (x & 1) ? (b & 15) : (b >> 4);
}

int gfx_blit_key(struct gfx_surface *dst, int dx, int dy, const struct gfx_surface *src, int sx, int sy, int w, int h, int key)
{
    if (dst->format != src->format) return GFX_E_INVAL;
    if (!trim(dst, &dx, &dy, src, &sx, &sy, &w, &h)) return 0;

    /* Where the two overlap in the same memory, copy in the order that reads each pixel
     * before it is written: bottom line first if the copy moves down, and within a line
     * right to left if it moves right (which only matters on the same line, and does no
     * harm otherwise). */
    const uint8_t *sp = gfx__row(src, sy);
    uint8_t *dp = gfx__row(dst, dy);
    int sstep = src->stride, dstep = dst->stride;
    int back = dp > sp;
    /* might the two share memory? (two surfaces on one page do, as well as one surface) */
    int apart = gfx__row(dst, dst->h) <= src->pix || gfx__row(src, src->h) <= dst->pix;
    if (back) { sp = gfx__row(src, sy + h - 1); dp = gfx__row(dst, dy + h - 1); sstep = -sstep; dstep = -dstep; }
    int wide = dst->format == GFX_WIDE;
    if (wide) key = key < 0 ? -1 : (key & 15);

    for (; h > 0; h--, sp += sstep, dp += dstep) {
        if (!wide) {
            if (key < 0) {
                if (apart) gfx__copy(dp + dx, sp + sx, w); else memmove(dp + dx, sp + sx, (size_t)w);
                continue;
            }
            const uint8_t *a = sp + sx;
            uint8_t *b = dp + dx, k = (uint8_t)key;
            int n = w;
            if (key > 255) { memmove(b, a, (size_t)w); continue; }      /* no byte is that color */
            if (dx > sx) { a += w; b += w; do { uint8_t v = *--a; --b; if (v != k) *b = v; } while (--n); }
            else         { do { uint8_t v = *a++; if (v != k) *b = v; b++; } while (--n); }
            continue;
        }
        if (key < 0 && !((sx ^ dx) & 1)) {      /* whole bytes line up: the ends by halves, the middle at once */
            int x = dx & 1, n = w - x;
            int first = x ? get_wide(sp, sx) : -1;                     /* read both ends before anything moves */
            int last = n & 1 ? get_wide(sp, sx + w - 1) : -1;
            if (n >> 1) memmove(dp + ((dx + x) >> 1), sp + ((sx + x) >> 1), (size_t)(n >> 1));
            if (first >= 0) put_wide(dp, dx, first);
            if (last >= 0) put_wide(dp, dx + w - 1, last);
            continue;
        }
        if (apart && !((sx ^ dx) & 1)) {        /* with a key, bytes lined up: two pixels at a look */
            int x = dx & 1, n = w - x, v;
            uint8_t kh = (uint8_t)(key << 4), kl = (uint8_t)key;
            if (x && (v = get_wide(sp, sx)) != key) put_wide(dp, dx, v);
            const uint8_t *a = sp + ((sx + x) >> 1);
            uint8_t *b = dp + ((dx + x) >> 1);
            for (int m = n >> 1; m > 0; m--, a++, b++) {
                uint8_t two = *a, hi = two & 0xF0, lo = two & 0x0F;
                if (hi != kh) {
                    if (lo != kl) *b = two;
                    else *b = (uint8_t)((*b & 0x0F) | hi);
                } else if (lo != kl) *b = (uint8_t)((*b & 0xF0) | lo);
            }
            if ((n & 1) && (v = get_wide(sp, sx + w - 1)) != key) put_wide(dp, dx + w - 1, v);
            continue;
        }
        if (dx > sx) {
            for (int i = w - 1; i >= 0; i--) { int v = get_wide(sp, sx + i); if (v != key) put_wide(dp, dx + i, v); }
        } else {
            for (int i = 0; i < w; i++)      { int v = get_wide(sp, sx + i); if (v != key) put_wide(dp, dx + i, v); }
        }
    }
    return 0;
}

int gfx_blit(struct gfx_surface *dst, int dx, int dy, const struct gfx_surface *src, int sx, int sy, int w, int h)
{
    return gfx_blit_key(dst, dx, dy, src, sx, sy, w, h, GFX_CLEAR);
}

/* ---- sprites ----
 *
 * What is under a sprite is saved as whole bytes of the surface, a line at a time, and put
 * back the same way. On a wide surface that takes in the neighbor of an odd first or last
 * pixel, which is why sprites are erased in the opposite order to the one they were drawn
 * in: the neighbor goes back to what it was when this sprite was drawn. */

int gfx_sprite_init(struct gfx_sprite *sp, const struct gfx_surface *image, int key)
{
    sp->image = image;
    sp->key = key;
    size_t room = (size_t)image->h * (size_t)(image->w + 1);    /* a line of w pixels is at most w + 1 bytes */
    for (int i = 0; i < 2; i++) {
        sp->save[i].at = NULL;
        sp->save[i].mem = malloc(room);
    }
    if (!sp->save[0].mem || !sp->save[1].mem) { gfx_sprite_free(sp); return GFX_E_NOMEM; }
    return 0;
}

void gfx_sprite_free(struct gfx_sprite *sp)
{
    for (int i = 0; i < 2; i++) {
        free(sp->save[i].mem);
        sp->save[i].mem = NULL;
        sp->save[i].at = NULL;
    }
}

void gfx_sprite_draw(struct gfx_sprite *sp, int which, struct gfx_surface *s, int x, int y)
{
    struct gfx_sprite_save *v = &sp->save[which & 1];
    const struct gfx_surface *im = sp->image;
    v->at = NULL;
    if (!v->mem || im->format != s->format) return;
    int dx = x, dy = y, sx = 0, sy = 0, w = im->w, h = im->h;
    if (!trim(s, &dx, &dy, im, &sx, &sy, &w, &h)) return;
    int first, bytes;
    if (s->format == GFX_WIDE) { first = dx >> 1; bytes = ((dx + w - 1) >> 1) - first + 1; }
    else                       { first = dx; bytes = w; }
    v->at = gfx__row(s, dy) + first;
    v->bytes = (int16_t)bytes;
    v->lines = (int16_t)h;
    v->stride = s->stride;
    const uint8_t *from = v->at;
    uint8_t *to = v->mem;
    for (int i = 0; i < h; i++, from += s->stride, to += bytes) gfx__copy(to, from, bytes);
    gfx_blit_key(s, x, y, im, 0, 0, im->w, im->h, sp->key);
}

void gfx_sprite_erase(struct gfx_sprite *sp, int which)
{
    struct gfx_sprite_save *v = &sp->save[which & 1];
    if (!v->at) return;
    const uint8_t *from = v->mem;
    uint8_t *to = v->at;
    for (int i = 0; i < v->lines; i++, from += v->bytes, to += v->stride) gfx__copy(to, from, v->bytes);
    v->at = NULL;
}
