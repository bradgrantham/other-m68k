/* demo: what the graphics library (gfx.h) and the two video modes can do, a scene at a time.
 *
 *   demo            every scene in turn, round and round
 *   demo N          start at scene N (1..6)
 *
 * A scene moves on by itself after about twelve seconds. The space bar or the joystick
 * button moves on at once; ESC ends the program. The scenes:
 *
 *   1  the 144 colors
 *   2  sprites over a picture, on two pages, a new picture every frame
 *   3  a turning cube of filled triangles
 *   4  text over a moving picture, and a line of text traveling along the bottom
 *   5  thin colored lines: the same figures with a pen one pixel wide and two wide
 *   6  the 640-wide mode: fine lines, 16 grays, 106 letters to a line
 *
 * Everything is laid out inside the part of the page the display shows (the monitor's
 * `margin` setting), which is the clip rectangle gfx_screen gives a page. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "syscalls.h"
#include "hw.h"
#include "gfx.h"

#define SCENES 6
#define STAY 720                        /* frames a scene stays: 12 seconds */
enum { GO_ON = 0, NEXT, QUIT };

#define WHITE HSL(0, 0, 15)
#define BLACK HSL(0, 0, 0)

static const int8_t sintab[256] = {
       0,    3,    6,    9,   12,   16,   19,   22,   25,   28,   31,   34,   37,   40,   43,   46,
      49,   51,   54,   57,   60,   63,   65,   68,   71,   73,   76,   78,   81,   83,   85,   88,
      90,   92,   94,   96,   98,  100,  102,  104,  106,  107,  109,  111,  112,  113,  115,  116,
     117,  118,  120,  121,  122,  122,  123,  124,  125,  125,  126,  126,  126,  127,  127,  127,
     127,  127,  127,  127,  126,  126,  126,  125,  125,  124,  123,  122,  122,  121,  120,  118,
     117,  116,  115,  113,  112,  111,  109,  107,  106,  104,  102,  100,   98,   96,   94,   92,
      90,   88,   85,   83,   81,   78,   76,   73,   71,   68,   65,   63,   60,   57,   54,   51,
      49,   46,   43,   40,   37,   34,   31,   28,   25,   22,   19,   16,   12,    9,    6,    3,
       0,   -3,   -6,   -9,  -12,  -16,  -19,  -22,  -25,  -28,  -31,  -34,  -37,  -40,  -43,  -46,
     -49,  -51,  -54,  -57,  -60,  -63,  -65,  -68,  -71,  -73,  -76,  -78,  -81,  -83,  -85,  -88,
     -90,  -92,  -94,  -96,  -98, -100, -102, -104, -106, -107, -109, -111, -112, -113, -115, -116,
    -117, -118, -120, -121, -122, -122, -123, -124, -125, -125, -126, -126, -126, -127, -127, -127,
    -127, -127, -127, -127, -126, -126, -126, -125, -125, -124, -123, -122, -122, -121, -120, -118,
    -117, -116, -115, -113, -112, -111, -109, -107, -106, -104, -102, -100,  -98,  -96,  -94,  -92,
     -90,  -88,  -85,  -83,  -81,  -78,  -76,  -73,  -71,  -68,  -65,  -63,  -60,  -57,  -54,  -51,
     -49,  -46,  -43,  -40,  -37,  -34,  -31,  -28,  -25,  -22,  -19,  -16,  -12,   -9,   -6,   -3,
};
static inline int sn(unsigned a) { return sintab[a & 255]; }
static inline int cs(unsigned a) { return sintab[(a + 64) & 255]; }

/* a * b / 128 for two numbers that fit 16 bits: one multiply instruction on the 68000 */
static inline int mul7(int a, int b) { return ((int16_t)a * (int16_t)b) >> 7; }

/* ---- keys, the joystick button and the clock ---- */

static int fire_was;

static int ask(void)
{
    int c, r = GO_ON;
    while ((c = sys_pollchar()) >= 0) {
        if (c == 27) return QUIT;
        if (c == ' ') r = NEXT;
    }
    int fire = sys_joystick() & JOY_FIRE;
    if (fire && !fire_was) r = NEXT;
    fire_was = fire;
    return r;
}

