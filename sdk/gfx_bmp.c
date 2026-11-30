/* gfx_bmp.c: surfaces to and from BMP files (gfx.h). The reading of other people's BMP
 * files, with scaling and dithering, is bmp.c's; this adds writing, and reading back
 * exactly what was written. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gfx_impl.h"
#include "bmp.h"
#include "palette.h"

/* The shape of the pixels, as pixels per meter: 72 to the inch down, and across as many
 * more as the pixel is narrower (7/6 of that at 320 a line, 7/3 at 640). */
#define PPM_DOWN        2430
#define PPM_ACROSS(fmt) ((fmt) == GFX_WIDE ? 5670 : 2835)

static void wr32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }

int gfx_save_bmp(const struct gfx_surface *s, const char *path)
{
    int wide = s->format == GFX_WIDE;
    int ncol = wide ? 16 : 256;
    uint32_t used = (uint32_t)gfx_stride(s->w, s->format);     /* bytes of a line that hold pixels */
    uint32_t row = (used + 3) & ~3UL;                          /* a BMP line is a multiple of four */
    uint32_t off = 14 + 40 + 4 * (uint32_t)ncol;
    uint8_t hdr[14 + 40], pal[4], pad[4] = { 0, 0, 0, 0 };
    FILE *f = fopen(path, "wb");
    if (!f) return GFX_E_IO;
    memset(hdr, 0, sizeof hdr);
    hdr[0] = 'B'; hdr[1] = 'M';
    wr32(hdr + 2, off + row * (uint32_t)s->h);
    wr32(hdr + 10, off);
    wr32(hdr + 14, 40);
    wr32(hdr + 18, (uint32_t)s->w);
    wr32(hdr + 22, (uint32_t)s->h);                            /* positive: the bottom line first */
    hdr[26] = 1;
    hdr[28] = wide ? 4 : 8;
    wr32(hdr + 34, row * (uint32_t)s->h);
    wr32(hdr + 38, PPM_ACROSS(s->format));
    wr32(hdr + 42, PPM_DOWN);
    wr32(hdr + 46, (uint32_t)ncol);
    int ok = fwrite(hdr, 1, sizeof hdr, f) == sizeof hdr;
    for (int i = 0; i < ncol && ok; i++) {
        const uint8_t *c = video_rgb[i];                       /* bytes 0..15 are the grays */
        pal[0] = c[2]; pal[1] = c[1]; pal[2] = c[0]; pal[3] = 0;
        ok = fwrite(pal, 1, 4, f) == 4;
    }
    for (int y = s->h - 1; y >= 0 && ok; y--) {
        const uint8_t *p = gfx__row(s, y);
        if (wide && (s->w & 1)) {                              /* the half byte past the last pixel is not ours */
            uint8_t last = p[used - 1] & 0xF0;
            ok = (used == 1 || fwrite(p, 1, used - 1, f) == used - 1) && fwrite(&last, 1, 1, f) == 1;
        } else ok = fwrite(p, 1, used, f) == used;
        if (ok && row > used) ok = fwrite(pad, 1, row - used, f) == row - used;
    }
    if (fclose(f) != 0) ok = 0;
    return ok ? 0 : GFX_E_IO;
}

/* Is the file one gfx_save_bmp wrote from a surface of this format? */
static int own(const struct bmp *b, int format)
{
    int ncol = format == GFX_WIDE ? 16 : 256;
    if (b->compression || b->bpp != (format == GFX_WIDE ? 4u : 8u) || b->npal != (unsigned)ncol) return 0;
    for (int i = 0; i < ncol; i++) {
        const uint8_t *c = video_rgb[i];
        if (b->pal[i] != (((uint32_t)c[0] << 16) | ((uint32_t)c[1] << 8) | c[2])) return 0;
    }
    return 1;
}

int gfx_load_bmp(struct gfx_surface *s, const char *path)
{
    static struct bmp b;                                       /* over 1 KB: not on the stack */
    int rc = 0;
    const char *err = bmp_open(&b, path);
    if (err) { rc = b.f ? GFX_E_INVAL : GFX_E_IO; goto out; }
    if (own(&b, s->format)) {
        uint8_t *line = malloc(b.stride);
        if (!line) { rc = GFX_E_NOMEM; goto out; }
        struct gfx_surface one;
        gfx_buffer(&one, line, (int)b.w, 1, s->format);
        for (int i = 0; i < b.h; i++) {
            if (fread(line, 1, b.stride, b.f) != b.stride) { rc = GFX_E_IO; break; }
            int y = b.topdown ? i : (int)b.h - 1 - i;
            gfx_blit(s, s->cx0, s->cy0 + y, &one, 0, 0, (int)b.w, 1);
        }
        free(line);
    } else if (s->format == GFX_WIDE) {
        rc = GFX_E_INVAL;
    } else {
        int cw = s->cx1 - s->cx0, ch = s->cy1 - s->cy0, dw, dh, num, den;
        if (cw <= 0 || ch <= 0) goto out;
        gfx_aspect(s, &num, &den);
        bmp_fit_file(&b, cw, ch, num, den, 0, &dw, &dh);
        struct bmp_target t = { s->pix, s->stride, s->cx0 + (cw - dw) / 2, s->cy0 + (ch - dh) / 2 };
        if (bmp_show(&b, dw, dh, &t)) rc = GFX_E_INVAL;
    }
out:
    if (b.f) fclose(b.f);
    return rc;
}
