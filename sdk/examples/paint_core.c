/* paint_core.c: the paint program's tools (paint.h). */
#include <string.h>
#include "paint.h"

static int unit(const struct paint *p) { return p->pic->format == GFX_WIDE ? 2 : 1; }

/* The brush: size lines high and as wide on the glass, which on a wide surface is twice
 * as many pixels. Lines and outlines are drawn with it too. */
static void pen_on(struct paint *p)  { gfx_pen(p->pic, p->size * unit(p), p->size); }
static void pen_off(struct paint *p) { gfx_pen(p->pic, 1, 1); }
/* the pen reaches right and down from a point: back by half so the point is its middle */
static int pen_dx(const struct paint *p) { return p->size * unit(p) / 2; }
static int pen_dy(const struct paint *p) { return p->size / 2; }

void paint_keep(struct paint *p)
{
    gfx_blit(&p->undo, 0, 0, p->pic, 0, 0, p->pic->w, p->pic->h);
    p->can_undo = 1;
}

void paint_init(struct paint *p, struct gfx_surface *pic, void *mem)
{
    memset(p, 0, sizeof *p);
    p->pic = pic;
    gfx_buffer(&p->undo, mem, pic->w, pic->h, pic->format);
    p->color[0] = 15;                   /* white in both formats */
    p->color[1] = 0;
    p->tool = p->back_tool = PT_BRUSH;
    p->size = 2;
}

/* ---- the shape or text in hand: where it is, rubbing it out ---- */

static void cover(struct paint *p, int x0, int y0, int x1, int y1)     /* corners, both inside */
{
    const struct gfx_surface *s = p->pic;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > s->w - 1) x1 = s->w - 1;
    if (y1 > s->h - 1) y1 = s->h - 1;
    if (x0 > x1 || y0 > y1) { p->bw = 0; return; }
    p->bx = (int16_t)x0;
    p->by = (int16_t)y0;
    p->bw = (int16_t)(x1 - x0 + 1);
    p->bh = (int16_t)(y1 - y0 + 1);
}

static void rub_out(struct paint *p)
{
    if (p->bw) gfx_blit(p->pic, p->bx, p->by, &p->undo, p->bx, p->by, p->bw, p->bh);
    p->bw = 0;
}

static void back(struct paint *p, int x0, int y0, int x1, int y1)       /* the ends are not inside */
{
    gfx_blit(p->pic, x0, y0, &p->undo, x0, y0, x1 - x0, y1 - y0);
}

/* Rub out what the shape in hand covers, except where a rectangle is about to be filled
 * anyway. A filled rectangle that is dragged larger is then never seen without its
 * middle, and a big one is not copied back whole at every move. */
static void rub_out_but(struct paint *p, int x0, int y0, int w, int h)
{
    int ox0 = p->bx, oy0 = p->by, ox1 = ox0 + p->bw, oy1 = oy0 + p->bh, x1 = x0 + w, y1 = y0 + h;
    if (!p->bw) return;
    if (x0 >= ox1 || x1 <= ox0 || y0 >= oy1 || y1 <= oy0) { rub_out(p); return; }
    if (y0 > oy0) back(p, ox0, oy0, ox1, y0);
    if (y1 < oy1) back(p, ox0, y1, ox1, oy1);
    if (y0 < oy0) y0 = oy0;
    if (y1 > oy1) y1 = oy1;
    if (x0 > ox0) back(p, ox0, y0, x0, y1);
    if (x1 < ox1) back(p, x1, y0, ox1, y1);
    p->bw = 0;
}

static int iabs(int v) { return v < 0 ? -v : v; }