/* a still scene: wait for a key, the button, or the time to run out */
static int hold(void)
{
    uint32_t t0 = sys_ticks();
    while (sys_ticks() - t0 < STAY) {
        int r = ask();
        if (r) return r;
        gfx_wait_frame();
    }
    return NEXT;
}

/* the page that is not on show, cleared, and the rectangle to draw in */
struct area { int x, y, w, h; };

static int back(struct gfx_surface *s, struct area *a, int c)
{
    int page = gfx_back(s);
    a->x = s->cx0; a->y = s->cy0; a->w = s->cx1 - s->cx0; a->h = s->cy1 - s->cy0;
    gfx_unclip(s);
    gfx_clear(s, c);                    /* the margins too, so nothing old shows round the edge */
    gfx_clip(s, a->x, a->y, a->w, a->h);
    return page;
}

static void center(struct gfx_surface *s, const struct area *a, int y, const char *str, int fg, int bg)
{
    gfx_text(s, a->x + (a->w - gfx_text_width(s, str)) / 2, y, str, fg, bg);
}

/* ---- 1: the colors ---- */

static int scene_colors(void)
{
    struct gfx_surface s;
    struct area a;
    back(&s, &a, BLACK);
    gfx_text_scale(&s, 4, 3);
    center(&s, &a, a.y + 6, "Griffin Jr.", WHITE, GFX_CLEAR);
    gfx_text_scale(&s, 1, 1);
    center(&s, &a, a.y + 42, "144 colors: 8 hues and 16 grays", HSL(0, 0, 11), GFX_CLEAR);
    int cw = a.w / 16, ch = (a.h - 76) / 9;
    int x0 = a.x + (a.w - 16 * cw) / 2, y0 = a.y + 58;
    for (int row = 0; row < 9; row++)
        for (int l = 0; l < 16; l++)
            gfx_frect(&s, x0 + l * cw, y0 + row * ch, cw, ch - 1, row < 8 ? HSL(row, 1, l) : HSL(0, 0, l));
    center(&s, &a, a.y + a.h - 12, "space: next scene   ESC: quit", HSL(0, 0, 9), GFX_CLEAR);
    gfx_flip();
    return hold();
}

/* ---- 2: sprites ---- */

#define BALLS 6
#define BALL 16

static void landscape(struct gfx_surface *s, const struct area *a)
{
    int band = a->h / 16 + 1;
    for (int i = 0; i < 16; i++)                            /* a sky that pales toward the horizon */
        gfx_frect(s, a->x, a->y + i * band, a->w, band, HSL(3, 1, 3 + i * 2 / 3));
    gfx_fcircle(s, a->x + a->w * 3 / 4, a->y + a->h / 4, a->h / 9, HSL(7, 1, 14));      /* a sun */
    gfx_fellipse(s, a->x + a->w / 4, a->y + a->h, a->w / 2, a->h / 3, HSL(1, 1, 5));    /* two hills */
    gfx_fellipse(s, a->x + a->w * 4 / 5, a->y + a->h, a->w / 2, a->h / 4, HSL(1, 1, 7));
    gfx_text(s, a->x + 6, a->y + 6, "six sprites, two pages", WHITE, GFX_CLEAR);
}

