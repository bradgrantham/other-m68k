/* gfx_test.c: the graphics library checked on the PC (make -C sdk test).
 *
 * Each call is drawn on a surface of each format and compared, pixel for pixel, with the
 * same thing done the slow and obvious way on a plain array of ints (the "model"), or
 * checked against what the shape is by definition. The surface's memory has guard bytes
 * on every side, which nothing may touch, and most checks are repeated with random clip
 * rectangles and with coordinates that hang off the edges. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gfx.h"
#include "palette.h"
#include "../fw/font6x10.h"
#include "../fw/font8x10.h"

/* On the machine itself (examples/gfxtest.c) a twentieth of the repetitions: the 68000
 * is that much slower, and the point there is the compiler, not more random cases. */
#ifdef GFX_TEST_ON_BOARD
#define REPS(n) ((n) / 20 + 3)
#define TMPFILE "D:GFXTEST.BMP"
#else
#define REPS(n) (n)
#define TMPFILE "build/host/gfx_test.bmp"
#endif

#define W 97                            /* odd, so a wide line ends on half a byte */
#define H 61
#define GUARD 64
#define NONE (-1)

static int checks, failures;
#define CHECK(cond, ...) do { checks++; if (!(cond)) { failures++; if (failures <= 20) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

static uint32_t rng_state = 12345;
static uint32_t rnd(void) { rng_state = rng_state * 1664525u + 1013904223u; return rng_state >> 8; }
static int rr(int lo, int hi) { return lo + (int)(rnd() % (uint32_t)(hi - lo + 1)); }

/* ---- a surface with guards, and its model ---- */

struct tsurf {
    struct gfx_surface s;
    uint8_t *mem;
    size_t   size;
    int      m[H][W];                   /* what each pixel should be */
};

static void t_init(struct tsurf *t, int format)
{
    t->size = (size_t)gfx_stride(W, format) * H;
    t->mem = malloc(t->size + 2 * GUARD);
    memset(t->mem, 0xA5, t->size + 2 * GUARD);
    gfx_buffer(&t->s, t->mem + GUARD, W, H, format);
    /* fill with noise through the model */
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            int v = (int)(rnd() & (format == GFX_WIDE ? 15 : 255));
            t->m[y][x] = v;
            gfx_pixel(&t->s, x, y, v);
        }
}

static void t_free(struct tsurf *t) { free(t->mem); }

static int cmask(const struct tsurf *t) { return t->s.format == GFX_WIDE ? 15 : 255; }

/* the model's pixel write: clipped as the surface is */
static void mput(struct tsurf *t, int x, int y, int c)
{
    if (x < t->s.cx0 || x >= t->s.cx1 || y < t->s.cy0 || y >= t->s.cy1) return;
    t->m[y][x] = c & cmask(t);
}

static void t_check(struct tsurf *t, const char *what)
{
    int bad = 0, bx = 0, by = 0;
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++)
            if (gfx_get(&t->s, x, y) != t->m[y][x]) { if (!bad) { bx = x; by = y; } bad++; }
    CHECK(bad == 0, "%s (%s): %d pixels differ, first at %d,%d: got %d want %d", what,
          t->s.format == GFX_WIDE ? "wide" : "color", bad, bx, by, gfx_get(&t->s, bx, by), t->m[by][bx]);
    int g = 0;
    for (int i = 0; i < GUARD; i++) g += t->mem[i] != 0xA5 || t->mem[GUARD + t->size + i] != 0xA5;
    CHECK(g == 0, "%s: wrote outside the surface", what);
    /* the unused half byte at the end of a wide line of odd width is not ours to check */
}

/* make the model what the surface holds, after a test that drew without the model */
static void t_sync(struct tsurf *t)
{
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) t->m[y][x] = gfx_get(&t->s, x, y);
}

static void random_clip(struct tsurf *t)
{
    if (rnd() % 4 == 0) { gfx_unclip(&t->s); return; }
    int x = rr(-5, W - 1), y = rr(-5, H - 1);
    gfx_clip(&t->s, x, y, rr(0, W + 5), rr(0, H + 5));
}

static int color_for(const struct tsurf *t) { return (int)(rnd() & (uint32_t)cmask(t)); }

/* ---- the tests ---- */

