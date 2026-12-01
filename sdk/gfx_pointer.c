/* gfx_pointer.c: a pointer for the mouse, or for anything else that moves one (gfx.h).
 *
 * The BIOS queues what the mouse reports and holds no position (programmer's guide, "The
 * mouse"). The position is kept here, inside the clip rectangle of the pointer's surface,
 * and the pointer is drawn as a sprite, so that what is under it comes back when it moves
 * or is hidden. */
#include "gfx_impl.h"
#include "syscalls.h"

/* The library's own pointer: a cross-hair with the middle left open, so that the pixel
 * pointed at can be seen. White with a black edge, to show on any color. */
#define CROSS 13                /* pixels each way on a color surface; twice as many across on a wide one */
#define C_KEY   1               /* see-through: a gray that is nearly black */
#define C_BLACK 0
#define C_WHITE 15              /* HSL(0, 0, 15), and the brightest gray of a wide surface */

static int cross_at(int x, int y)
{
    int ax = x < CROSS / 2 ? CROSS / 2 - x : x - CROSS / 2;     /* distance from the middle */
    int ay = y < CROSS / 2 ? CROSS / 2 - y : y - CROSS / 2;
    if (ax > 1 && ay > 1) return C_KEY;                         /* off both arms */
    if (ax <= 1 && ay <= 1) return C_KEY;                       /* the open middle */
    int along = ax > ay ? ax : ay, off = ax > ay ? ay : ax;
    return off == 0 && along > 2 && along < CROSS / 2 ? C_WHITE : C_BLACK;
}

int gfx_pointer_init(struct gfx_pointer *p, struct gfx_surface *s, const struct gfx_surface *image, int key,
                     int hot_x, int hot_y)
{
    int wide = s->format == GFX_WIDE;
    p->s = s;
    p->shown = 0;
    p->step_x = wide ? 2 : 1;
    if (image) {
        p->image = *image;
        p->hot_x = (int16_t)hot_x;
        p->hot_y = (int16_t)hot_y;
    } else {
        gfx_buffer(&p->image, p->own, CROSS * p->step_x, CROSS, s->format);
        for (int y = 0; y < CROSS; y++)
            for (int x = 0; x < CROSS; x++)
                gfx_frect(&p->image, x * p->step_x, y, p->step_x, 1, cross_at(x, y));
        key = C_KEY;
        p->hot_x = (int16_t)(CROSS / 2 * p->step_x);
        p->hot_y = CROSS / 2;
    }
    p->x = (int16_t)((s->cx0 + s->cx1) / 2);
    p->y = (int16_t)((s->cy0 + s->cy1) / 2);
    return gfx_sprite_init(&p->sp, &p->image, key);
}

void gfx_pointer_free(struct gfx_pointer *p)
{
    gfx_pointer_hide(p);
    gfx_sprite_free(&p->sp);
}

void gfx_pointer_show(struct gfx_pointer *p)
{
    if (p->shown) return;
    gfx_sprite_draw(&p->sp, 0, p->s, p->x - p->hot_x, p->y - p->hot_y);
    p->shown = 1;
}

void gfx_pointer_hide(struct gfx_pointer *p)
{
    if (!p->shown) return;
    gfx_sprite_erase(&p->sp, 0);
    p->shown = 0;
}

void gfx_pointer_set(struct gfx_pointer *p, int x, int y)
{
    const struct gfx_surface *s = p->s;
    if (x > s->cx1 - 1) x = s->cx1 - 1;
    if (x < s->cx0) x = s->cx0;
    if (y > s->cy1 - 1) y = s->cy1 - 1;
    if (y < s->cy0) y = s->cy0;
    if (x == p->x && y == p->y) return;
    int shown = p->shown;
    gfx_pointer_hide(p);
    p->x = (int16_t)x;
    p->y = (int16_t)y;
    if (shown) gfx_pointer_show(p);
}

void gfx_pointer_move(struct gfx_pointer *p, int dx, int dy)
{
    /* far more than any surface is wide, and small enough to add to a position */
    if (dx > 4096) dx = 4096;
    if (dx < -4096) dx = -4096;
    if (dy > 4096) dy = 4096;
    if (dy < -4096) dy = -4096;
    gfx_pointer_set(p, p->x + dx * p->step_x, p->y + dy);
}

int gfx_pointer_mouse(struct gfx_pointer *p, struct gfx_pointer_event *ev)
{
    struct mouse m;
    int n = sys_mouse_next(&m);
    ev->dx = ev->dy = ev->wheel = 0;
    ev->pressed = ev->released = 0;
    ev->buttons = n >= 0 ? (uint8_t)m.buttons : 0;
    if (n == 1) {
        int x = p->x, y = p->y;
        gfx_pointer_move(p, (int)m.dx, (int)m.dy);
        ev->dx = (int16_t)(p->x - x);
        ev->dy = (int16_t)(p->y - y);
        ev->wheel = (int16_t)m.wheel;
        ev->pressed = (uint8_t)m.pressed;
        ev->released = (uint8_t)m.released;
    }
    ev->x = p->x;
    ev->y = p->y;
    return n;
}
