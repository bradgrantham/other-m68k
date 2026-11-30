/* bmp.c: BMP reader, streaming separable box scaler and Floyd-Steinberg dither to the
 * board's pixel (hue, saturation, luminance: HSL() in hw.h).
 * See bmp.h for the API and examples/bmpview.c for the viewer built on it.
 *
 * The file is streamed one row at a time (a 1920-wide 24-bit row is 5.8 KB, the whole
 * image would not fit in user RAM), so the scaler is separable and streaming:
 *
 *   1. each source row is decoded to RGB888 and box-filtered horizontally: source pixel x
 *      covers [x*dw, (x+1)*dw) and destination pixel d covers [d*sw, (d+1)*sw) on a common
 *      grid; the overlap lengths, scaled to 8.8 fixed point so they sum to exactly 256 per
 *      destination pixel, are precomputed once per image (struct axis), so a pixel costs
 *      three 16x16 multiplies and the normalisation is a shift;
 *   2. the resulting dw-pixel row is box-filtered vertically with a second plan into one
 *      16-bit accumulator row; whenever a destination row is complete it is normalised,
 *      brought inside what the screen can show (see "into reach"), Floyd-Steinberg
 *      dithered to the board's bytes (serpentine scan, 7/16 3/16 5/16 1/16) and written
 *      to the target.
 *
 * What a byte looks like comes from generated/palette.h, and so does the table that names
 * the nearest byte to a colour: nothing here knows the hues.
 *
 * Works for both down- and up-scaling.  Supports uncompressed BMP with 1, 4, 8 (palette),
 * 16 (555 or bit fields), 24 and 32 (xRGB or bit fields) bits per pixel, bottom-up or
 * top-down.  RLE is not supported.  Builds for the host with -DHOST. */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "bmp.h"
#include "palette.h"

#ifndef HOST
#include "syscalls.h"
#endif

/* ------------------------------------------------------------------ BMP reading */