static void test_rects(int format)
{
    struct tsurf t;
    t_init(&t, format);
    t_check(&t, "pixel and get");
    CHECK(gfx_get(&t.s, -1, 0) == -1 && gfx_get(&t.s, W, 0) == -1 && gfx_get(&t.s, 0, H) == -1, "get outside");
    for (int i = 0; i < REPS(3000); i++) {
        random_clip(&t);
        int x = rr(-20, W + 10), y = rr(-20, H + 10), w = rr(-3, W + 30), h = rr(-3, 20), c = color_for(&t);
        switch (rnd() % 5) {
        case 0:
            gfx_frect(&t.s, x, y, w, h, c);
            for (int j = 0; j < h; j++) for (int k = 0; k < w; k++) mput(&t, x + k, y + j, c);
            break;
        case 1:
            gfx_hline(&t.s, x, y, w, c);
            for (int k = 0; k < w; k++) mput(&t, x + k, y, c);
            break;
        case 2:
            gfx_vline(&t.s, x, y, h, c);
            for (int j = 0; j < h; j++) mput(&t, x, y + j, c);
            break;
        case 3:
            gfx_pixel(&t.s, x, y, c);
            mput(&t, x, y, c);
            break;
        case 4:
            if (rnd() % 20) break;
            gfx_clear(&t.s, c);
            for (int j = 0; j < H; j++) for (int k = 0; k < W; k++) mput(&t, k, j, c);
            break;
        }
        if (i % 50 == 0) t_check(&t, "rectangles");
    }
    t_check(&t, "rectangles");
    /* far outside, and sizes that would overflow 16 bits if added carelessly */
    gfx_unclip(&t.s);
    gfx_frect(&t.s, 32000, 32000, 32767, 32767, 1);
    gfx_frect(&t.s, -32768, -32768, 32767, 32767, 1);
    t_check(&t, "rectangles far away");
    gfx_frect(&t.s, -32768, -32768, 65535, 65535, 3);
    for (int j = 0; j < H; j++) for (int k = 0; k < W; k++) mput(&t, k, j, 3);
    t_check(&t, "a rectangle over everything");
    t_free(&t);
}

/* A line with a 1 x 1 pen, by definition: one pixel in every column (or every line, if it
 * is steeper), each no more than half a pixel from the true line, both ends included, and
 * the same whichever end is given first. */
static void test_lines(int format)
{
    struct tsurf t, u;
    t_init(&t, format);
    t_init(&u, format);
    for (int i = 0; i < REPS(1500); i++) {
        gfx_unclip(&t.s);
        gfx_frect(&t.s, 0, 0, W, H, 0);
        int x0 = rr(0, W - 1), y0 = rr(0, H - 1), x1 = rr(0, W - 1), y1 = rr(0, H - 1);
        gfx_line(&t.s, x0, y0, x1, y1, 5);
        int dx = abs(x1 - x0), dy = abs(y1 - y0), n = 0, ok = 1;
        for (int y = 0; y < H; y++)
            for (int x = 0; x < W; x++) {
                if (gfx_get(&t.s, x, y) != 5) continue;
                n++;
                /* twice the distance from the line along the minor axis, times the major length */
                long cross = labs((long)(x - x0) * (y1 - y0) - (long)(y - y0) * (x1 - x0));
                if (2 * cross > (dx > dy ? dx : dy)) ok = 0;
                if (x < (x0 < x1 ? x0 : x1) || x > (x0 > x1 ? x0 : x1) || y < (y0 < y1 ? y0 : y1) || y > (y0 > y1 ? y0 : y1)) ok = 0;
            }
        CHECK(n == (dx > dy ? dx : dy) + 1 && ok, "line %d,%d-%d,%d: %d pixels, on the line %d", x0, y0, x1, y1, n, ok);
        CHECK(gfx_get(&t.s, x0, y0) == 5 && gfx_get(&t.s, x1, y1) == 5, "line ends");
        gfx_unclip(&u.s);
        gfx_frect(&u.s, 0, 0, W, H, 0);
        gfx_line(&u.s, x1, y1, x0, y0, 5);
        int same = 1;
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) same &= gfx_get(&t.s, x, y) == gfx_get(&u.s, x, y);
        CHECK(same, "line %d,%d-%d,%d differs backwards", x0, y0, x1, y1);
    }
    t_sync(&t);
    /* Clipped, off the edges and with a pen: the pen's rectangle at every pixel of the
     * 1 x 1 line, which is drawn on a big model through the checks above. */
    for (int i = 0; i < REPS(600); i++) {
        enum { BW = 3 * W, BH = 3 * H };
        static uint8_t big[BH][BW];
        static uint8_t bigmem[BH * BW];
        struct gfx_surface b;
        gfx_buffer(&b, bigmem, BW, BH, GFX_COLOR);
        gfx_clear(&b, 0);
        int x0 = rr(-W, 2 * W - 1), y0 = rr(-H, 2 * H - 1), x1 = rr(-W, 2 * W - 1), y1 = rr(-H, 2 * H - 1);
        int pw = rr(1, 4), ph = rr(1, 4), c = color_for(&t);
        gfx_line(&b, x0 + W, y0 + H, x1 + W, y1 + H, 1);
        memset(big, 0, sizeof big);
        for (int y = 0; y < BH; y++) for (int x = 0; x < BW; x++) big[y][x] = bigmem[y * BW + x];
        random_clip(&t);
        gfx_pen(&t.s, pw, ph);
        gfx_line(&t.s, x0, y0, x1, y1, c);
        for (int y = 0; y < BH; y++)
            for (int x = 0; x < BW; x++)
                if (big[y][x])
                    for (int j = 0; j < ph; j++) for (int k = 0; k < pw; k++) mput(&t, x - W + k, y - H + j, c);
        t_check(&t, "line with a pen, clipped");
        gfx_pen(&t.s, 1, 1);
    }
    t_free(&t);
    t_free(&u);
}