/* rub out the shape as it was, draw it from (ax, ay) to (x, y) and note what it covers */
static void shape(struct paint *p, int x, int y, int constrain)
{
    struct gfx_surface *s = p->pic;
    int ax = p->ax, ay = p->ay, pw = p->size * unit(p), ph = p->size, c = p->ink;
    if (p->tool != PT_RECT || !p->filled[0]) rub_out(p);
    pen_on(p);
    if (p->tool == PT_LINE) {
        if (constrain) {
            /* level or upright, whichever the pointer is nearer to as the eye sees it */
            if (iabs(x - ax) >= iabs(y - ay) * unit(p)) y = ay; else x = ax;
        }
        gfx_line(s, ax - pen_dx(p), ay - pen_dy(p), x - pen_dx(p), y - pen_dy(p), c);
        cover(p, (ax < x ? ax : x) - pw, (ay < y ? ay : y) - ph, (ax > x ? ax : x) + pw, (ay > y ? ay : y) + ph);
    } else if (p->tool == PT_RECT) {
        int x0 = ax < x ? ax : x, y0 = ay < y ? ay : y, w = iabs(x - ax) + 1, h = iabs(y - ay) + 1;
        if (p->filled[0]) { rub_out_but(p, x0, y0, w, h); gfx_frect(s, x0, y0, w, h, c); }
        else gfx_rect(s, x0, y0, w, h, c);
        cover(p, x0, y0, x0 + w - 1, y0 + h - 1);
    } else {
        int rx = iabs(x - ax), ry = iabs(y - ay), fill = p->filled[1];
        int ox = fill ? 0 : pen_dx(p), oy = fill ? 0 : pen_dy(p);
        if (constrain) {
            /* a circle through the pointer's farther side; its radius is in lines */
            int num, den;
            gfx_aspect(s, &num, &den);
            int r = (int)(((long)rx * num + den / 2) / den);
            if (r < ry) r = ry;
            if (fill) gfx_fcircle(s, ax, ay, r, c);
            else gfx_circle(s, ax - ox, ay - oy, r, c);
            rx = (int)(((long)r * den + num - 1) / num) + 1;
            ry = r;
        } else if (fill) gfx_fellipse(s, ax, ay, rx, ry, c);
        else gfx_ellipse(s, ax - ox, ay - oy, rx, ry, c);
        cover(p, ax - rx - pw, ay - ry - ph, ax + rx + pw, ay + ry + ph);
    }
    pen_off(p);
}

/* ---- text ---- */

static void text_draw(struct paint *p, int cursor)
{
    struct gfx_surface *s = p->pic;
    rub_out(p);
    gfx_text_scale(s, p->size, p->size);
    p->text[p->len] = cursor ? '_' : 0;
    p->text[p->len + 1] = 0;
    int w = gfx_text_width(s, p->text), h = gfx_text_height(s);
    gfx_text(s, p->ax, p->ay, p->text, p->ink, GFX_CLEAR);
    p->text[p->len] = 0;
    gfx_text_scale(s, 1, 1);
    if (w) cover(p, p->ax, p->ay, p->ax + w - 1, p->ay + h - 1);
}

int paint_type(struct paint *p, int c)
{
    if (p->state != PS_TEXT) return 0;
    if (c == '\r' || c == '\n') { paint_finish(p); return 1; }
    if (c == '\b' || c == 127) { if (p->len) p->len--; }
    else if (c >= ' ' && c < 127 && p->len < PAINT_TEXT_MAX - 1) p->text[p->len++] = (char)c;
    else return 1;
    text_draw(p, 1);
    return 1;
}

/* ---- the button ---- */