static uint32_t rd32(const uint8_t *p) { return p[0] | (p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }

static void mask_setup(struct bmp *b, int c, uint32_t m)
{
    unsigned s = 0, n = 0;
    b->mask[c] = m;
    if (m) { while (!((m >> s) & 1)) s++; while (((m >> (s + n)) & 1) && s + n < 32) n++; }
    b->shift[c] = s; b->bits[c] = n;
}

const char *bmp_open(struct bmp *b, const char *path)
{
    uint8_t hdr[14 + 124];
    memset(b, 0, sizeof *b);
    b->f = fopen(path, "rb");
    if (!b->f) return "cannot open file";
    if (fread(hdr, 1, 14 + 4, b->f) != 18 || hdr[0] != 'B' || hdr[1] != 'M') return "not a BMP file";
    uint32_t ihsize = rd32(hdr + 14);
    if (ihsize < 40 || ihsize > 124) return "unsupported BMP header";
    if (fread(hdr + 18, 1, ihsize - 4, b->f) != ihsize - 4) return "short header";
    b->data_off = rd32(hdr + 10);
    b->w = (int32_t)rd32(hdr + 18);
    b->h = (int32_t)rd32(hdr + 22);
    b->bpp = rd16(hdr + 28);
    b->compression = rd32(hdr + 30);
    uint32_t colors_used = rd32(hdr + 46);
    b->xppm = rd32(hdr + 38);
    b->yppm = rd32(hdr + 42);
    if (b->h < 0) { b->topdown = 1; b->h = -b->h; }
    if (b->w <= 0 || b->h <= 0 || b->w > 4096 || b->h > 4096) return "bad image size (max 4096x4096)";
    if (b->compression != 0 && b->compression != 3) return "compressed BMP not supported";
    switch (b->bpp) {
    case 1: case 4: case 8:
        b->npal = colors_used ? colors_used : (1u << b->bpp);
        if (b->npal > 256) return "bad palette size";
        {
            uint8_t pe[4];
            if (fseek(b->f, 14 + (long)ihsize, SEEK_SET) != 0) return "seek failed";
            for (unsigned i = 0; i < b->npal; i++) {
                if (fread(pe, 1, 4, b->f) != 4) return "short palette";
                b->pal[i] = ((uint32_t)pe[2] << 16) | (pe[1] << 8) | pe[0];
            }
        }
        break;
    case 16:
        if (b->compression == 3) { mask_setup(b, 0, rd32(hdr + 54)); mask_setup(b, 1, rd32(hdr + 58)); mask_setup(b, 2, rd32(hdr + 62)); }
        else { mask_setup(b, 0, 0x7C00); mask_setup(b, 1, 0x03E0); mask_setup(b, 2, 0x001F); }
        break;
    case 24:
        break;
    case 32:
        if (b->compression == 3) { mask_setup(b, 0, rd32(hdr + 54)); mask_setup(b, 1, rd32(hdr + 58)); mask_setup(b, 2, rd32(hdr + 62)); }
        else { mask_setup(b, 0, 0x00FF0000); mask_setup(b, 1, 0x0000FF00); mask_setup(b, 2, 0x000000FF); }
        break;
    default:
        return "unsupported bits per pixel";
    }
    b->stride = (((uint32_t)b->w * b->bpp + 31) / 32) * 4;
    if (fseek(b->f, (long)b->data_off, SEEK_SET) != 0) return "seek failed";
    return NULL;
}

static uint8_t expand(uint32_t v, unsigned bits)      /* n-bit channel -> 8 bits */
{
    if (bits == 0) return 0;
    if (bits >= 8) return (uint8_t)(v >> (bits - 8));
    uint32_t r = v << (8 - bits);
    r |= r >> bits;                                     /* replicate */
    if (bits < 4) r |= r >> (2 * bits);
    return (uint8_t)r;
}

/* Decode one stored row (raw) into RGB888 triples (rgb), w pixels. */
void bmp_decode_row(const struct bmp *b, const uint8_t *raw, uint8_t *rgb)
{
    int w = b->w;
    switch (b->bpp) {
    case 24:
        for (int x = 0; x < w; x++, raw += 3, rgb += 3) { rgb[0] = raw[2]; rgb[1] = raw[1]; rgb[2] = raw[0]; }
        break;
    case 32:
        for (int x = 0; x < w; x++, raw += 4, rgb += 3) {
            uint32_t v = rd32(raw);
            for (int c = 0; c < 3; c++) rgb[c] = expand((v & b->mask[c]) >> b->shift[c], b->bits[c]);
        }
        break;
    case 16:
        for (int x = 0; x < w; x++, raw += 2, rgb += 3) {
            uint32_t v = rd16(raw);
            for (int c = 0; c < 3; c++) rgb[c] = expand((v & b->mask[c]) >> b->shift[c], b->bits[c]);
        }
        break;
    case 8:
        for (int x = 0; x < w; x++, rgb += 3) {
            uint32_t p = b->pal[raw[x] < b->npal ? raw[x] : 0];
            rgb[0] = p >> 16; rgb[1] = p >> 8; rgb[2] = p;
        }
        break;
    case 4:
        for (int x = 0; x < w; x++, rgb += 3) {
            unsigned i = (x & 1) ? (raw[x >> 1] & 15) : (raw[x >> 1] >> 4);
            uint32_t p = b->pal[i < b->npal ? i : 0];
            rgb[0] = p >> 16; rgb[1] = p >> 8; rgb[2] = p;
        }
        break;
    case 1:
        for (int x = 0; x < w; x++, rgb += 3) {
            unsigned i = (raw[x >> 3] >> (7 - (x & 7))) & 1;
            uint32_t p = b->pal[i < b->npal ? i : 0];
            rgb[0] = p >> 16; rgb[1] = p >> 8; rgb[2] = p;
        }
        break;
    }
}

/* ------------------------------------------------------------------ box scaling */
/* One axis of the separable box filter as a precomputed plan: destination element d is
 * the weighted sum of source elements s0[d] .. s0[d]+cnt[d]-1 with 8.8 fixed-point weights
 * w[start[d] ..] that sum to exactly 256 (largest-remainder rounding of the overlap
 * lengths), so normalising is a shift and a 16-bit accumulator never overflows
 * (256 * 255 = 65280).  The 68000 has only a 16x16->32 multiply; all operands fit. */
struct axis {
    int       sn, dn;
    uint16_t *s0, *cnt, *start;     /* [dn] */
    uint16_t *w;                    /* [sn + dn] is enough: each boundary adds one pair */
};

static inline uint16_t mul16(uint16_t a, uint16_t b) { return (uint16_t)((uint32_t)a * b); }

static int axis_build(struct axis *ax, int sn, int dn)
{
    ax->sn = sn; ax->dn = dn;
    ax->s0 = malloc((size_t)dn * sizeof *ax->s0);
    ax->cnt = malloc((size_t)dn * sizeof *ax->cnt);
    ax->start = malloc((size_t)dn * sizeof *ax->start);
    ax->w = malloc((size_t)(sn + dn) * sizeof *ax->w);
    if (!ax->s0 || !ax->cnt || !ax->start || !ax->w) return -1;
    int np = 0;
    for (int d = 0; d < dn; d++) {
        /* common grid: source s spans [s*dn, (s+1)*dn), destination d spans [d*sn, (d+1)*sn) */
        uint32_t lo = (uint32_t)d * sn, hi = lo + sn;
        int sa = (int)(lo / dn), sb = (int)((hi - 1) / dn);     /* first and last source element */
        ax->s0[d] = (uint16_t)sa; ax->cnt[d] = (uint16_t)(sb - sa + 1); ax->start[d] = (uint16_t)np;
        uint32_t sum = 0, best_rem = 0; int best = np;
        for (int si = sa; si <= sb; si++) {
            uint32_t a = (uint32_t)si * dn, b = a + dn;
            uint32_t seg = (b < hi ? b : hi) - (a > lo ? a : lo);
            uint32_t wq = seg * 256 / sn, rem = seg * 256 % sn;
            ax->w[np] = (uint16_t)wq; sum += wq;
            if (rem > best_rem) { best_rem = rem; best = np; }
            np++;
        }
        ax->w[best] += (uint16_t)(256 - sum);      /* make the weights sum to exactly 256 */
    }
    return 0;
}

static void axis_free(struct axis *ax) { free(ax->s0); free(ax->cnt); free(ax->start); free(ax->w); }

/* Horizontal pass: one decoded RGB888 row -> dw RGB888 pixels. */
__attribute__((noinline))
static void box_row(const struct axis *ax, const uint8_t *src, uint8_t *dst)
{
    int dn = ax->dn;
    const uint16_t *w = ax->w;
    for (int d = 0; d < dn; d++) {
        const uint8_t *p = src + ax->s0[d] * 3;
        int n = ax->cnt[d];
        uint16_t a0 = 128, a1 = 128, a2 = 128;            /* +0.5 for rounding */
        do {
            uint16_t wt = *w++;
            a0 += mul16(wt, p[0]); a1 += mul16(wt, p[1]); a2 += mul16(wt, p[2]);
            p += 3;
        } while (--n);
        dst[0] = (uint8_t)(a0 >> 8); dst[1] = (uint8_t)(a1 >> 8); dst[2] = (uint8_t)(a2 >> 8);
        dst += 3;
    }
}

/* Vertical pass, streaming: add row (dw RGB888 pixels) with weight wt to the 16-bit
 * accumulators; reach_row_sums normalises them when the last row is in. */
__attribute__((noinline))
static void vacc_add(uint16_t *acc, const uint8_t *row, int n3, uint16_t wt)
{
    if (wt == 256) { for (int i = 0; i < n3; i++) acc[i] += (uint16_t)(row[i] << 8); }
    else           { for (int i = 0; i < n3; i++) acc[i] += mul16(wt, row[i]); }
}

/* ------------------------------------------------------------------ into reach */
/* The screen's colours are pale: a coloured byte is its grey plus a chroma of one fixed
 * size (VIDEO_CHROMA_X256 in palette.h), in one of eight directions an eighth of a turn
 * apart.  Dithering mixes bytes, and a mixture lies between the colours mixed, so no
 * pattern of them is more saturated than the octagon those eight directions span.  A
 * picture's strong red is far outside it.  Error diffusion fed such a colour never pays
 * its debt: it gives the nearest byte every time, so a stretch of the picture comes out
 * as one flat colour of the wrong brightness, with a hard edge where the next begins.
 *
 * So each pixel is brought inside before it is dithered.  It is split into its luminance
 * Y = 0.299 R + 0.587 G + 0.114 B and what is left; the left-over is measured on the plane
 * the model draws its hues on, U = 0.492 (B - Y) and V = 0.877 (R - Y); and if it reaches
 * beyond the octagon the pixel is moved straight towards its own grey until it is on the
 * edge.  Luminance and hue stay as they were and only saturation gives way, a colour that
 * was inside is not touched, and the result cannot leave the range 0..255 because it lies
 * between the pixel and a grey.
 *
 * The octagon's corners are on the U and V axes and the diagonals, so with hi the larger
 * and lo the smaller of |U| and |V|, a point is inside when m = hi + tan(22.5 deg) * lo is
 * no more than the chroma's size, and the chroma's size over m is how much of the pixel's
 * colour to keep.  That is five table reads and a multiply for a pixel that is inside,
 * and one more read and three more multiplies for one that is not.
 *
 * The model's darkest and brightest colours are cut off at black and white, which makes
 * the true reach a little smaller than the octagon there: a dark red or a pale blue-green
 * can come out of this still 16 parts in 255 beyond what mixing gives (under 1 on average
 * over all colours; calculated 2026-11-28, docs/rev2-plan.md).  Such a pixel is shown a
 * little greyer than asked, and the dither's own limit (below) stops the difference from
 * being carried. */
static uint16_t lum_r[256], lum_g[256], lum_b[256];    /* 0.299 R, 0.587 G and 0.114 B, times 256 */
static uint16_t chr_u[256], chr_v[256];                /* 0.492 |B - Y| and 0.877 |R - Y|, times 128 */
#define REACH (VIDEO_CHROMA_X256 / 2)                  /* the chroma's size, times 128 */
#define TAN_22_5(x) ((uint16_t)(((uint32_t)(x) * 53u) >> 7))   /* 0.4141 x */
#define KEEP_SHIFT 6
static uint16_t keep[(65535 >> KEEP_SHIFT) + 1];       /* REACH * 256 / m for m >> KEEP_SHIFT: saves a division a pixel */

static void reach_init(void)
{
    for (uint32_t v = 0; v < 256; v++) {
        lum_r[v] = (uint16_t)((v * 19595u + 128) >> 8);            /* 0.299 * 65536 */
        lum_g[v] = (uint16_t)((v * 38470u + 128) >> 8);
        lum_b[v] = (uint16_t)((v * 7471u + 128) >> 8);
        chr_u[v] = (uint16_t)((v * 16122u + 128) >> 8);            /* 0.492 * 128 * 256 */
        chr_v[v] = (uint16_t)((v * 28738u + 128) >> 8);
    }
    uint32_t most = chr_v[255] + TAN_22_5(chr_u[255]);             /* the largest m there can be */
    for (uint32_t i = REACH >> KEEP_SHIFT; i <= most >> KEEP_SHIFT; i++) {
        uint32_t k = ((uint32_t)REACH << 8) / ((i << KEEP_SHIFT) + (1u << (KEEP_SHIFT - 1)));
        keep[i] = (uint16_t)(k > 256 ? 256 : k);
    }
}

/* One pixel into reach: r, g, b are int16_t variables holding 0..255 and are changed. */
#define INTO_REACH(r, g, b) do { \
        int16_t y_ = (int16_t)((uint16_t)(lum_r[r] + lum_g[g] + lum_b[b] + 128u) >> 8); \
        int16_t dr_ = (int16_t)(r - y_), db_ = (int16_t)(b - y_); \
        uint16_t u_ = chr_u[db_ < 0 ? -db_ : db_], v_ = chr_v[dr_ < 0 ? -dr_ : dr_]; \
        uint16_t m_ = u_ > v_ ? (uint16_t)(u_ + TAN_22_5(v_)) : (uint16_t)(v_ + TAN_22_5(u_)); \
        if (m_ > REACH) { \
            int16_t s_ = (int16_t)keep[m_ >> KEEP_SHIFT];           /* of 256: how much of the colour is kept */ \
            r = (int16_t)(y_ + (int16_t)(((int32_t)s_ * dr_) >> 8)); \
            g = (int16_t)(y_ + (int16_t)(((int32_t)s_ * (int16_t)(g - y_)) >> 8)); \
            b = (int16_t)(y_ + (int16_t)(((int32_t)s_ * db_) >> 8)); \
        } \
    } while (0)