static int scene_sprites(void)
{
    static uint8_t mem[BALLS][BALL * BALL];
    struct gfx_surface s, other, img[BALLS];
    struct gfx_sprite sp[BALLS];
    struct area a;
    int x[BALLS], y[BALLS], vx[BALLS], vy[BALLS], r = GO_ON;

    int page = back(&s, &a, BLACK);
    landscape(&s, &a);
    gfx_screen(&other, !page);                              /* the same picture on the page on show */
    gfx_unclip(&other);
    gfx_unclip(&s);
    gfx_blit(&other, 0, 0, &s, 0, 0, s.w, s.h);
    for (int i = 0; i < BALLS; i++) {
        gfx_buffer(&img[i], mem[i], BALL, BALL, GFX_COLOR);
        gfx_clear(&img[i], BLACK);                          /* black is the see-through color */
        gfx_fellipse(&img[i], 8, 8, 7, 7, HSL(i + 1, 1, 9));
        gfx_fellipse(&img[i], 6, 5, 2, 2, HSL(i + 1, 1, 15));
        if (gfx_sprite_init(&sp[i], &img[i], BLACK) != 0) { while (i-- > 0) gfx_sprite_free(&sp[i]); return NEXT; }
        x[i] = a.x + 10 + i * (a.w - 40) / BALLS;
        y[i] = a.y + 20 + i * 23 % (a.h - 60);
        vx[i] = 1 + i % 3;
        vy[i] = 1 + (i + 1) % 2;
    }
    uint32_t t0 = sys_ticks();
    while (!r && sys_ticks() - t0 < STAY) {
        page = gfx_back(&s);
        for (int i = BALLS - 1; i >= 0; i--) gfx_sprite_erase(&sp[i], page);   /* what was drawn here two frames ago */
        for (int i = 0; i < BALLS; i++) {
            x[i] += vx[i]; y[i] += vy[i];
            if (x[i] < a.x || x[i] > a.x + a.w - BALL) { vx[i] = -vx[i]; x[i] += 2 * vx[i]; }
            if (y[i] < a.y || y[i] > a.y + a.h - BALL) { vy[i] = -vy[i]; y[i] += 2 * vy[i]; }
            gfx_sprite_draw(&sp[i], page, &s, x[i], y[i]);
        }
        gfx_flip();
        r = ask();
    }
    for (int i = 0; i < BALLS; i++) gfx_sprite_free(&sp[i]);
    return r ? r : NEXT;
}

/* ---- 3: a cube ---- */

static const int8_t corner[8][3] = {
    { -1, -1, -1 }, { 1, -1, -1 }, { 1, 1, -1 }, { -1, 1, -1 }, { -1, -1, 1 }, { 1, -1, 1 }, { 1, 1, 1 }, { -1, 1, 1 },
};
static const uint8_t face[6][4] = {     /* corners in order round each face, seen from outside */
    { 0, 3, 2, 1 }, { 4, 5, 6, 7 }, { 0, 1, 5, 4 }, { 2, 3, 7, 6 }, { 1, 2, 6, 5 }, { 0, 4, 7, 3 },
};

static int scene_cube(void)
{
    struct gfx_surface s;
    struct area a;
    struct { int x, y, w, h; } was[2] = { { 0, 0, 0, 0 }, { 0, 0, 0, 0 } };   /* what the cube covered on each page */
    int r = GO_ON, num, den;
    for (int i = 0; i < 2; i++) {                           /* both pages start the same */
        back(&s, &a, BLACK);
        gfx_text(&s, a.x + 6, a.y + 6, "filled triangles", WHITE, GFX_CLEAR);
        gfx_flip();
    }
    gfx_aspect(&s, &num, &den);
    int size = a.h / 5;                                     /* half an edge, in lines */
    int sizex = size * den / num;                           /* and in pixels across */
    int cx = a.x + a.w / 2, cy = a.y + a.h / 2 + 4;
    uint32_t t0 = sys_ticks();
    while (!r && sys_ticks() - t0 < STAY) {
        unsigned ta = (sys_ticks() - t0) / 2, tb = ta / 2 + 20;    /* turned by the clock, however long a picture takes */
        int page = gfx_back(&s);
        gfx_frect(&s, was[page].x, was[page].y, was[page].w, was[page].h, BLACK);
        int px[8], py[8], pz[8];
        int sa = sn(ta), ca = cs(ta), sb = sn(tb), cb = cs(tb);
        int x0 = 32767, y0 = 32767, x1 = -32768, y1 = -32768;
        for (int i = 0; i < 8; i++) {
            int x = corner[i][0] * 127, y = corner[i][1] * 127, z = corner[i][2] * 127;
            int x2 = mul7(x, ca) - mul7(z, sa), z2 = mul7(x, sa) + mul7(z, ca);       /* about the upright axis */
            int y2 = mul7(y, cb) - mul7(z2, sb), z3 = mul7(y, sb) + mul7(z2, cb);     /* then tipped */
            px[i] = cx + mul7(x2, sizex);
            py[i] = cy + mul7(y2, size);
            pz[i] = z3;
            if (px[i] < x0) x0 = px[i];
            if (px[i] > x1) x1 = px[i];
            if (py[i] < y0) y0 = py[i];
            if (py[i] > y1) y1 = py[i];
        }
        for (int f = 0; f < 6; f++) {
            const uint8_t *v = face[f];
            /* which way the face is turned: the sign of the area its corners make on the screen */
            int32_t turn = (int32_t)(int16_t)(px[v[1]] - px[v[0]]) * (int16_t)(py[v[2]] - py[v[0]])
                         - (int32_t)(int16_t)(py[v[1]] - py[v[0]]) * (int16_t)(px[v[2]] - px[v[0]]);
            if (turn >= 0) continue;                        /* facing away */
            int toward = -(pz[v[0]] + pz[v[1]] + pz[v[2]] + pz[v[3]]) / 4;   /* 0..127: how squarely it faces us */
            int c = HSL(f + 1, 1, 5 + (toward < 0 ? 0 : toward) / 13);
            gfx_ftri(&s, px[v[0]], py[v[0]], px[v[1]], py[v[1]], px[v[2]], py[v[2]], c);
            gfx_ftri(&s, px[v[0]], py[v[0]], px[v[2]], py[v[2]], px[v[3]], py[v[3]], c);
        }
        was[page].x = x0; was[page].y = y0; was[page].w = x1 - x0 + 1; was[page].h = y1 - y0 + 1;
        gfx_flip();
        r = ask();
    }
    return r ? r : NEXT;
}

