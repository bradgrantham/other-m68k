/* gfx_shape.c: ellipses and circles, filled polygons and triangles, flood fill (gfx.h). */
#include "gfx_impl.h"

/* ---- ellipses ----
 *
 * An ellipse is worked out a line at a time. On the line dy from the center it reaches
 * out to
 *
 *     X(dy) = round(rx * sqrt(ry^2 - (dy - 1/2)^2) / ry)      (X(0) = rx)
 *
 * which is where the curve is at the edge of the line nearer the center. Measured there,
 * and not at the middle of the line, the top and bottom come out as flat runs of the
 * right length where the middle would give one pixel standing proud. The outline on a
 * line is the pixels from X of the next line out, plus one, to X of this line, so it has
 * no gaps and no doubled pixels.
 *
 * X is the largest x with (2x - 1)^2 ry^2 <= rx^2 ((2 ry)^2 - (2 dy - 1)^2), which is the
 * rounding above without a square root. Both sides are kept as running sums: going to the
 * next line takes 8 rx^2 dy off the right, and bringing x in by one takes 8 ry^2 (x - 1)
 * off the left, so a line costs a few additions and no multiplication. The sums reach
 * 4 rx^2 ry^2: 32 bits hold them while rx * ry is under 32768 (a circle of radius 180),
 * and the same code is built a second time with 64-bit sums for the rest, which a 68000
 * adds much more slowly. */

#define RADIUS_MAX 2047

/* n pixels of outline on one line, each with the pen: a run, or a rectangle. */
static inline void outline_run(struct gfx_surface *s, int x, int y, int n, int c, int plain)
{
    if (plain) gfx__span(s, x, x + n - 1, y, c);
    else gfx_frect(s, x, y, n + s->pen_w - 1, s->pen_h, c);
}

#define ELLIPSE(name, T)                                                                        \
static void name(struct gfx_surface *s, int cx, int cy, int rx, int ry, int c, int fill)        \
{                                                                                               \
    int plain = s->pen_w == 1 && s->pen_h == 1;                                                 \
    uint32_t a = (uint32_t)rx * (uint32_t)rx, b = (uint32_t)ry * (uint32_t)ry;                  \
    const T a8 = 8 * (T)a, b8 = 8 * (T)b;                                                       \
    T rhs = (T)a * (T)(4 * b - 1);                              /* for line 1 */                \
    T lhs = (T)b * (T)((uint32_t)(2 * rx - 1) * (uint32_t)(2 * rx - 1));    /* for x = rx */    \
    T rstep = a8;                                               /* 8 rx^2 dy, for dy = 1 */     \
    T lstep = rx ? b8 * (T)(uint32_t)(rx - 1) : 0;              /* 8 ry^2 (x - 1) */            \
    int next = rx;                                              /* X(dy + 1) */                 \
    int x = rx;                                                 /* X(dy) */                     \
    for (int dy = 0; dy <= ry; dy++) {                                                          \
        if (dy < ry) {                                                                          \
            while (next > 0 && lhs > rhs) { lhs -= lstep; lstep -= b8; next--; }                \
            rhs -= rstep;                                                                       \
            rstep += a8;                                                                        \
        } else next = -1;                                                                       \
        int ya = cy - dy, yb = cy + dy;                                                         \
        if (fill) {                                                                             \
            gfx__span(s, cx - x, cx + x, ya, c);                                                \
            if (dy) gfx__span(s, cx - x, cx + x, yb, c);                                        \
        } else {                                                                                \
            int in = next + 1;                  /* the innermost pixel of this line's outline */\
            if (in > x) in = x;                                                                 \
            if (in <= 0) {                      /* the two sides meet: one run */               \
                outline_run(s, cx - x, ya, 2 * x + 1, c, plain);                                \
                if (dy) outline_run(s, cx - x, yb, 2 * x + 1, c, plain);                        \
            } else {                                                                            \
                int n = x - in + 1;                                                             \
                outline_run(s, cx - x, ya, n, c, plain);                                        \
                outline_run(s, cx + in, ya, n, c, plain);                                       \
                if (dy) {                                                                       \
                    outline_run(s, cx - x, yb, n, c, plain);                                    \
                    outline_run(s, cx + in, yb, n, c, plain);                                   \
                }                                                                               \
            }                                                                                   \
        }                                                                                       \
        x = next;                                                                               \
    }                                                                                           \
}