/* A row of n RGB888 pixels brought into reach. */
__attribute__((noinline))
static void reach_row(const uint8_t *in, uint8_t *rgb, int n)
{
    for (; n; n--, in += 3, rgb += 3) {
        int16_t r = in[0], g = in[1], b = in[2];
        INTO_REACH(r, g, b);
        rgb[0] = (uint8_t)r; rgb[1] = (uint8_t)g; rgb[2] = (uint8_t)b;
    }
}

/* The same for a finished row of the vertical pass: n pixels of 16-bit sums, which began
 * at VACC_ROUND so that the top byte of each is the rounded value. */
#define VACC_ROUND 128
__attribute__((noinline))
static void reach_row_sums(const uint16_t *acc, uint8_t *rgb, int n)
{
    for (; n; n--, acc += 3, rgb += 3) {
        int16_t r = (int16_t)(acc[0] >> 8), g = (int16_t)(acc[1] >> 8), b = (int16_t)(acc[2] >> 8);
        INTO_REACH(r, g, b);
        rgb[0] = (uint8_t)r; rgb[1] = (uint8_t)g; rgb[2] = (uint8_t)b;
    }
}

/* ------------------------------------------------------------------ dithering */
/* Floyd-Steinberg in red, green and blue with serpentine scanning.  The byte for a pixel
 * is read from video_nearest (palette.h) at the pixel's colour plus the error carried to
 * it, with no search; the error passed on is that colour less the one the byte really
 * shows (video_rgb), so the picture's average is right even though the table's steps are
 * coarse.
 *
 * The colour with its error is held to the table's range before it is used, which is
 * 0..255 and one step of the table more at each end.  No byte lies outside 0..255, so a
 * debt that large cannot be paid and is dropped instead of being carried along the row;
 * the step beyond is there because a colour at the very edge (a pale blue, which wants all
 * the blue white has) is only reached by being a little in debt.
 *
 * A channel's value with its error is between -HELD_BIAS and 1023 - HELD_BIAS (the error
 * carried is never more than one whole error, 255 and that step, and a little rounding),
 * and one read of `held` gives both the value held to the range and the channel's share
 * of the index into video_nearest.  The loop is written once and compiled for each
 * direction, so that the three places an error goes are at fixed distances from one
 * pointer, and the arithmetic is 16 bits wide, which is what the 68000 does quickly.
 * err_cur/err_next: (dw + 2) * 3 int16 each, index pixel+1 so the edge spills are
 * harmless.  Row direction alternates. */
