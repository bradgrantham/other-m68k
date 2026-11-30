/* bmp.h: BMP files onto the 320x240 framebuffer (in build/libsys.a; see bmp.c).
 *
 *     struct bmp b;
 *     const char *err = bmp_open(&b, "PHOTO.BMP");           // NULL, or an error string
 *     int dw, dh; bmp_fit(b.w, b.h, 320, 240, 0, &dw, &dh);  // letterbox (1: stretch)
 *     struct bmp_target t = { page, 320, (320 - dw) / 2, (240 - dh) / 2 };
 *     err = bmp_show(&b, dw, dh, &t);                        // stream, scale, dither, write
 *     fclose(b.f);
 *
 * bmp_show reads the pixel rows from b->f (left positioned by bmp_open), scales them to
 * dw x dh with a separable box filter, brings each pixel inside the colours the screen
 * can show and Floyd-Steinberg dithers them to the board's bytes (hue, saturation,
 * luminance: generated/palette.h says what each looks like) into t->fb at (t->ox, t->oy),
 * t->stride bytes per line.  Rows outside the target are the caller's problem: dw + ox
 * and dh + oy must fit.  Uses malloc for its row buffers (about 8 x the source row) and
 * frees them.  bmp_show_raw copies a headerless file of W*H page bytes (as written by the
 * host build of bmpview) instead. */
#ifndef BMP_H
#define BMP_H
#include <stdio.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct bmp {
    FILE    *f;
    int32_t  w, h;
    int      topdown;
    unsigned bpp;
    uint32_t compression;
    uint32_t data_off;
    uint32_t stride;            /* bytes per stored row (padded to 4) */
    uint32_t mask[3];           /* bit fields for 16/32 bpp */
    unsigned shift[3], bits[3];
    uint32_t pal[256];          /* 0x00RRGGBB */
    unsigned npal;
    uint32_t xppm, yppm;        /* pixels per meter across and down, as the file says (0: it does not) */
};

struct bmp_target {
    uint8_t *fb;            /* destination page (row 0 at fb) */
    int      stride;        /* bytes per line */
    int      ox, oy;        /* placement of the scaled image */
};

const char *bmp_open(struct bmp *b, const char *path);                  /* NULL or an error string */
void        bmp_decode_row(const struct bmp *b, const uint8_t *raw, uint8_t *rgb);   /* one stored row -> RGB888 */
const char *bmp_show(struct bmp *b, int dw, int dh, struct bmp_target *t);
const char *bmp_show_raw(FILE *f, long size, struct bmp_target *t, int W, int H);
void        bmp_fit(int w, int h, int W, int H, int stretch, int *dw, int *dh);   /* aspect-preserving size */
/* bmp_fit for a file that says its pixels are not square (xppm != yppm; the files
 * gfx_save_bmp writes do), onto pixels dst_num / dst_den as wide as they are high
 * (gfx_aspect: 6/7 at 320 a line, 3/7 at 640). A file that says nothing, or says square,
 * is fitted as bmp_fit does, taking its pixels to be the shape of the screen's. */
void        bmp_fit_file(const struct bmp *b, int W, int H, int dst_num, int dst_den, int stretch, int *dw, int *dh);

#ifdef __cplusplus
}
#endif

#endif