ELLIPSE(ellipse32, uint32_t)
ELLIPSE(ellipse64, uint64_t)

static void ellipse(struct gfx_surface *s, int cx, int cy, int rx, int ry, int c, int fill)
{
    if (rx < 0 || ry < 0) return;
    if (rx > RADIUS_MAX) rx = RADIUS_MAX;
    if (ry > RADIUS_MAX) ry = RADIUS_MAX;
    if ((rx <= 181 && ry <= 181) || (uint32_t)rx * (uint32_t)ry < 32768) ellipse32(s, cx, cy, rx, ry, c, fill);
    else ellipse64(s, cx, cy, rx, ry, c, fill);
}

void gfx_ellipse(struct gfx_surface *s, int x, int y, int rx, int ry, int c)  { ellipse(s, x, y, rx, ry, c, 0); }
void gfx_fellipse(struct gfx_surface *s, int x, int y, int rx, int ry, int c) { ellipse(s, x, y, rx, ry, c, 1); }

/* A circle that is round on the screen: r lines high, and as many pixels wide as cover the
 * same distance (pixels are 6/7 or 3/7 as wide as they are high). */
static int across(const struct gfx_surface *s, int r)
{
    if (r < 0) return -1;
    if (r > RADIUS_MAX) r = RADIUS_MAX;
    return s->format == GFX_WIDE ? (14 * r + 3) / 6 : (7 * r + 3) / 6;
}

void gfx_circle(struct gfx_surface *s, int x, int y, int r, int c)  { ellipse(s, x, y, across(s, r), r, c, 0); }
void gfx_fcircle(struct gfx_surface *s, int x, int y, int r, int c) { ellipse(s, x, y, across(s, r), r, c, 1); }

/* ---- polygons ----
 *
 * An edge from (xa, ya) down to (xb, yb) is on the lines ya <= y < yb, and on line y it is
 * at
 *
 *     x = xa +- floor(((y - ya) * |xb - xa| + (yb - ya) / 2) / (yb - ya))
 *
 * exactly: the quotient and remainder are stepped from line to line with no rounding
 * carried along. A line of the shape is filled from each odd crossing up to, and not
 * including, the next even one. Two shapes with an edge in common therefore share no pixel
 * and leave none out. */

struct edge {
    int16_t  ya, yb;                    /* lines ya <= y < yb */
    int16_t  sign;                      /* which way x goes */
    int32_t  x;                         /* where the edge is on the current line */
    int32_t  xstep;                     /* whole pixels a line adds to x (signed) */
    uint32_t rem, rs, dy;               /* the remainder, what a line adds to it, and yb - ya */
};

static int edge_set(struct edge *e, int x0, int y0, int x1, int y1, int top)
{
    if (y0 == y1) return 0;                                 /* level: on no line */
    if (y0 > y1) { int t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; }
    if (y1 <= top) return 0;                                /* wholly above what is drawn */
    uint32_t dx = (uint32_t)(x1 >= x0 ? x1 - x0 : x0 - x1);
    int neg = x1 < x0;
    e->ya = (int16_t)y0; e->yb = (int16_t)y1;
    e->sign = neg ? -1 : 1;
    e->dy = (uint32_t)(y1 - y0);
    uint32_t qs = dx / e->dy;
    e->rs = dx - qs * e->dy;
    e->xstep = neg ? -(int32_t)qs : (int32_t)qs;
    uint32_t k = y0 < top ? (uint32_t)(top - y0) : 0;       /* lines skipped above the clip */
    uint32_t n = k * dx + (e->dy >> 1);                     /* at most 65535 * 65535 + 32767: fits */
    uint32_t q = n / e->dy;
    e->rem = n - q * e->dy;
    e->x = neg ? x0 - (int32_t)q : x0 + (int32_t)q;
    return 1;
}

static inline void edge_step(struct edge *e)
{
    e->x += e->xstep;
    e->rem += e->rs;
    if (e->rem >= e->dy) { e->rem -= e->dy; e->x += e->sign; }
}

