/* check.c: is a file that the paint program saved the picture it should be?
 *
 *   check CASE FILE.BMP
 *
 * Each case draws, with the graphics library on the PC, what run.sh told the program to
 * draw with the mouse, the keys or the joystick, and compares it pixel for pixel with the
 * file. The numbers here and the steps in run.sh go together. */
#include <stdio.h>
#include <string.h>
#include "gfx.h"
#include "hw.h"

static uint8_t want_mem[320 * 240], got_mem[320 * 240];
static struct gfx_surface want, got;

static void surfaces(int wide)
{
    gfx_buffer(&want, want_mem, wide ? 640 : 320, 240, wide ? GFX_WIDE : GFX_COLOR);
    gfx_buffer(&got, got_mem, wide ? 640 : 320, 240, wide ? GFX_WIDE : GFX_COLOR);
    memset(got_mem, 0x55, sizeof got_mem);      /* so that a file that covers too little shows */
}

/* a brush stroke through n points: the pen is size lines square and the point is its middle */
static void stroke(int size, int c, int n, const int *xy)
{
    int u = want.format == GFX_WIDE ? 2 : 1, ox = size * u / 2, oy = size / 2;
    gfx_pen(&want, size * u, size);
    gfx_dot(&want, xy[0] - ox, xy[1] - oy, c);
    for (int i = 1; i < n; i++) gfx_line(&want, xy[2 * i - 2] - ox, xy[2 * i - 1] - oy, xy[2 * i] - ox, xy[2 * i + 1] - oy, c);
    gfx_pen(&want, 1, 1);
}
#define STROKE(size, c, ...) do { static const int p_[] = { __VA_ARGS__ }; stroke(size, c, (int)(sizeof p_ / sizeof p_[0] / 2), p_); } while (0)

static void tools(void)
{
    surfaces(0);
    STROKE(2, 15, 60, 60, 100, 90, 140, 60);                   /* the brush */
    gfx_pen(&want, 2, 2);                                       /* a line in a hue */
    gfx_line(&want, 159, 79, 219, 119, HSL(1, 1, 15));
    gfx_frect(&want, 70, 180, 51, 41, HSL(2, 1, 15));           /* a filled rectangle */
    gfx_pen(&want, 8, 8);                                       /* an ellipse with the widest brush */
    gfx_ellipse(&want, 246, 176, 40, 25, 15);
    gfx_pen(&want, 1, 1);
    gfx_flood(&want, 250, 180, HSL(4, 1, 15));                  /* filled inside */
    gfx_text(&want, 20, 30, "Griffin Jr.", HSL(3, 1, 15), GFX_CLEAR);
    STROKE(4, 0, 20, 200, 300, 200);                            /* the right button: the background color */
    STROKE(4, HSL(2, 1, 15), 100, 30, 200, 30);                 /* in a color picked from the rectangle */
    /* a line drawn and undone, and a line given up half way, leave nothing */
}

static void two(void)           /* the file of `tools` opened again, with two dots from the keyboard */
{
    tools();
    STROKE(2, 15, 160, 120);
    STROKE(2, 15, 168, 128);
}

static void joy(void)           /* the joystick held right with its button down, from the middle to the edge */
{
    surfaces(0);
    STROKE(2, 15, 160, 120, 319, 120);
}

static void wide(void)
{
    surfaces(1);
    STROKE(2, 15, 220, 80, 280, 80);
    gfx_frect(&want, 280, 100, 81, 31, 11);
    gfx_text(&want, 160, 190, "640 wide", 11, GFX_CLEAR);
}

static void marg(void)          /* with margins set: the pointer stops at them, a fill does not */
{
    surfaces(0);
    STROKE(2, 15, 16, 10, 116, 110, 216, 210, 295, 227);
    gfx_flood(&want, 195, 227, HSL(0, 1, 15));
}

static void dot(void)
{
    surfaces(0);
    STROKE(2, 15, 160, 120);
}

static const struct { const char *name; void (*draw)(void); } cases[] = {
    { "tools", tools }, { "two", two }, { "joy", joy }, { "wide", wide }, { "marg", marg }, { "dot", dot },
};

int main(int argc, char **argv)
{
    if (argc != 3) { fprintf(stderr, "usage: check CASE FILE.BMP\n"); return 2; }
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        if (strcmp(argv[1], cases[i].name)) continue;
        cases[i].draw();
        int r = gfx_load_bmp(&got, argv[2]);
        if (r != 0) { printf("%s: cannot read %s (%d)\n", argv[1], argv[2], r); return 1; }
        long differ = 0;
        int fx = -1, fy = -1;
        for (int y = 0; y < want.h; y++)
            for (int x = 0; x < want.w; x++)
                if (gfx_get(&want, x, y) != gfx_get(&got, x, y)) { if (!differ++) { fx = x; fy = y; } }
        if (!differ) { printf("%s: same\n", argv[1]); return 0; }
        printf("%s: %ld pixels differ, the first at %d, %d: file %d, expected %d\n", argv[1], differ, fx, fy,
               gfx_get(&got, fx, fy), gfx_get(&want, fx, fy));
        return 1;
    }
    fprintf(stderr, "check: no case %s\n", argv[1]);
    return 2;
}