struct held { int16_t v; uint16_t cell; };
#define HELD_BIAS 384
static struct held held_r[1024], held_g[1024], held_b[1024];
static uint8_t shown[256][4];           /* video_rgb, four bytes apart: no multiply to find an entry */

#define HOLD(v, lo, hi) ((v) < (lo) ? (lo) : (v) > (hi) ? (hi) : (v))

static void dither_init(void)
{
    for (int i = 0; i < 1024; i++) {
        int v = i - HELD_BIAS;
        int r = HOLD(v, VIDEO_NEAREST_R_MIN, VIDEO_NEAREST_R_MAX);
        int g = HOLD(v, VIDEO_NEAREST_G_MIN, VIDEO_NEAREST_G_MAX);
        int b = HOLD(v, VIDEO_NEAREST_B_MIN, VIDEO_NEAREST_B_MAX);
        /* the three shares add up to the index: each is taken with the others at their least */
        held_r[i].v = (int16_t)r; held_r[i].cell = (uint16_t)VIDEO_NEAREST_INDEX(r, VIDEO_NEAREST_G_MIN, VIDEO_NEAREST_B_MIN);
        held_g[i].v = (int16_t)g; held_g[i].cell = (uint16_t)VIDEO_NEAREST_INDEX(VIDEO_NEAREST_R_MIN, g, VIDEO_NEAREST_B_MIN);
        held_b[i].v = (int16_t)b; held_b[i].cell = (uint16_t)VIDEO_NEAREST_INDEX(VIDEO_NEAREST_R_MIN, VIDEO_NEAREST_G_MIN, b);
    }
    for (int q = 0; q < 256; q++)
        for (int c = 0; c < 3; c++) shown[q][c] = video_rgb[q][c];
}