int gfx_fpoly(struct gfx_surface *s, const struct gfx_point *p, int n, int c)
{
    if (n < 3 || n > GFX_POLY_MAX) return GFX_E_INVAL;
    int ymin = p[0].y, ymax = p[0].y;
    for (int i = 1; i < n; i++) {
        if (p[i].y < ymin) ymin = p[i].y;
        if (p[i].y > ymax) ymax = p[i].y;
    }
    if (ymin < s->cy0) ymin = s->cy0;
    if (ymax > s->cy1) ymax = s->cy1;                       /* lines ymin <= y < ymax */
    if (ymin >= ymax) return 0;

    struct edge e[GFX_POLY_MAX];
    int ne = 0;
    for (int i = 0; i < n; i++) {
        const struct gfx_point *q = &p[i + 1 == n ? 0 : i + 1];
        ne += edge_set(&e[ne], p[i].x, p[i].y, q->x, q->y, ymin);
    }
    for (int y = ymin; y < ymax; y++) {
        int32_t xs[GFX_POLY_MAX];
        int nx = 0;
        for (struct edge *ed = e; ed < e + ne; ed++) {
            if (y < ed->ya || y >= ed->yb) continue;
            int32_t x = ed->x;
            edge_step(ed);
            int j = nx++;                                   /* keep the crossings in order */
            while (j > 0 && xs[j - 1] > x) { xs[j] = xs[j - 1]; j--; }
            xs[j] = x;
        }
        for (int i = 0; i + 1 < nx; i += 2) gfx__span(s, (int)xs[i], (int)xs[i + 1] - 1, y, c);
    }
    return 0;
}

/* One half of a triangle: lines y..end-1 between the long edge and a short one. The edges
 * are copied into variables for the loop, which is most of what a triangle costs. */
static void tri_part(struct gfx_surface *s, struct edge *lng, const struct edge *sh, int y, int end, int c)
{
    int32_t lx = lng->x, lstep = lng->xstep, sx = sh->x, sstep = sh->xstep;
    uint32_t lrem = lng->rem, lrs = lng->rs, ldy = lng->dy, srem = sh->rem, srs = sh->rs, sdy = sh->dy;
    int lsign = lng->sign, ssign = sh->sign;
    for (; y < end; y++) {
        if (lx <= sx) gfx__span(s, (int)lx, (int)sx - 1, y, c);
        else          gfx__span(s, (int)sx, (int)lx - 1, y, c);
        lx += lstep; lrem += lrs;
        if (lrem >= ldy) { lrem -= ldy; lx += lsign; }
        sx += sstep; srem += srs;
        if (srem >= sdy) { srem -= sdy; sx += ssign; }
    }
    lng->x = lx;                                            /* the long edge goes on into the other half */
    lng->rem = lrem;
}

void gfx_ftri(struct gfx_surface *s, int x0, int y0, int x1, int y1, int x2, int y2, int c)
{
    int t;
    if (y0 > y1) { t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; }
    if (y1 > y2) { t = x1; x1 = x2; x2 = t; t = y1; y1 = y2; y2 = t; }
    if (y0 > y1) { t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; }
    int top = y0 < s->cy0 ? s->cy0 : y0;
    int bot = y2 > s->cy1 ? s->cy1 : y2;                    /* lines top <= y < bot */
    if (top >= bot) return;
    struct edge lng, sh;
    edge_set(&lng, x0, y0, x2, y2, top);                    /* y0 < y2 here, and y2 > top */
    int mid = y1 < top ? top : y1 > bot ? bot : y1;         /* the upper short edge has lines top..mid-1 */
    if (mid > top && edge_set(&sh, x0, y0, x1, y1, top)) tri_part(s, &lng, &sh, top, mid, c);
    if (bot > mid && edge_set(&sh, x1, y1, x2, y2, mid)) tri_part(s, &lng, &sh, mid, bot, c);
}

/* ---- flood fill ----
 *
 * The usual fill by runs: fill a run, then look along the lines above and below it for
 * runs of the old color that touch it, and remember each as work to do. The list of work
 * is fixed in size, so the fill takes no memory from the program; an area with more
 * branches open at once than the list holds comes back part filled. */