/* ---- 4: text over a picture ---- */

static int scene_text(void)
{
    static const char msg[] = "A line of text can go anywhere on a picture, at any size, with the picture "
                              "showing through it or on a color of its own.      ";
    struct gfx_surface s;
    struct area a;
    int r = GO_ON, off, len = (int)strlen(msg) * 6;
    unsigned t;
    back(&s, &a, BLACK);
    gfx_flip();
    back(&s, &a, BLACK);
    int bars = (a.h - 20) / 8;
    uint32_t t0 = sys_ticks();
    while (!r && sys_ticks() - t0 < STAY) {
        t = (sys_ticks() - t0) / 4;                         /* moved by the clock, however long a picture takes */
        off = (int)((sys_ticks() - t0) % (uint32_t)len);    /* a pixel a frame */
        gfx_back(&s);
        gfx_clip(&s, a.x, a.y, a.w, a.h - 12);
        for (int i = 0; i < bars; i++)                      /* bands of color that drift */
            gfx_frect(&s, a.x, a.y + i * 8, a.w, 8, HSL(((i + (t >> 3)) >> 2) & 7, 1, 4 + ((sn(i * 9 + t * 3) + 127) >> 5)));
        gfx_text_scale(&s, 2, 2);
        center(&s, &a, a.y + a.h / 2 - 34, "text over", WHITE, GFX_CLEAR);
        center(&s, &a, a.y + a.h / 2 - 10, "a picture", BLACK, GFX_CLEAR);
        gfx_text_scale(&s, 1, 1);
        center(&s, &a, a.y + a.h / 2 + 22, " or on a color of its own ", WHITE, HSL(4, 1, 4));
        gfx_clip(&s, a.x, a.y + a.h - 11, a.w, 10);         /* the traveling line, cut off at the margins */
        int x = a.x - off;
        do { gfx_text(&s, x, a.y + a.h - 11, msg, HSL(0, 0, 14), BLACK); x += len; } while (x < a.x + a.w);
        gfx_flip();
        r = ask();
    }
    return r ? r : NEXT;
}

/* ---- 5: thin colored lines ---- */

static void figures(struct gfx_surface *s, int cx, int cy, int size)
{
    struct gfx_point star[5];
    int num, den;
    gfx_aspect(s, &num, &den);
    for (int i = 0; i < 5; i++) {                           /* every second point of a pentagon */
        unsigned ang = (unsigned)(i * 2 * 256 / 5) - 64;
        star[i].x = (int16_t)(cx + mul7(cs(ang), size) * den / num);
        star[i].y = (int16_t)(cy + mul7(sn(ang), size));
    }
    gfx_poly(s, star, 5, HSL(7, 1, 12));
    gfx_circle(s, cx, cy, size, HSL(3, 1, 12));
    for (int h = 0; h < 8; h++)                             /* an upright line in each hue */
        gfx_line(s, cx - 28 + h * 8, cy + size + 8, cx - 28 + h * 8, cy + size + 28, HSL(h, 1, 12));
}