static void test_rect_outline(int format)
{
    struct tsurf t;
    t_init(&t, format);
    for (int i = 0; i < REPS(1500); i++) {
        random_clip(&t);
        int x = rr(-10, W), y = rr(-10, H), w = rr(-2, 40), h = rr(-2, 40), c = color_for(&t);
        int pw = rr(1, 5), ph = rr(1, 5);
        gfx_pen(&t.s, pw, ph);
        gfx_rect(&t.s, x, y, w, h, c);
        for (int j = 0; j < h; j++)
            for (int k = 0; k < w; k++)
                if (j < ph || j >= h - ph || k < pw || k >= w - pw) mput(&t, x + k, y + j, c);
        if (i % 20 == 0) t_check(&t, "rectangle outline");
    }
    t_check(&t, "rectangle outline");
    /* a polygon's outline is its lines */
    gfx_pen(&t.s, 2, 1);
    gfx_unclip(&t.s);
    struct gfx_point p[4] = { { 5, 5 }, { 60, 9 }, { 70, 50 }, { 12, 40 } };
    struct tsurf u;
    t_init(&u, format);
    gfx_pen(&u.s, 2, 1);
    gfx_clear(&t.s, 0); gfx_clear(&u.s, 0);
    gfx_poly(&t.s, p, 4, 7);
    t_sync(&t);
    for (int i = 0; i < 4; i++) gfx_line(&u.s, p[i].x, p[i].y, p[(i + 1) % 4].x, p[(i + 1) % 4].y, 7);
    int same = 1;
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) same &= gfx_get(&t.s, x, y) == gfx_get(&u.s, x, y);
    CHECK(same, "polygon outline is not its four lines");
    t_free(&t);
    t_free(&u);
}

/* The filled ellipse against the definition in gfx_shape.c worked in floating point (a
 * pixel within a twentieth of the boundary may go either way), and the outline against
 * the filled one: it is exactly the filled pixels with a neighbor that is not filled. */
static void test_ellipses(int format)
{
    enum { BW = 3 * W, BH = 3 * H };
    static uint8_t fmem[BH * BW], omem[BH * BW];
    struct gfx_surface f, o;
    gfx_buffer(&f, fmem, BW, BH, format);
    gfx_buffer(&o, omem, BW, BH, format);
    f.stride = o.stride = BW;                   /* room either way */
    for (int i = 0; i < REPS(400); i++) {
        int cx = BW / 2 + rr(-3, 3), cy = BH / 2 + rr(-3, 3);
        int rx = rr(0, BW / 2 - 6), ry = rr(0, BH / 2 - 6);
        if (i < 40) { rx = i % 7; ry = i / 7; }
        gfx_clear(&f, 0); gfx_clear(&o, 0);
        gfx_fellipse(&f, cx, cy, rx, ry, 9);
        gfx_ellipse(&o, cx, cy, rx, ry, 9);
        int bad = 0, obad = 0;
        for (int y = 0; y < BH; y++)
            for (int x = 0; x < BW; x++) {
                int dy = abs(y - cy), dx = abs(x - cx), in = gfx_get(&f, x, y) == 9;
                double reach = -1;
                if (dy == 0) reach = rx;
                else if (dy <= ry) reach = (double)rx * sqrt((double)ry * ry - (dy - 0.5) * (dy - 0.5)) / ry;
                if (reach >= 0) {
                    double edge = reach + 0.5;          /* x is in if x <= round(reach), that is x < reach + 0.5 */
                    if (dx < edge - 0.05 && !in) bad++;
                    if (dx > edge + 0.05 && in) bad++;
                } else if (in) bad++;
                int rim = in && (gfx_get(&f, x - 1, y) != 9 || gfx_get(&f, x + 1, y) != 9 ||
                                 gfx_get(&f, x, y - 1) != 9 || gfx_get(&f, x, y + 1) != 9);
                if (rim != (gfx_get(&o, x, y) == 9)) obad++;
            }
        CHECK(bad == 0, "filled ellipse rx %d ry %d: %d pixels wrong", rx, ry, bad);
        CHECK(obad == 0, "ellipse outline rx %d ry %d: %d pixels are not the rim of the filled one", rx, ry, obad);
    }
    /* a circle is as wide as the pixel shape says, and the pen and the clip apply */
    for (int r = 0; r < 25; r++) {
        gfx_clear(&f, 0);
        gfx_fcircle(&f, BW / 2, BH / 2, r, 9);
        int left = BW, right = -1, top = BH, bottom = -1;
        for (int y = 0; y < BH; y++) for (int x = 0; x < BW; x++) if (gfx_get(&f, x, y) == 9) {
            if (x < left) left = x;
            if (x > right) right = x;
            if (y < top) top = y;
            if (y > bottom) bottom = y;
        }
        int num, den;
        gfx_aspect(&f, &num, &den);
        double want = 2.0 * r * den / num;      /* pixels across for 2 r lines */
        CHECK(bottom - top == 2 * r && fabs((right - left) - want) <= 1.0, "circle r %d (%s): %d across, %d down", r,
              format == GFX_WIDE ? "wide" : "color", right - left, bottom - top);
    }
    struct tsurf t;
    t_init(&t, format);
    for (int i = 0; i < REPS(300); i++) {
        int cx = rr(-10, W + 10), cy = rr(-10, H + 10), rx = rr(0, 50), ry = rr(0, 40), c = color_for(&t);
        int pw = rr(1, 3), ph = rr(1, 3), fill = rnd() & 1;
        gfx_clear(&f, 0);
        if (fill) gfx_fellipse(&f, cx + W, cy + H, rx, ry, 1); else gfx_ellipse(&f, cx + W, cy + H, rx, ry, 1);
        random_clip(&t);
        gfx_pen(&t.s, pw, ph);
        if (fill) gfx_fellipse(&t.s, cx, cy, rx, ry, c); else gfx_ellipse(&t.s, cx, cy, rx, ry, c);
        for (int y = 0; y < BH; y++)
            for (int x = 0; x < BW; x++)
                if (gfx_get(&f, x, y) == 1)
                    for (int j = 0; j < (fill ? 1 : ph); j++) for (int k = 0; k < (fill ? 1 : pw); k++) mput(&t, x - W + k, y - H + j, c);
        t_check(&t, fill ? "filled ellipse, clipped" : "ellipse with a pen, clipped");
    }
    t_free(&t);
}

