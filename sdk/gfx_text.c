/* gfx_text.c: the BIOS's two sets of letters drawn anywhere on a surface (gfx.h).
 *
 * A letter at its own size and wholly inside the clip rectangle, which is nearly all of
 * them, is written straight into the surface's bytes, two pixels at a time where it can
 * be: a line of the letter is taken two bits at a time, and each pair picks, from a table
 * of four made once for the string, the two pixels it stands for. That is a word on a
 * color surface (when the background is solid and the letter starts on an even address)
 * and a byte on a wide one (when it starts on an even pixel). Letters that do not line up
 * go a pixel at a time, which is slower; enlarged or clipped ones are drawn as rectangles,
 * which is slower again. */
#include "gfx_impl.h"
#include "../fw/font6x10.h"
#include "../fw/font8x10.h"

#define ROWS 10                         /* both fonts */

static inline int cell_w(const struct gfx_surface *s) { return s->font == GFX_FONT_8X10 ? FONT8X10_W : FONT6X10_W; }

void gfx_text_font(struct gfx_surface *s, int font)
{
    s->font = font == GFX_FONT_8X10 ? GFX_FONT_8X10 : GFX_FONT_6X10;
}

void gfx_text_scale(struct gfx_surface *s, int kx, int ky)
{
    if (kx < 1) kx = 1;
    if (ky < 1) ky = 1;
    if (kx > 8) kx = 8;
    if (ky > 8) ky = 8;
    s->text_kx = (uint8_t)kx;
    s->text_ky = (uint8_t)ky;
}

int gfx_text_height(const struct gfx_surface *s)
{
    return ROWS * s->text_ky;
}

int gfx_text_width(const struct gfx_surface *s, const char *str)
{
    int n = 0, most = 0;
    for (; *str; str++) {
        if (*str == '\n') n = 0;
        else if (++n > most) most = n;
    }
    return most * cell_w(s) * s->text_kx;
}

/* What the string is drawn in, worked out once. pair[i] is the two pixels that the bits
 * i (0..3, the left pixel the higher bit) stand for: two bytes of a color surface, or in
 * pair[i][0] one byte of a wide one. keep[i] is, for a wide surface, the part of that byte
 * the letter leaves alone when the background is not drawn. */
struct ink {
    int     fg, bg;                     /* 0..15 on a wide surface; bg may be GFX_CLEAR */
    uint8_t pair[4][2] __attribute__((aligned(2)));
    uint8_t keep[4];
};

static void ink_set(struct ink *k, const struct gfx_surface *s, int fg, int bg)
{
    int wide = s->format == GFX_WIDE;
    if (wide) { fg &= 15; if (bg >= 0) bg &= 15; }
    k->fg = fg;
    k->bg = bg;
    for (int i = 0; i < 4; i++) {
        int l = (i & 2) ? fg : bg, r = (i & 1) ? fg : bg;       /* -1 where the background shows */
        if (wide) {
            k->pair[i][0] = (uint8_t)(((l < 0 ? 0 : l) << 4) | (r < 0 ? 0 : r));
            k->keep[i] = (uint8_t)((l < 0 ? 0xF0 : 0) | (r < 0 ? 0x0F : 0));
        } else {
            k->pair[i][0] = (uint8_t)l;
            k->pair[i][1] = (uint8_t)r;
        }
    }
}