/* channel c: the error of what was shown, 7/16 to the next pixel, 3/16, 5/16 and the rest
 * (1/16) to the row below */
#define SPREAD(c, carry) do { \
        int16_t er = (int16_t)(h##c->v - is[c]); \
        int16_t e7 = (int16_t)((int16_t)(er * 7) >> 4), e3 = (int16_t)((int16_t)(er * 3) >> 4), e5 = (int16_t)((int16_t)(er * 5) >> 4); \
        carry = e7; en[-pstep + c] += e3; en[c] += e5; en[pstep + c] += (int16_t)(er - e7 - e3 - e5); \
    } while (0)

static inline __attribute__((always_inline))
void dither_run(const uint8_t *p, int n, uint8_t *o, const int16_t *e, int16_t *en, const int step)
{
    const int pstep = 3 * step;
    const struct held *const hr = held_r + HELD_BIAS, *const hg = held_g + HELD_BIAS, *const hb = held_b + HELD_BIAS;
    int16_t carry0 = 0, carry1 = 0, carry2 = 0;
    for (; n; n--) {
        const struct held *h0 = &hr[(int16_t)(p[0] + e[0] + carry0)];
        const struct held *h1 = &hg[(int16_t)(p[1] + e[1] + carry1)];
        const struct held *h2 = &hb[(int16_t)(p[2] + e[2] + carry2)];
        uint8_t q = video_nearest[(uint16_t)(h0->cell + h1->cell + h2->cell)];
        const uint8_t *is = shown[q];
        *o = q;
        SPREAD(0, carry0);
        SPREAD(1, carry1);
        SPREAD(2, carry2);
        o += step; p += pstep; e += pstep; en += pstep;
    }
}