/* Where an edge is on a line, straight from the definition with 64-bit arithmetic. */
static int edge_at(struct gfx_point a, struct gfx_point b, int y, int *x)
{
    if (a.y == b.y) return 0;
    if (a.y > b.y) { struct gfx_point q = a; a = b; b = q; }
    if (y < a.y || y >= b.y) return 0;
    long long dx = llabs((long long)b.x - a.x), dy = b.y - a.y, k = y - a.y;
    long long q = (k * dx + dy / 2) / dy;
    *x = a.x + (b.x >= a.x ? 1 : -1) * (int)q;
    return 1;
}

static void model_poly(struct tsurf *t, const struct gfx_point *p, int n, int c)
{
    for (int y = 0; y < H; y++) {
        int xs[GFX_POLY_MAX], nx = 0;
        for (int i = 0; i < n; i++) if (edge_at(p[i], p[(i + 1) % n], y, &xs[nx])) nx++;
        for (int x = 0; x < W; x++) {
            int left = 0;                       /* crossings at or left of x */
            for (int i = 0; i < nx; i++) left += xs[i] <= x;
            if (left & 1) mput(t, x, y, c);
        }
    }
}

static void test_polygons(int format)
{
    struct tsurf t;
    t_init(&t, format);
    for (int i = 0; i < REPS(1500); i++) {
        struct gfx_point p[GFX_POLY_MAX];
        int n = rr(3, i % 10 == 0 ? GFX_POLY_MAX : 7), c = color_for(&t);
        int far = i % 7 == 0;
        for (int k = 0; k < n; k++) {
            p[k].x = (int16_t)(far ? rr(-32768, 32767) : rr(-20, W + 20));
            p[k].y = (int16_t)(far ? rr(-32768, 32767) : rr(-20, H + 20));
        }
        random_clip(&t);
        if (n == 3 && (rnd() & 1)) gfx_ftri(&t.s, p[0].x, p[0].y, p[1].x, p[1].y, p[2].x, p[2].y, c);
        else CHECK(gfx_fpoly(&t.s, p, n, c) == 0, "fpoly refused %d corners", n);
        model_poly(&t, p, n, c);
        if (i % 10 == 0) t_check(&t, "filled polygon");
    }
    t_check(&t, "filled polygon");
    struct gfx_point q[GFX_POLY_MAX + 1] = { { 0, 0 } };
    CHECK(gfx_fpoly(&t.s, q, 2, 1) == GFX_E_INVAL && gfx_fpoly(&t.s, q, GFX_POLY_MAX + 1, 1) == GFX_E_INVAL, "fpoly corner count");
    t_check(&t, "refused polygons drew");
    /* a rectangle as a polygon is the rectangle, and two triangles on a shared edge tile */
    gfx_unclip(&t.s);
    struct gfx_point r[4] = { { 10, 8 }, { 50, 8 }, { 50, 30 }, { 10, 30 } };
    gfx_fpoly(&t.s, r, 4, 2);
    for (int y = 8; y < 30; y++) for (int x = 10; x < 50; x++) mput(&t, x, y, 2);
    t_check(&t, "a rectangle as a polygon");
    for (int i = 0; i < REPS(300); i++) {
        struct gfx_point a = { (int16_t)rr(0, W), (int16_t)rr(0, H) }, b = { (int16_t)rr(0, W), (int16_t)rr(0, H) };
        struct gfx_point c1 = { (int16_t)rr(0, W), (int16_t)rr(0, H) }, c2 = { (int16_t)rr(0, W), (int16_t)rr(0, H) };
        long s1 = (long)(b.x - a.x) * (c1.y - a.y) - (long)(b.y - a.y) * (c1.x - a.x);
        long s2 = (long)(b.x - a.x) * (c2.y - a.y) - (long)(b.y - a.y) * (c2.x - a.x);
        if (!((s1 > 0 && s2 < 0) || (s1 < 0 && s2 > 0))) continue;      /* want them on opposite sides */
        gfx_clear(&t.s, 0);
        gfx_ftri(&t.s, a.x, a.y, b.x, b.y, c1.x, c1.y, 1);
        int n1 = 0, n2 = 0, both = 0;
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) n1 += gfx_get(&t.s, x, y) == 1;
        gfx_ftri(&t.s, a.x, a.y, b.x, b.y, c2.x, c2.y, 2);
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { n2 += gfx_get(&t.s, x, y) == 2; both += gfx_get(&t.s, x, y) == 1; }
        CHECK(both == n1, "triangles on a shared edge overlap by %d pixels", n1 - both);
        struct gfx_point quad[4] = { a, c1, b, c2 };
        gfx_fpoly(&t.s, quad, 4, 3);
        int left = 0;
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) left += gfx_get(&t.s, x, y) == 1 || gfx_get(&t.s, x, y) == 2;
        CHECK(left == 0, "two triangles and their quadrilateral differ by %d pixels", left);
        (void)n2;
    }
    t_free(&t);
}