int paint_press(struct paint *p, int x, int y, int which, int constrain)
{
    struct gfx_surface *s = p->pic;
    int r = 0;
    paint_finish(p);
    which = which ? 1 : 0;
    p->ink = p->color[which];
    p->ax = p->lx = (int16_t)x;
    p->ay = p->ly = (int16_t)y;
    p->bw = 0;
    switch (p->tool) {
    case PT_PICK: {
        int c = gfx_get(s, x, y);
        if (c >= 0) p->color[which] = (uint8_t)c;
        p->tool = p->back_tool;
        return 0;
    }
    case PT_FILL:
        if (gfx_get(s, x, y) == p->ink) return 0;
        paint_keep(p);
        r = gfx_flood(s, x, y, p->ink);
        break;
    case PT_BRUSH:
        paint_keep(p);
        pen_on(p);
        gfx_dot(s, x - pen_dx(p), y - pen_dy(p), p->ink);
        pen_off(p);
        p->state = PS_STROKE;
        break;
    case PT_TEXT:
        paint_keep(p);
        p->len = 0;
        p->state = PS_TEXT;
        text_draw(p, 1);
        return 0;                       /* nothing has changed until a letter is kept */
    default:
        paint_keep(p);
        p->state = PS_DRAG;
        shape(p, x, y, constrain);
        break;
    }
    p->changed = 1;
    return r;
}

void paint_move(struct paint *p, int x, int y, int constrain)
{
    if (p->state == PS_STROKE) {
        if (x == p->lx && y == p->ly) return;
        pen_on(p);
        gfx_line(p->pic, p->lx - pen_dx(p), p->ly - pen_dy(p), x - pen_dx(p), y - pen_dy(p), p->ink);
        pen_off(p);
    } else if (p->state == PS_DRAG) shape(p, x, y, constrain);
    else return;
    p->lx = (int16_t)x;
    p->ly = (int16_t)y;
}

void paint_release(struct paint *p, int x, int y, int constrain)
{
    if (p->state != PS_STROKE && p->state != PS_DRAG) return;
    paint_move(p, x, y, constrain);
    p->state = PS_IDLE;
    p->bw = 0;
}

void paint_finish(struct paint *p)
{
    if (p->state == PS_TEXT) {
        text_draw(p, 0);                /* without the cursor */
        if (p->len) p->changed = 1;
    }
    p->state = PS_IDLE;
    p->bw = 0;
}

void paint_cancel(struct paint *p)
{
    if (p->state == PS_DRAG || p->state == PS_TEXT) rub_out(p);
    p->state = PS_IDLE;
    p->bw = 0;
}

/* ---- settings ---- */

void paint_tool(struct paint *p, int tool)
{
    if (tool < 0 || tool >= PT_TOOLS) return;
    paint_finish(p);
    if (tool == p->tool) {
        if (tool == PT_RECT) p->filled[0] ^= 1;
        if (tool == PT_ELLIPSE) p->filled[1] ^= 1;
        return;
    }
    if (p->tool != PT_PICK) p->back_tool = p->tool;
    p->tool = (uint8_t)tool;
}

void paint_size(struct paint *p, int size)
{
    if (p->state == PS_TEXT) rub_out(p);        /* the letters in hand change size with it */
    p->size = size >= 8 ? 8 : size >= 4 ? 4 : size >= 2 ? 2 : 1;
    if (p->state == PS_TEXT) text_draw(p, 1);
}

void paint_swap(struct paint *p)
{
    uint8_t t = p->color[0];
    p->color[0] = p->color[1];
    p->color[1] = t;
}

/* ---- the whole picture ---- */

void paint_new(struct paint *p)
{
    paint_finish(p);
    paint_keep(p);
    gfx_frect(p->pic, 0, 0, p->pic->w, p->pic->h, p->color[1]);
    p->changed = 1;
}

int paint_undo(struct paint *p)
{
    uint8_t line[512];
    paint_cancel(p);
    if (!p->can_undo) return 0;
    int n = p->undo.stride;             /* bytes of a line that hold pixels */
    uint8_t *a = p->pic->pix, *b = p->undo.pix;
    if (n > (int)sizeof line) return 0;
    for (int y = 0; y < p->pic->h; y++, a += p->pic->stride, b += n) {
        memcpy(line, a, (size_t)n);
        memcpy(a, b, (size_t)n);
        memcpy(b, line, (size_t)n);
    }
    p->changed = 1;
    return 1;
}

void paint_saved(struct paint *p) { p->changed = 0; }