__attribute__((noinline))
static void dither_row(const uint8_t *rgb, int dw, uint8_t *out, int16_t *err_cur, int16_t *err_next, int reverse)
{
    memset(err_next, 0, (size_t)(dw + 2) * 3 * sizeof *err_next);
    if (reverse) dither_run(rgb + (dw - 1) * 3, dw, out + dw - 1, err_cur + dw * 3, err_next + dw * 3, -1);
    else         dither_run(rgb, dw, out, err_cur + 3, err_next + 3, 1);
}

/* ------------------------------------------------------------------ the pipeline */

/* ------------------------------------------------------------------ raw screen */
/* A file of exactly width*height bytes (no header) is a screen as it lies in a page, one
 * byte a pixel in the board's format, as the host build writes it
 * (`bmpview in.bmp out.raw 320 240`): just copy it in. */
const char *bmp_show_raw(FILE *f, long size, struct bmp_target *t, int W, int H)
{
    if (size != (long)W * H) return "not a BMP and not a raw screen";
    if (fseek(f, 0, SEEK_SET) != 0) return "seek failed";
    for (int y = 0; y < H; y++)
        if (fread(t->fb + (size_t)y * t->stride, 1, (size_t)W, f) != (size_t)W) return "short raw data";
    return NULL;
}