static void model_flood(struct tsurf *t, int x, int y, int c)
{
    static int16_t qx[W * H], qy[W * H];
    if (x < t->s.cx0 || x >= t->s.cx1 || y < t->s.cy0 || y >= t->s.cy1) return;
    int old = t->m[y][x], head = 0, tail = 0;
    c &= cmask(t);
    if (old == c) return;
    t->m[y][x] = c; qx[tail] = (int16_t)x; qy[tail++] = (int16_t)y;
    while (head < tail) {
        static const int ox[4] = { 1, -1, 0, 0 }, oy[4] = { 0, 0, 1, -1 };
        int px = qx[head], py = qy[head++];
        for (int d = 0; d < 4; d++) {
            int nx = px + ox[d], ny = py + oy[d];
            if (nx < t->s.cx0 || nx >= t->s.cx1 || ny < t->s.cy0 || ny >= t->s.cy1 || t->m[ny][nx] != old) continue;
            t->m[ny][nx] = c; qx[tail] = (int16_t)nx; qy[tail++] = (int16_t)ny;
        }
    }
}

static void test_flood(int format)
{
    struct tsurf t;
    t_init(&t, format);
    int full = 0;
    for (int i = 0; i < REPS(400); i++) {
        /* a picture of blobs in three colors, more or less tangled */
        gfx_unclip(&t.s);
        int density = rr(1, 60);
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { int v = (int)(rnd() % 100) < density ? rr(1, 2) : 0; gfx_pixel(&t.s, x, y, v); t.m[y][x] = v; }
        for (int k = 0; k < 6; k++) {
            int x = rr(0, W - 20), y = rr(0, H - 12), w = rr(2, 20), h = rr(2, 12), v = rr(0, 2);
            gfx_frect(&t.s, x, y, w, h, v);
            for (int a = 0; a < h; a++) for (int b = 0; b < w; b++) t.m[y + a][x + b] = v;
        }
        random_clip(&t);
        int x = rr(-2, W + 1), y = rr(-2, H + 1), c = rr(0, cmask(&t));
        int r = gfx_flood(&t.s, x, y, c);
        if (r == GFX_E_FULL) {
            /* part filled: what is filled must be right, and filling on must finish the job */
            full++;
            int wrong = 0;
            struct tsurf *m = &t;
            static int before[H][W];
            memcpy(before, t.m, sizeof before);
            model_flood(m, x, y, c);
            for (int yy = 0; yy < H; yy++) for (int xx = 0; xx < W; xx++) {
                int got = gfx_get(&t.s, xx, yy);
                if (got != t.m[yy][xx] && got != before[yy][xx]) wrong++;
            }
            CHECK(wrong == 0, "a flood that ran out of list drew %d wrong pixels", wrong);
            for (int pass = 0; pass < 200 && r == GFX_E_FULL; pass++) {
                r = 0;
                for (int yy = 0; yy < H && !r; yy++) for (int xx = 0; xx < W && !r; xx++)
                    if (gfx_get(&t.s, xx, yy) != t.m[yy][xx]) r = gfx_flood(&t.s, xx, yy, c) == GFX_E_FULL ? GFX_E_FULL : 1;
                if (r == 1) r = GFX_E_FULL;         /* filled one more piece: look again */
            }
        } else {
            CHECK(r == 0, "flood returned %d", r);
            model_flood(&t, x, y, c);
        }
        t_check(&t, "flood fill");
    }
    /* an empty page fills in one go, and a tangle does run the list out */
    gfx_unclip(&t.s);
    gfx_clear(&t.s, 0);
    CHECK(gfx_flood(&t.s, W / 2, H / 2, 6) == 0, "flood of an empty page");
    int all = 1;
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { all &= gfx_get(&t.s, x, y) == 6; t.m[y][x] = 6; }
    CHECK(all, "flood of an empty page left gaps");
    t_check(&t, "flood of an empty page");
    printf("  flood (%s): the list ran out in %d of the tangled pictures\n", format == GFX_WIDE ? "wide" : "color", full);
    t_free(&t);
}