static int scene_pen(void)
{
    struct gfx_surface s;
    struct area a;
    back(&s, &a, BLACK);
    center(&s, &a, a.y + 6, "Thin colored lines", WHITE, GFX_CLEAR);
    int size = a.h / 4, lx = a.x + a.w / 4, rx = a.x + a.w * 3 / 4, cy = a.y + a.h / 2 - 12;
    figures(&s, lx, cy, size);
    gfx_pen(&s, 2, 1);
    figures(&s, rx, cy, size);
    gfx_pen(&s, 1, 1);
    gfx_text(&s, lx - 27, a.y + a.h - 24, "pen 1 x 1", HSL(0, 0, 12), GFX_CLEAR);
    gfx_text(&s, rx - 27, a.y + a.h - 24, "pen 2 x 1", HSL(0, 0, 12), GFX_CLEAR);
    center(&s, &a, a.y + a.h - 12, "which side keeps its colors?", HSL(0, 0, 9), GFX_CLEAR);
    gfx_flip();
    return hold();
}

/* ---- 6: 640 wide ---- */

static int scene_wide(void)
{
    static const char page[] =
        "640 pixels a line, in 16 grays.\n\n"
        "These are the 6 x 10 letters of the 53-column screen. Here they fit 106 to a line, and a pixel\n"
        "is half as wide as it is in color, so fine lines and small print come out sharp.\n\n"
        "The fan above is drawn with single lines a pixel wide. The circles are round because the\n"
        "library allows for the shape of a pixel, which is 3/7 as wide as it is high in this mode.";
    struct gfx_surface s;
    struct area a;
    if (gfx_mode(VIDEO_MODE_640) < 0) return NEXT;          /* a BIOS without the mode */
    back(&s, &a, 0);
    int top = a.h / 2;
    for (int x = 0; x < a.w / 2; x += 6)                    /* a fan of lines */
        gfx_line(&s, a.x + a.w / 4, a.y + top - 4, a.x + x, a.y + 14, 9 + (x / 6) % 7);
    for (int rad = top / 2 - 12; rad > 4; rad -= 8)         /* rings */
        gfx_circle(&s, a.x + a.w * 3 / 4, a.y + top / 2 + 6, rad, 15);
    for (int g = 0; g < 16; g++)                            /* the 16 grays */
        gfx_frect(&s, a.x + 8 + g * ((a.w - 16) / 16), a.y + top + 2, (a.w - 16) / 16, 14, g);
    gfx_text_font(&s, GFX_FONT_8X10);
    gfx_text(&s, a.x + 8, a.y + 2, "The 640-wide mode", 15, GFX_CLEAR);
    gfx_text_font(&s, GFX_FONT_6X10);
    gfx_text(&s, a.x + 2, a.y + top + 24, page, 13, GFX_CLEAR);
    gfx_flip();
    int r = hold();
    gfx_mode(VIDEO_MODE_320);
    for (int i = 0; i < 2; i++) {                           /* the same bytes mean another picture now */
        struct gfx_surface p;
        gfx_screen(&p, i);
        gfx_unclip(&p);
        gfx_clear(&p, BLACK);
    }
    return r;
}

int main(int argc, char **argv)
{
    static int (*const scene[SCENES])(void) = { scene_colors, scene_sprites, scene_cube, scene_text, scene_pen, scene_wide };
    int n = argc > 1 ? atoi(argv[1]) - 1 : 0;
    if (n < 0 || n >= SCENES) { printf("usage: demo [1..%d]\n", SCENES); return 2; }
    gfx_mode(VIDEO_MODE_320);
    while (scene[n]() != QUIT) n = (n + 1) % SCENES;
    gfx_done();
    sys_con_clear();
    return 0;
}