static void glyph(struct gfx_surface *s, int x, int y, unsigned ch, const struct ink *k)
{
    int cw = cell_w(s), kx = s->text_kx, ky = s->text_ky, fg = k->fg, bg = k->bg;
    if (x >= s->cx1 || y >= s->cy1 || x + cw * kx <= s->cx0 || y + ROWS * ky <= s->cy0) return;
    const unsigned char *g = s->font == GFX_FONT_8X10 ? font8x10[ch & 127] : font6x10[ch & 127];

    if (kx != 1 || ky != 1 || x < s->cx0 || y < s->cy0 || x + cw > s->cx1 || y + ROWS > s->cy1) {
        /* enlarged, or cut by the clip: each line of the letter as runs of set and clear
         * pixels, a run as one rectangle, so a big letter costs no more runs than a small one */
        for (int r = 0; r < ROWS; r++, y += ky) {
            unsigned bits = g[r];               /* the leftmost pixel is bit cw - 1 */
            int col = 0;
            while (col < cw) {
                int on = (bits >> (cw - 1 - col)) & 1, from = col;
                do col++; while (col < cw && (int)((bits >> (cw - 1 - col)) & 1) == on);
                int c = on ? fg : bg;
                if (c != GFX_CLEAR) gfx_frect(s, x + from * kx, y, (col - from) * kx, ky, c);
            }
        }
        return;
    }

    int stride = s->stride;
    uint8_t *row = gfx__row(s, y);
    if (s->format == GFX_WIDE) {
        if (x & 1) {                            /* halves of bytes: a pixel at a time */
            for (int r = 0; r < ROWS; r++, row += stride) {
                unsigned bits = g[r];
                int px = x;
                if (!bits && bg < 0) continue;
                for (unsigned m = 1u << (cw - 1); m; m >>= 1, px++) {
                    int c = (bits & m) ? fg : bg;
                    if (c >= 0) gfx__plot_at(row, 1, px, c);
                }
            }
            return;
        }
        row += x >> 1;
#define WPAIR(sh) do { unsigned i = (bits >> (sh)) & 3; *p = (uint8_t)((*p & k->keep[i]) | k->pair[i][0]); p++; } while (0)
#define WSOLID(sh) *p++ = k->pair[(bits >> (sh)) & 3][0]
        for (int r = 0; r < ROWS; r++, row += stride) {
            unsigned bits = g[r];
            uint8_t *p = row;
            if (bg < 0) {
                if (!bits) continue;
                if (cw == 8) WPAIR(6);
                WPAIR(4); WPAIR(2); WPAIR(0);
            } else {
                if (cw == 8) WSOLID(6);
                WSOLID(4); WSOLID(2); WSOLID(0);
            }
        }
#undef WPAIR
#undef WSOLID
        return;
    }

    row += x;
    if (bg >= 0 && !((uintptr_t)row & 1) && !(stride & 1)) {     /* solid, on even addresses: a word for two pixels */
#define CPAIR(sh) *p++ = *(const gfx__word *)(const void *)k->pair[(bits >> (sh)) & 3]
        for (int r = 0; r < ROWS; r++, row += stride) {
            unsigned bits = g[r];
            gfx__word *p = (gfx__word *)(void *)row;
            if (cw == 8) CPAIR(6);
            CPAIR(4); CPAIR(2); CPAIR(0);
        }
#undef CPAIR
        return;
    }
    /* a test and a store for each pixel, written out: a loop over the bits costs about as
     * much again */
    uint8_t f = (uint8_t)fg, b = (uint8_t)bg;
#define ON(m)    if (bits & (m)) *p = f; p++
#define BOTH(m)  *p++ = (bits & (m)) ? f : b
    for (int r = 0; r < ROWS; r++, row += stride) {
        unsigned bits = g[r];
        uint8_t *p = row;
        if (bg < 0) {
            if (!bits) continue;
            if (cw == 8) { ON(0x80); ON(0x40); }
            ON(0x20); ON(0x10); ON(0x08); ON(0x04); ON(0x02); ON(0x01);
        } else {
            if (cw == 8) { BOTH(0x80); BOTH(0x40); }
            BOTH(0x20); BOTH(0x10); BOTH(0x08); BOTH(0x04); BOTH(0x02); BOTH(0x01);
        }
    }
#undef ON
#undef BOTH
}

int gfx_text(struct gfx_surface *s, int x, int y, const char *str, int fg, int bg)
{
    struct ink k;
    int x0 = x, step = cell_w(s) * s->text_kx;
    ink_set(&k, s, fg, bg);
    for (; *str; str++) {
        if (*str == '\n') { x = x0; y += ROWS * s->text_ky; continue; }
        glyph(s, x, y, (unsigned char)*str, &k);
        x += step;
    }
    return x;
}