static void test_blit(int format)
{
    struct tsurf t, src;
    t_init(&t, format);
    t_init(&src, format);
    for (int i = 0; i < REPS(4000); i++) {
        int self = rnd() % 3 == 0;
        struct tsurf *from = self ? &t : &src;
        static int snap[H][W];
        memcpy(snap, from->m, sizeof snap);
        random_clip(&t);
        int dx = rr(-10, W + 5), dy = rr(-10, H + 5), sx = rr(-10, W + 5), sy = rr(-10, H + 5);
        int w = rr(-2, 60), h = rr(-2, 30);
        if (self && rnd() % 2) { dx = sx + rr(-6, 6); dy = sy + rr(-3, 3); }     /* overlapping */
        int key = rnd() % 2 ? GFX_CLEAR : rr(0, format == GFX_WIDE ? 15 : 3);
        if (format == GFX_COLOR && key >= 0 && rnd() % 2) {                       /* make the key common */
            for (int k = 0; k < 200; k++) { int x = rr(0, W - 1), y = rr(0, H - 1); gfx_unclip(&from->s); int cx0 = t.s.cx0; (void)cx0; from->m[y][x] = key; snap[y][x] = key; }
            for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
                struct gfx_surface raw = from->s; gfx_unclip(&raw); gfx_pixel(&raw, x, y, from->m[y][x]);
            }
        }
        int r = key == GFX_CLEAR ? gfx_blit(&t.s, dx, dy, &from->s, sx, sy, w, h)
                                 : gfx_blit_key(&t.s, dx, dy, &from->s, sx, sy, w, h, key);
        CHECK(r == 0, "blit returned %d", r);
        for (int j = 0; j < h; j++)
            for (int k = 0; k < w; k++) {
                int x = sx + k, y = sy + j;
                if (x < 0 || x >= W || y < 0 || y >= H) continue;
                if (snap[y][x] == key) continue;
                mput(&t, dx + k, dy + j, snap[y][x]);
            }
        if (i % 20 == 0) { t_check(&t, "blit"); t_check(&src, "blit changed its source"); }
    }
    t_check(&t, "blit");
    struct tsurf other;
    t_init(&other, format == GFX_WIDE ? GFX_COLOR : GFX_WIDE);
    CHECK(gfx_blit(&t.s, 0, 0, &other.s, 0, 0, 10, 10) == GFX_E_INVAL, "blit between formats");
    t_check(&t, "a refused blit drew");
    t_free(&other);

    /* sprites: drawn over a picture and erased in the opposite order, the picture is back */
    uint8_t imem[4][16 * 13];
    struct gfx_surface im[4];
    struct gfx_sprite sp[4];
    for (int k = 0; k < 4; k++) {
        gfx_buffer(&im[k], imem[k], 11 + k, 9 + k, format);
        for (int y = 0; y < im[k].h; y++) for (int x = 0; x < im[k].w; x++) gfx_pixel(&im[k], x, y, (x + y + k) % 3 ? rr(1, 15) : 0);
        CHECK(gfx_sprite_init(&sp[k], &im[k], 0) == 0, "sprite init");
    }
    for (int i = 0; i < REPS(500); i++) {
        random_clip(&t);
        int px[4], py[4];
        for (int k = 0; k < 4; k++) {
            px[k] = rr(-12, W + 2); py[k] = rr(-12, H + 2);
            gfx_sprite_draw(&sp[k], i & 1, &t.s, px[k], py[k]);
        }
        if (i % 25 == 0) {                      /* what is on the surface is the sprites, keyed, in order */
            static int keep[H][W];
            memcpy(keep, t.m, sizeof keep);
            for (int k = 0; k < 4; k++)
                for (int y = 0; y < im[k].h; y++) for (int x = 0; x < im[k].w; x++)
                    if (gfx_get(&im[k], x, y) != 0) mput(&t, px[k] + x, py[k] + y, gfx_get(&im[k], x, y));
            t_check(&t, "sprites drawn");
            memcpy(t.m, keep, sizeof keep);
        }
        for (int k = 3; k >= 0; k--) gfx_sprite_erase(&sp[k], i & 1);
        gfx_sprite_erase(&sp[0], i & 1);        /* a second erase does nothing */
        if (i % 5 == 0) t_check(&t, "sprites erased");
    }
    t_check(&t, "sprites erased");
    for (int k = 0; k < 4; k++) gfx_sprite_free(&sp[k]);
    t_free(&t);
    t_free(&src);
}

