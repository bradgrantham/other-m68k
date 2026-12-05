/* mousetest: show what the mouse is doing. Any key quits.
 *
 *   mousetest        a line of text whenever something changes: where a pointer kept here
 *                    would be, the buttons, the wheel, and how many reports have come
 *   mousetest -p     a pointer on the screen. Hold the left button to draw, press the right
 *                    one to wipe the screen, turn the wheel (or press the middle button) to
 *                    change the color
 *
 * The BIOS holds no pointer: it queues what the mouse reports, a report being counts moved
 * since the one before, the buttons and the wheel (docs/programmers-guide.md, "The mouse").
 * The text mode asks for the sum of what is waiting, once a frame (sys_mouse). The pointer
 * mode takes the reports one at a time (sys_mouse_next) and draws a line for each, so the
 * line follows the path the mouse took even when this loop falls behind, and begins and
 * ends where the button went down and came up.
 *
 * A count is a quarter of a millimeter on the desk for an old mouse, less for most new ones.
 * A count is one pixel here, down and
 * across, and two pixels across when the screen is 640 wide. */
#include <stdio.h>
#include <string.h>
#include "syscalls.h"
#include "hw.h"
#include "gfx.h"

static int clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

/* Wait for a mouse, since one plugged in a moment ago takes a second to start. 0 if a key
 * was pressed first. */
static int wait_for_mouse(struct mouse *m)
{
    int told = 0;
    while (sys_mouse(m) == E_NODEV) {
        if (!told) { printf("no mouse yet: plug one into a USB socket\n(any key quits)\n"); told = 1; }
        sys_wait_vblank();
        if (sys_pollchar() >= 0) return 0;
    }
    return 1;
}

static void text_mode(void)
{
    struct mouse m;
    int x = VIDEO_WIDTH / 2, y = VIDEO_HEIGHT / 2, wheel = 0, changed = 1;
    unsigned long reports = 0, held = 0;            /* held: every button that was down since the last line */
    if (!wait_for_mouse(&m)) return;
    printf("mouse%s (any key quits)\n", (m.flags & MOUSE_WHEEL) ? " with a wheel" : "");
    for (int frame = 0;; frame++) {
        sys_wait_vblank();
        int n = sys_mouse(&m);
        if (n > 0) {
            x = clamp(x + (int)m.dx, 0, VIDEO_WIDTH - 1);
            y = clamp(y + (int)m.dy, 0, VIDEO_HEIGHT - 1);
            wheel += (int)m.wheel;
            reports += (unsigned long)n;
            held |= m.pressed;
            changed = 1;
        }
        held |= m.buttons;
        if (changed && frame % 10 == 0) {               /* six lines a second at most */
            printf("x %3d y %3d  %s%s%s  wheel %d  reports %lu\n", x, y, (held & MOUSE_LEFT) ? "L" : "-",
                   (held & MOUSE_MIDDLE) ? "M" : "-", (held & MOUSE_RIGHT) ? "R" : "-", wheel, reports);
            changed = 0;
            held = 0;
        }
        if (sys_pollchar() >= 0) break;
    }
}

/* the pointer: an arrow, X white, o black, the rest see-through */
#define PTR_W 8
#define PTR_H 12
static const char arrow[PTR_H][PTR_W + 1] = {
    "o.......",
    "oo......",
    "oXo.....",
    "oXXo....",
    "oXXXo...",
    "oXXXXo..",
    "oXXXXXo.",
    "oXXXXooo",
    "oXoXXo..",
    "oo.oXXo.",
    "o..oXXo.",
    "....oo..",
};
#define WHITE 15                /* HSL(0, 0, 15), and the brightest of a wide surface's sixteen grays */
#define BLACK 0
#define KEY   1                 /* the pointer's see-through color: a gray that is nearly black */

static void pointer_mode(void)
{
    static const uint8_t hues[] = { HSL(0, 0, 15), HSL(1, 1, 9), HSL(2, 1, 10), HSL(3, 1, 11), HSL(4, 1, 10),
                                    HSL(5, 1, 9), HSL(6, 1, 9), HSL(7, 1, 9) };
    static const uint8_t grays[] = { 15, 12, 9, 6 };
    static uint8_t mem[PTR_W * PTR_H];
    struct gfx_surface scr, img;
    struct gfx_sprite sp;
    struct mouse m;
    if (!wait_for_mouse(&m)) return;
    if (gfx_screen(&scr, 0) != 0) return;
    int wide = scr.format == GFX_WIDE;
    int ncolors = wide ? (int)sizeof grays : (int)sizeof hues, color = 0;
    const uint8_t *colors = wide ? grays : hues;
    gfx_buffer(&img, mem, PTR_W, PTR_H, scr.format);
    for (int y = 0; y < PTR_H; y++)
        for (int x = 0; x < PTR_W; x++)
            gfx_pixel(&img, x, y, arrow[y][x] == 'X' ? WHITE : arrow[y][x] == 'o' ? BLACK : KEY);
    if (gfx_sprite_init(&sp, &img, KEY) != 0) return;

    int x0 = scr.cx0, y0 = scr.cy0, x1 = scr.cx1 - 1, y1 = scr.cy1 - 1;
    int x = (x0 + x1) / 2, y = (y0 + y1) / 2, wipe = 1;
    for (;;) {
        sys_wait_vblank();
        /* the pointer is taken off the screen only when something is about to change under it */
        int n = sys_mouse_next(&m);
        if (n != 1 && !wipe) {
            if (sys_pollchar() >= 0) break;
            continue;
        }
        gfx_sprite_erase(&sp, 0);
        for (; n == 1; n = sys_mouse_next(&m)) {
            int nx = clamp(x + (int)m.dx * (wide ? 2 : 1), x0, x1), ny = clamp(y + (int)m.dy, y0, y1);
            if (m.buttons & MOUSE_LEFT) gfx_line(&scr, x, y, nx, ny, colors[color]);
            x = nx;
            y = ny;
            if (m.pressed & MOUSE_RIGHT) wipe = 1;
            int turn = (int)m.wheel + ((m.pressed & MOUSE_MIDDLE) ? 1 : 0);
            if (turn) {
                color = ((color + turn) % ncolors + ncolors) % ncolors;
                gfx_frect(&scr, x1 - 11, y0, 12, 10, colors[color]);
            }
        }
        if (wipe) {
            gfx_clear(&scr, BLACK);
            gfx_text(&scr, x0, y0, "left: draw  right: wipe  wheel: color", WHITE, BLACK);
            gfx_text(&scr, x0, y0 + 10, "any key quits", WHITE, BLACK);
            gfx_frect(&scr, x1 - 11, y0, 12, 10, colors[color]);
            wipe = 0;
        }
        gfx_sprite_draw(&sp, 0, &scr, x, y);
        if (sys_pollchar() >= 0) break;
    }
    gfx_sprite_free(&sp);
    sys_con_clear();
}

int main(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "-p")) pointer_mode();
    else if (argc > 1) { printf("usage: mousetest [-p]\n"); return 1; }
    else text_mode();
    return 0;
}