const char *bmp_show(struct bmp *b, int dw, int dh, struct bmp_target *t)
{
    int sw = b->w, sh = b->h;
    struct axis hx = {0}, vx = {0};
    uint8_t  *raw  = malloc(b->stride);
    uint8_t  *rgb  = malloc((size_t)sw * 3);
    uint8_t  *hrow = malloc((size_t)dw * 3);
    uint16_t *vacc = malloc((size_t)dw * 3 * sizeof *vacc);
    uint8_t  *drow = malloc((size_t)dw * 3);
    uint8_t  *out  = malloc((size_t)dw);
    int16_t  *e0   = malloc((size_t)(dw + 2) * 3 * sizeof *e0);
    int16_t  *e1   = malloc((size_t)(dw + 2) * 3 * sizeof *e1);
    const char *err = NULL;
    if (!raw || !rgb || !hrow || !vacc || !drow || !out || !e0 || !e1 ||
        axis_build(&hx, sw, dw) != 0 || axis_build(&vx, sh, dh) != 0) { err = "out of memory"; goto done; }
    memset(e0, 0, (size_t)(dw + 2) * 3 * sizeof *e0);
    reach_init();
    dither_init();

    int n3 = dw * 3;
    int pending = -1;                   /* destination row being accumulated (file order) */
    int reverse = 0;
    for (int y = 0; y < sh; y++) {
        if (fread(raw, 1, b->stride, b->f) != b->stride) { err = "short pixel data"; goto done; }
        bmp_decode_row(b, raw, rgb);
        const uint8_t *srow = rgb;      /* a picture as wide as its place needs no horizontal pass */
        if (sw != dw) { box_row(&hx, rgb, hrow); srow = hrow; }
        /* destination rows touched by source row y: those whose span intersects [y*dh, (y+1)*dh) */
        int r_lo = (int)(((uint32_t)y * dh) / sh), r_hi = (int)((((uint32_t)y + 1) * dh - 1) / sh);
        for (int r = r_lo; r <= r_hi; r++) {
            if (vx.cnt[r] == 1) {       /* the row is this source row and no other: nothing to add up */
                reach_row(srow, drow, dw);
            } else {
                if (r != pending) { for (int i = 0; i < n3; i++) vacc[i] = VACC_ROUND; pending = r; }
                vacc_add(vacc, srow, n3, vx.w[vx.start[r] + (y - vx.s0[r])]);
                if (y != vx.s0[r] + vx.cnt[r] - 1) continue;            /* not the last source row of r */
                reach_row_sums(vacc, drow, dw);
                pending = -1;
            }
            dither_row(drow, dw, out, e0, e1, reverse);
            int16_t *tmp = e0; e0 = e1; e1 = tmp;
            reverse ^= 1;
            int row = b->topdown ? r : dh - 1 - r;                      /* file order -> screen row */
            memcpy(t->fb + (size_t)(t->oy + row) * t->stride + t->ox, out, (size_t)dw);
        }
    }
done:
    axis_free(&hx); axis_free(&vx);
    free(raw); free(rgb); free(hrow); free(vacc); free(drow); free(out); free(e0); free(e1);
    return err;
}

/* Fit w x h into W x H keeping the aspect ratio (or stretch). */
void bmp_fit(int w, int h, int W, int H, int stretch, int *dw, int *dh)
{
    if (stretch) { *dw = W; *dh = H; return; }
    /* compare w/h with W/H without floating point */
    if ((long)w * H >= (long)h * W) { *dw = W; *dh = (int)(((long)h * W + w / 2) / w); }
    else                            { *dh = H; *dw = (int)(((long)w * H + h / 2) / h); }
    if (*dw < 1) *dw = 1;
    if (*dh < 1) *dh = 1;
}

void bmp_fit_file(const struct bmp *b, int W, int H, int dst_num, int dst_den, int stretch, int *dw, int *dh)
{
    if (stretch || !b->xppm || !b->yppm || b->xppm == b->yppm || b->xppm > 1000000 || b->yppm > 1000000) {
        bmp_fit((int)b->w, (int)b->h, W, H, stretch, dw, dh);
        return;
    }
    /* the picture is pw : ph in real distance, and the room W * dst_num : H * dst_den */
    long long pw = (long long)b->w * b->yppm, ph = (long long)b->h * b->xppm;
    long long rw = (long long)W * dst_num, rh = (long long)H * dst_den;
    if (pw * rh >= ph * rw) { *dw = W; *dh = (int)((rw * ph + pw * dst_den / 2) / (pw * dst_den)); }
    else                    { *dh = H; *dw = (int)((rh * pw + ph * dst_num / 2) / (ph * dst_num)); }
    if (*dw < 1) *dw = 1;
    if (*dh < 1) *dh = 1;
    if (*dw > W) *dw = W;
    if (*dh > H) *dh = H;
}