static void test_text(int format)
{
    struct tsurf t;
    t_init(&t, format);
    for (int i = 0; i < REPS(600); i++) {
        char str[12];
        int n = rr(0, 10);
        for (int k = 0; k < n; k++) str[k] = (char)(rnd() % 12 == 0 ? '\n' : rr(32, 126));
        str[n] = 0;
        int font = rnd() & 1, kx = rr(1, 3), ky = rr(1, 3), x = rr(-30, W), y = rr(-15, H);
        int fg = color_for(&t), bg = rnd() & 1 ? GFX_CLEAR : color_for(&t);
        random_clip(&t);
        gfx_text_font(&t.s, font ? GFX_FONT_8X10 : GFX_FONT_6X10);
        gfx_text_scale(&t.s, kx, ky);
        int cw = font ? 8 : 6;
        int end = gfx_text(&t.s, x, y, str, fg, bg);
        int px = x, py = y, cols = 0, most = 0;
        for (int k = 0; k < n; k++) {
            if (str[k] == '\n') { px = x; py += 10 * ky; cols = 0; continue; }
            if (++cols > most) most = cols;
            for (int r = 0; r < 10; r++)
                for (int b = 0; b < cw; b++) {
                    int on = font ? (font8x10[(int)str[k]][r] >> (7 - b)) & 1 : (font6x10[(int)str[k]][r] >> (5 - b)) & 1;
                    int c = on ? fg : bg;
                    if (c == GFX_CLEAR) continue;
                    for (int j = 0; j < ky; j++) for (int a = 0; a < kx; a++) mput(&t, px + b * kx + a, py + r * ky + j, c);
                }
            px += cw * kx;
        }
        CHECK(end == px, "text ends at %d, want %d", end, px);
        CHECK(gfx_text_width(&t.s, str) == most * cw * kx, "text width");
        CHECK(gfx_text_height(&t.s) == 10 * ky, "text height");
        if (i % 5 == 0) t_check(&t, "text");
    }
    t_check(&t, "text");
    t_free(&t);
}

static void test_color(void)
{
    for (int i = 0; i < REPS(256); i++) {
        uint8_t rgb[3], back[3];
        gfx_to_rgb(i, rgb);
        CHECK(rgb[0] == video_rgb[i][0] && rgb[1] == video_rgb[i][1] && rgb[2] == video_rgb[i][2], "to_rgb %d", i);
        int c = gfx_rgb(rgb[0], rgb[1], rgb[2]);
        gfx_to_rgb(c, back);
        CHECK(memcmp(rgb, back, 3) == 0, "rgb of byte %d's color gives byte %d, which looks different", i, c);
        CHECK(c <= i, "rgb gives %d for the color of %d, not the lowest byte that looks so", c, i);
        CHECK(gfx_gray(i) == (i & 15), "gray");
    }
    CHECK(gfx_rgb(0, 0, 0) == 0 && gfx_rgb(255, 255, 255) == 15, "black and white");
    CHECK(gfx_stride(7, GFX_COLOR) == 7 && gfx_stride(7, GFX_WIDE) == 4 && gfx_stride(8, GFX_WIDE) == 4, "stride");
}

/* Long runs and whole pages, which the 68000 build fills by another route (movem): a
 * surface 400 pixels wide, with its own model and guards. */