#define FLOOD_LIST 160

struct seg { int16_t y, xl, xr, dy; };
struct work { struct seg list[FLOOD_LIST]; int n, lost; int16_t cy0, cy1; };

/* Remember the run xl..xr of line y, to be looked at from the line y + dy.
 *
 * A function of its own, not in line, on purpose. With the four stores written out at
 * each place (gcc 15.2 for the 68000, -O2), one of the places stored xl, xr and dy and
 * left y out, so the fill later took a line number from memory nobody had written and
 * read far outside the surface. The PC build of the same source was right, which is why
 * the tests are also run on the machine (examples/gfxtest.c). */
static __attribute__((noinline)) void push(struct work *w, int y, int xl, int xr, int dy)
{
    int ny = y + dy;
    if (ny < w->cy0 || ny >= w->cy1) return;
    if (w->n >= FLOOD_LIST) { w->lost = 1; return; }
    struct seg *g = &w->list[w->n++];
    g->y = (int16_t)y; g->xl = (int16_t)xl; g->xr = (int16_t)xr; g->dy = (int16_t)dy;
}

int gfx_flood(struct gfx_surface *s, int x, int y, int c)
{
    if (x < s->cx0 || x >= s->cx1 || y < s->cy0 || y >= s->cy1) return 0;
    int wide = s->format == GFX_WIDE;
    c &= wide ? 15 : 255;
    int old = gfx__read(s, x, y);
    if (old == c) return 0;
    int cx0 = s->cx0, cx1 = s->cx1;
    uint32_t old4 = wide ? (uint32_t)(old * 0x11) : (uint32_t)old;     /* four bytes of the old color */
    old4 |= old4 << 8;
    old4 |= old4 << 16;

    struct work w;
    w.n = 0; w.lost = 0; w.cy0 = s->cy0; w.cy1 = s->cy1;
    push(&w, y, x, x, 1);
    push(&w, y + 1, x, x, -1);
    while (w.n > 0) {
        const struct seg *g = &w.list[--w.n];
        int dy = g->dy, x1 = g->xl, x2 = g->xr, l, r;
        y = g->y + dy;
        uint8_t *row = gfx__row(s, y);
        /* the first run of the old color that touches x1..x2 */
        if (gfx__read_at(row, wide, x1) == old) {
            for (l = x1; l > cx0 && gfx__read_at(row, wide, l - 1) == old; l--) ;
            if (l < x1) push(&w, y, l, x1 - 1, -dy);        /* it reaches left of its parent: look back there */
        } else {
            for (l = x1 + 1; l <= x2 && gfx__read_at(row, wide, l) != old; l++) ;
        }
        while (l <= x2) {
            r = l < x1 ? x1 + 1 : l + 1;                    /* r: to be one past the run */
            if (!wide) {
                /* this is where a big fill spends its time: four pixels at a compare once
                 * the address is even, single ones at each end */
                const uint8_t *p = row + r, *end = row + cx1;
                while (p < end && ((uintptr_t)p & 1) && *p == old) p++;
                if (!((uintptr_t)p & 1))
                    while (p + 4 <= end && *(const gfx__long *)(const void *)p == old4) p += 4;
                while (p < end && *p == old) p++;
                r = (int)(p - row);
            } else {                                        /* the same, a byte of two pixels at a compare */
                if ((r & 1) && r < cx1 && gfx__read_at(row, 1, r) == old) r++;
                if (!(r & 1))
                    while (r + 2 <= cx1 && row[r >> 1] == (uint8_t)old4) r += 2;
                for (; r < cx1 && gfx__read_at(row, 1, r) == old; r++) ;
            }
            gfx__run_at(row, wide, l, r - l, c);
            push(&w, y, l, r - 1, dy);
            if (r - 1 > x2) push(&w, y, x2 + 1, r - 1, -dy);    /* and right of its parent */
            for (l = r + 1; l <= x2 && gfx__read_at(row, wide, l) != old; l++) ;
        }
    }
    return w.lost ? GFX_E_FULL : 0;
}