static void test_long_fills(int format)
{
    enum { BW = 400, BH = 24 };
    static uint8_t mem[BW * BH + 2 * GUARD];
    static uint8_t m[BH][BW];
    struct gfx_surface s;
    for (int odd = 0; odd < 2; odd++) {         /* the memory at an even and at an odd address */
        memset(mem, 0xA5, sizeof mem);
        gfx_buffer(&s, mem + GUARD + odd, BW - 2, BH, format);
        int mask = format == GFX_WIDE ? 15 : 255;
        gfx_clear(&s, 3);
        memset(m, 3, sizeof m);
        for (int i = 0; i < REPS(800); i++) {
            int x = rr(-20, BW), y = rr(-3, BH), w = rr(0, BW + 40), h = rr(1, 6), c = (int)(rnd() & (uint32_t)mask);
            if (i % 9 == 0) { x = 0; y = rr(0, BH - 1); w = s.w; h = rr(1, BH); }      /* whole lines */
            if (i % 31 == 0) gfx_clip(&s, rr(0, 50), rr(0, 5), rr(100, BW), rr(5, BH)); else if (i % 31 == 15) gfx_unclip(&s);
            if (rnd() & 1) gfx_frect(&s, x, y, w, h, c); else { gfx_hline(&s, x, y, w, c); h = 1; }
            for (int j = 0; j < h; j++) for (int k = 0; k < w; k++) {
                int px = x + k, py = y + j;
                if (px >= s.cx0 && px < s.cx1 && py >= s.cy0 && py < s.cy1) m[py][px] = (uint8_t)c;
            }
            if (i % 10) continue;
            int bad = 0, g = 0;
            for (int yy = 0; yy < BH; yy++) for (int xx = 0; xx < s.w; xx++) bad += gfx_get(&s, xx, yy) != m[yy][xx];
            for (int k = 0; k < GUARD; k++) g += mem[k] != 0xA5 || mem[sizeof mem - 1 - k] != 0xA5;
            CHECK(bad == 0 && g == 0, "long fills (%s, %s address): %d pixels wrong, guards %d", format == GFX_WIDE ? "wide" : "color",
                  odd ? "odd" : "even", bad, g);
        }
    }
}

static void test_bmp(int format)
{
    const char *path = TMPFILE;
    struct tsurf t, u;
    t_init(&t, format);
    t_init(&u, format);
    CHECK(gfx_save_bmp(&t.s, path) == 0, "save");
    CHECK(gfx_load_bmp(&u.s, path) == 0, "load");
    memcpy(u.m, t.m, sizeof u.m);
    t_check(&u, "a saved picture read back");
    t_check(&t, "saving changed the picture");
    /* into a clip rectangle: the picture's corner at the clip's, the rest cut off */
    t_free(&u);
    t_init(&u, format);
    gfx_clip(&u.s, 20, 10, 40, 30);
    CHECK(gfx_load_bmp(&u.s, path) == 0, "load into a clip");
    for (int y = 0; y < 30; y++) for (int x = 0; x < 40; x++) u.m[10 + y][20 + x] = t.m[y][x];
    t_check(&u, "a saved picture read into a clip rectangle");
    CHECK(gfx_load_bmp(&u.s, "NOSUCH.BMP") == GFX_E_IO, "a missing file");
    CHECK(gfx_save_bmp(&t.s, "no-such-dir/x.bmp") == GFX_E_IO, "a file that cannot be made");
    /* the other format's file: a wide surface refuses it, a color one fits and dithers it */
    struct tsurf o;
    t_init(&o, format == GFX_WIDE ? GFX_COLOR : GFX_WIDE);
    gfx_unclip(&o.s);
    gfx_clip(&o.s, 8, 4, 60, 50);
    static int before[H][W];
    memcpy(before, o.m, sizeof before);
    int r = gfx_load_bmp(&o.s, path);
    if (o.s.format == GFX_WIDE) {
        CHECK(r == GFX_E_INVAL, "a color file onto a wide surface: %d", r);
        t_check(&o, "a refused file drew");
    } else {
        /* 97 x 61 pixels 3/7 wide onto pixels 6/7 wide: half as many across, so 48 or 49 by
         * 61 before fitting; the room is 60 x 50, so the height decides: 50 down, 40 across */
        CHECK(r == 0, "a wide file onto a color surface: %d", r);
        int x0 = W, x1 = -1, y0 = H, y1 = -1, outside = 0;
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
            if (gfx_get(&o.s, x, y) == before[y][x]) continue;
            if (x < 8 || x >= 68 || y < 4 || y >= 54) outside++;
            if (x < x0) x0 = x;
            if (x > x1) x1 = x;
            if (y < y0) y0 = y;
            if (y > y1) y1 = y;
        }
        CHECK(outside == 0, "a fitted file drew outside the clip");
        CHECK(y0 == 4 && y1 == 53 && x1 - x0 + 1 >= 38 && x1 - x0 + 1 <= 41, "a wide file fitted to %d..%d by %d..%d", x0, x1, y0, y1);
    }
    t_free(&o);
    t_free(&t);
    t_free(&u);
    remove(path);
}

int main(void)
{
    for (int format = GFX_COLOR; format <= GFX_WIDE; format++) {
        test_rects(format);
        test_long_fills(format);
        test_lines(format);
        test_rect_outline(format);
        test_ellipses(format);
        test_polygons(format);
        test_flood(format);
        test_blit(format);
        test_text(format);
        test_bmp(format);
    }
    test_color();
    printf("gfx: %d checks, %d failed\n", checks, failures);
    return failures != 0;
}
