/* lander: set a lander down on the Moon, on Mars or on Titan, with the joystick or the keys.
 *
 *   lander [-m | -t] [-a] [-q] [SITE]
 *
 *   -m  Mars: more than twice the Moon's gravity, thin air and wind
 *   -t  Titan: a little less gravity than the Moon and thick air
 *   -a  it flies itself, until a key is pressed
 *   -q  no sound
 *   SITE  the site to start at (1 and up); a site is the same ground every time
 *
 *   stick or arrows left and right   tilt
 *   button, stick up, Space, arrow up   the engine
 *   P pause   R the site again (the fuel burned is gone)   Esc leave
 *
 * This file is the screen, the sound and the controls. The ground, the flight, the landing
 * rules and the automatic pilot are lander_core.c, which makes no BIOS call and is tested
 * on the PC (test/lander_test.c).
 *
 * HOW IT DRAWS. The sky and the ground are drawn once for a site, on both pages. From then
 * on a frame is: on the page that is not on show, put back what was under the lander,
 * write the numbers that changed, draw the lander in its new place, and show that page at
 * the next frame. Nothing is ever changed on the page being shown, so nothing flickers.
 * The lander is one sprite of the graphics library, 28 x 28, whose picture is one of 72
 * made when the program starts: 24 tilts, each with no flame, a short one and a long one.
 * The flight is stepped once for every frame of the television that has gone by, so the
 * game keeps time if a frame takes too long to draw.
 *
 * Messages are drawn on the page on show while nothing else moves, over a copy of what
 * they cover. The pieces of a crashed lander are lines on the page on show, each rubbed
 * out by copying its rectangle from the other page, which holds the scene without them.
 *
 * Colored things are at least two pixels wide, and the two speeds are black figures on a
 * green or red block, because on a television a colored line one pixel wide keeps its
 * brightness and loses its hue (programmer's guide, "Thin colored lines"). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "syscalls.h"
#include "hw.h"
#include "gfx.h"
#include "lander.h"

#define ONE 65536L
#define SPR 28                          /* the lander's picture: 28 x 28, its middle at (14, 14) */
#define KEY 1                           /* the see-through color of those pictures */

#define C_WHITE 15
#define C_LABEL 10
#define C_HULL  13
#define C_GOOD  HSL(1, 1, 11)
#define C_BAD   HSL(6, 1, 10)
#define C_FUEL  HSL(0, 1, 12)

static struct lander G;
static const struct lander_world *world = &lander_worlds[LANDER_MOON];
static int first_site = 1, demo, quiet;

static struct gfx_surface pg[2];        /* the two pages, clipped to what the display shows */
static struct gfx_surface full[2];      /* and whole */
static int shown;                       /* the page on show */
static int safe_x, safe_y, safe_w;

static struct gfx_sprite sp;
static uint8_t img_mem[3][LANDER_ANGLES][SPR * SPR];
static struct gfx_surface img[3][LANDER_ANGLES];        /* the part of each picture that is not empty... */
static int8_t img_x[3][LANDER_ANGLES], img_y[3][LANDER_ANGLES];     /* ...and where in the 28 x 28 it is */
static struct gfx_surface img_whole;

/* ---- the lander's pictures --------------------------------------------------------------- */

static const int8_t s_body[]   = { -3,-7, 3,-7, 6,-4, 6,0, 3,2, -3,2, -6,0, -6,-4 };
static const int8_t s_window[] = { -2,-5, 2,-5, 2,-3, -2,-3 };
static const int8_t s_stage[]  = { -4,2, 4,2, 4,4, -4,4 };
static const int8_t s_nozzle[] = { -2,4, 2,4, 3,6, -3,6 };
static const int8_t s_legs[]   = { -5,3, -7,7,  5,3, 7,7,  -8,7, -6,7,  6,7, 8,7 };     /* four lines */
static const int8_t s_flame1[] = { -2,7, 2,7, 0,10 };
static const int8_t s_flame2[] = { -2,7, 2,7, 0,13 };
static const int8_t s_flame3[] = { -1,7, 1,7, 0,10 };

static void turned(int angle, int x, int y, struct gfx_point *p)
{
    int32_t sn = lander_sine[angle], cs = lander_sine[(angle + 6) % LANDER_ANGLES];
    p->x = (int16_t)(SPR / 2 + ((x * cs - y * sn + ONE / 2) >> 16));
    p->y = (int16_t)(SPR / 2 + ((x * sn + y * cs + ONE / 2) >> 16));
}

static void shape(struct gfx_surface *s, int angle, const int8_t *xy, int n, int c)
{
    struct gfx_point p[8];
    for (int i = 0; i < n; i++) turned(angle, xy[2 * i], xy[2 * i + 1], &p[i]);
    gfx_fpoly(s, p, n, c);
    gfx_poly(s, p, n, c);
}

/* The pictures of the first six tilts are drawn; the other eighteen are those turned by
 * one, two and three quarter turns, pixel for pixel, which is exact and much quicker than
 * drawing them. */
static void make_pictures(void)
{
    struct gfx_surface *s = &img_whole;
    for (int f = 0; f < 3; f++)
        for (int a = 0; a < LANDER_ANGLES; a++) {
            uint8_t *m = img_mem[f][a];
            memset(m, KEY, SPR * SPR);
            if (a < 6) {
                gfx_buffer(s, m, SPR, SPR, GFX_COLOR);
                if (f == 1) shape(s, a, s_flame1, 3, HSL(7, 1, 12));
                if (f == 2) { shape(s, a, s_flame2, 3, HSL(7, 1, 12)); shape(s, a, s_flame3, 3, HSL(0, 1, 15)); }
                shape(s, a, s_body, 8, C_HULL);
                shape(s, a, s_window, 4, HSL(4, 1, 9));
                shape(s, a, s_stage, 4, HSL(0, 1, 10));
                shape(s, a, s_nozzle, 4, 7);
                for (int i = 0; i < 4; i++) {
                    struct gfx_point p, q;
                    turned(a, s_legs[4 * i], s_legs[4 * i + 1], &p);
                    turned(a, s_legs[4 * i + 2], s_legs[4 * i + 3], &q);
                    gfx_line(s, p.x, p.y, q.x, q.y, i < 2 ? C_HULL : C_WHITE);
                }
            } else {
                const uint8_t *from = img_mem[f][a - 6];
                for (int y = 1; y < SPR; y++)                   /* (dx, dy) from the middle goes to (-dy, dx) */
                    for (int x = 0; x < SPR; x++) m[x * SPR + (SPR - y)] = from[y * SPR + x];
            }
            /* a sprite costs time for every pixel of its picture, see-through or not: keep the part that is used */
            int x0 = SPR, y0 = SPR, x1 = 0, y1 = 0;
            const uint8_t *p = m;
            for (int y = 0; y < SPR; y++)
                for (int x = 0; x < SPR; x++)
                    if (*p++ != KEY) {
                        if (x < x0) x0 = x;
                        if (x > x1) x1 = x;
                        if (y < y0) y0 = y;
                        y1 = y;
                    }
            gfx_buffer(&img[f][a], m + y0 * SPR + x0, x1 - x0 + 1, y1 - y0 + 1, GFX_COLOR);
            img[f][a].stride = SPR;
            img_x[f][a] = (int8_t)x0;
            img_y[f][a] = (int8_t)y0;
        }
    gfx_buffer(&img_whole, img_mem[0][0], SPR, SPR, GFX_COLOR);     /* the size the sprite keeps room for */
}

/* ---- sound ------------------------------------------------------------------------------- */

/* Four sounds mixed into the BIOS's audio stream, a frame's worth of samples (262) at a
 * time: the engine (noise with the top taken off), a beep, a thump and a crash that die
 * away. The stream is open only while something sounds, because a stream costs an
 * interrupt for every line of the picture. */
#define SND_FRAME 262
static uint8_t *snd_buf;
static int snd_open;
static int snd_engine, snd_beep, snd_thump, snd_crash;     /* the last three: frames left */
static uint16_t snd_lfsr = 0xACE1;
static int snd_low, snd_count;

static void snd_fill(uint8_t *o)
{
    int engine = snd_engine, beep = snd_beep > 0, thump = snd_thump, crash = snd_crash;
    int low = snd_low;
    unsigned lfsr = snd_lfsr, n = (unsigned)snd_count;
    if (engine && !beep && !thump && !crash) {          /* the usual case, made short: a new value every second sample */
        for (int i = 0; i < SND_FRAME; i += 2) {
            lfsr = (lfsr >> 1) ^ (-(lfsr & 1u) & 0xB400u);
            low += ((int)(lfsr & 63) - 32 - low) >> 1;
            o[i] = o[i + 1] = (uint8_t)(128 + low * 2);
        }
        snd_lfsr = (uint16_t)lfsr;
        snd_low = low;
        return;
    }
    for (int i = 0; i < SND_FRAME; i++, n++) {
        int v = 0;
        if (engine || crash) {
            int r = (int)(lfsr & 63) - 32;
            if (i & 1) lfsr = (lfsr >> 1) ^ (-(lfsr & 1u) & 0xB400u);
            else low += (r - low) >> 1;
            if (engine) v += low * 2;
            if (crash) v += r * crash >> 4;
        }
        if (beep) v += (n / 9) & 1 ? 18 : -18;                  /* about 870 Hz */
        if (thump) v += (n / 110) & 1 ? thump * 4 : -thump * 4; /* about 70 Hz */
        if (v > 120) v = 120;
        if (v < -120) v = -120;
        o[i] = (uint8_t)(128 + v);
    }
    snd_lfsr = (uint16_t)lfsr;
    snd_low = low;
    snd_count = (int)(n % 1980);        /* a whole number of both tones' periods */
    if (snd_beep > 0) snd_beep--;
    if (snd_thump > 0) snd_thump--;
    if (snd_crash > 0) snd_crash--;
}

static void snd_stop(void)
{
    if (snd_open) sys_audio_last(NULL, 0);
    snd_open = 0;
    snd_buf = NULL;
}

/* once a frame; frames is how many frames of the television went by */
static void snd_frame(int frames)
{
    if (quiet) return;
    if (!snd_engine && !snd_beep && !snd_thump && !snd_crash) { snd_stop(); return; }
    if (!snd_open) {
        snd_buf = sys_audio_start(SND_FRAME);
        if (!snd_buf) { quiet = 1; return; }
        snd_open = 1;
        frames++;                       /* one buffer ahead */
    }
    for (int i = 0; i < frames; i++) {
        if (!snd_buf) snd_buf = sys_audio_next(NULL, 0);
        if (!snd_buf) break;
        snd_fill(snd_buf);
        snd_buf = sys_audio_next(snd_buf, 0);
    }
}

/* ---- controls ---------------------------------------------------------------------------- */

/* The keys are read as presses and releases (sys_key_event), because they are held. A key
 * held down comes again as presses; held[] is there to tell the first one. The codes are
 * the machine's (those of PS/2 scan code set 2). */
#define SC_SPACE 0x29
#define SC_ENTER 0x5A
#define SC_ESC   0x76
#define SC_P     0x4D
#define SC_R     0x2D
#define SC_LEFT  0x26B
#define SC_RIGHT 0x274
#define SC_UP    0x275

static uint8_t held[0x300 / 8];
static int ev_quit, ev_pause, ev_again, ev_go, ev_any;
static int last_joy;

static int is_held(int code) { return held[code >> 3] >> (code & 7) & 1; }

/* take what the keyboard and the joystick did since the last call */
static void input(void)
{
    int ev;
    ev_pause = ev_again = ev_go = ev_any = 0;
    while (sys_pollchar() >= 0) ;       /* the BIOS queues characters too: keep that queue empty */
    while ((ev = sys_key_event()) >= 0) {
        int code = ev & 0x2FF;
        if (ev & KEY_RELEASE) { held[code >> 3] &= (uint8_t)~(1 << (code & 7)); continue; }
        if (is_held(code)) continue;
        held[code >> 3] |= (uint8_t)(1 << (code & 7));
        ev_any = 1;
        if (code == SC_ESC) ev_quit = 1;
        if (code == SC_P) ev_pause = 1;
        if (code == SC_R) ev_again = 1;
        if (code == SC_SPACE || code == SC_ENTER) ev_go = 1;
    }
    int joy = sys_joystick();
    if (joy < 0) joy = 0;
    if ((joy & JOY_FIRE) && !(last_joy & JOY_FIRE)) ev_go = 1;
    last_joy = joy;
}

static int controls(void)
{
    int c = 0;
    if (is_held(SC_LEFT) || (last_joy & JOY_LEFT)) c |= LC_LEFT;
    if (is_held(SC_RIGHT) || (last_joy & JOY_RIGHT)) c |= LC_RIGHT;
    if (is_held(SC_SPACE) || is_held(SC_UP) || (last_joy & (JOY_FIRE | JOY_UP))) c |= LC_BURN;
    return c;
}

/* ---- the scene --------------------------------------------------------------------------- */

static uint32_t star_seed;
static unsigned star(void)
{
    star_seed ^= star_seed << 13; star_seed ^= star_seed >> 17; star_seed ^= star_seed << 5;
    return (unsigned)(star_seed >> 8);
}

static void draw_site(struct gfx_surface *f)
{
    const struct lander_world *w = G.world;
    gfx_frect(f, 0, 0, LANDER_W, LANDER_H, w->sky);
    if (w->stars) {
        star_seed = 0x51A7u + G.site * 7919u;
        for (int i = 0; i < 40; i++) {
            int x = (int)(star() % LANDER_W), y = (int)(star() % 108), c = 5 + (int)(star() % 8);
            gfx_pixel(f, x, y, c);
        }
        /* the Earth */
        int ex = safe_x + safe_w - 60 - (int)(G.site * 37u % 50), ey = safe_y + 66;
        gfx_fcircle(f, ex, ey, 9, HSL(4, 1, 8));
        gfx_fellipse(f, ex - 3, ey - 3, 4, 2, 14);
        gfx_fellipse(f, ex + 3, ey + 3, 4, 1, 14);
    }
    for (int x = 0; x < LANDER_W; x++) gfx_vline(f, x, G.ground[x], LANDER_H - G.ground[x], w->ground);
    for (int x = 0; x < LANDER_W - 1; x++) gfx_line(f, x, G.ground[x], x + 1, G.ground[x + 1], w->rim);
    for (int z = 0; z < LANDER_PADS; z++) {
        const struct lander_pad *p = &G.pad[z];
        int y = G.ground[p->x];
        char label[4] = { 'x', (char)('0' + p->mult), 0, 0 };
        gfx_frect(f, p->x, y, p->w, 2, p->mult == 1 ? HSL(3, 1, 11) : p->mult == 2 ? HSL(1, 1, 11) : HSL(6, 1, 11));
        gfx_text(f, p->x + p->w / 2 - 6, y + 5, label, C_WHITE, GFX_CLEAR);
    }
}

/* ---- the instruments --------------------------------------------------------------------- */

/* What each page has written on it, so that a number is drawn again only when it changes. */
struct readout { int16_t height, across, down, fuel, landers, site, labels; uint32_t score; };
static struct readout wrote[2];

static void forget_readouts(void)
{
    memset(wrote, 0x7F, sizeof wrote);
    wrote[0].labels = wrote[1].labels = 0;
}

static int tenths(int32_t v) { return (int)((v * 10 + (v < 0 ? -ONE / 2 : ONE / 2)) / ONE); }

static void instruments(int page)
{
    struct gfx_surface *s = &pg[page];
    struct readout *r = &wrote[page];
    const struct lander_world *w = G.world;
    int x = safe_x + 4, y = safe_y + 3, right = safe_x + safe_w - 4, sky = w->sky;
    char t[24];

    if (!r->labels) {
        r->labels = 1;
        gfx_text(s, x, y, "HEIGHT", C_LABEL, GFX_CLEAR);
        gfx_text(s, x, y + 10, "ACROSS", C_LABEL, GFX_CLEAR);
        gfx_text(s, x, y + 20, "DOWN", C_LABEL, GFX_CLEAR);
        gfx_text(s, x + 90, y, "FUEL", C_LABEL, GFX_CLEAR);
        gfx_rect(s, x + 118, y, 64, 9, C_LABEL);
        if (w->drag) {
            int v = tenths(G.wind);
            if (v) snprintf(t, sizeof t, "WIND %d.%d%c", abs(v) / 10, abs(v) % 10, v < 0 ? '<' : '>');
            else strcpy(t, "NO WIND");
            gfx_text(s, x + 90, y + 10, t, C_WHITE, GFX_CLEAR);
        }
        if (demo) gfx_text(s, x + 90, y + 20, "FLYING ITSELF", C_LABEL, GFX_CLEAR);
    }
    if (r->height != G.height) {
        r->height = G.height;
        snprintf(t, sizeof t, "%4d", G.height);
        gfx_text(s, x + 42, y, t, C_WHITE, sky);
    }
    int v = tenths(G.vx);
    if (r->across != v) {
        r->across = (int16_t)v;
        snprintf(t, sizeof t, "%2d.%d%c", abs(v) / 10, abs(v) % 10, v < 0 ? '<' : v > 0 ? '>' : ' ');
        gfx_text(s, x + 42, y + 10, t, 0, labs(G.vx) < LANDER_SAFE_ACROSS ? C_GOOD : C_BAD);
    }
    v = tenths(G.vy);
    if (r->down != v) {
        r->down = (int16_t)v;
        snprintf(t, sizeof t, "%c%d.%d ", v < 0 ? '-' : ' ', abs(v) / 10 % 100, abs(v) % 10);
        gfx_text(s, x + 42, y + 20, t + (abs(v) >= 100), 0, G.vy < LANDER_SAFE_DOWN ? C_GOOD : C_BAD);
    }
    v = (int)((long)G.fuel * 62 / LANDER_TANK);
    if (r->fuel != v) {
        r->fuel = (int16_t)v;
        gfx_frect(s, x + 119, y + 1, v, 7, v > 6 ? C_FUEL : C_BAD);
        gfx_frect(s, x + 119 + v, y + 1, 62 - v, 7, sky);
    }
    if (r->site != (int16_t)G.site) {
        r->site = (int16_t)G.site;
        snprintf(t, sizeof t, "  SITE %u", G.site);
        gfx_text(s, right - gfx_text_width(s, t), y, t, C_WHITE, sky);
    }
    if (r->score != G.score) {
        r->score = G.score;
        snprintf(t, sizeof t, "  SCORE %lu", (unsigned long)G.score);
        gfx_text(s, right - gfx_text_width(s, t), y + 10, t, C_WHITE, sky);
    }
    if (r->landers != G.landers) {
        r->landers = G.landers;
        snprintf(t, sizeof t, "LANDERS %u", G.landers);
        gfx_text(s, right - gfx_text_width(s, t), y + 20, t, C_WHITE, sky);
    }
}

/* ---- frames ------------------------------------------------------------------------------ */

static void show(int page)
{
    sys_video_set_page(page);
    sys_wait_vblank();
    shown = page;
}

/* one frame of the flight: the lander and the numbers on the other page, then show it */
static void frame(int flame)
{
    int b = !shown;
    gfx_sprite_erase(&sp, b);
    instruments(b);
    sp.image = &img[flame][G.angle];
    gfx_sprite_draw(&sp, b, &full[b], (int)(G.x >> 16) - SPR / 2 + img_x[flame][G.angle],
                    (int)(G.y >> 16) - SPR / 2 + img_y[flame][G.angle]);
    show(b);
}

/* the scene of the site on both pages, the lander not yet on either */
static void new_scene(void)
{
    int b = !shown;
    gfx_sprite_erase(&sp, 0);
    gfx_sprite_erase(&sp, 1);
    forget_readouts();
    draw_site(&full[b]);
    instruments(b);
    show(b);
    draw_site(&full[!b]);
    instruments(!b);
}

/* ---- messages ---------------------------------------------------------------------------- */

#define BOX_W 228
#define BOX_MAX_H 112
static uint8_t box_mem[BOX_W * BOX_MAX_H];
static struct gfx_surface box_under;
static int box_x, box_y, box_h;         /* box_h 0: none on the screen */

/* A box on the page on show, with a headline in large letters and lines under it. */
static void box(const char *head, const char *lines)
{
    struct gfx_surface *s = &pg[shown];
    int n = 0;
    for (const char *p = lines; p && *p; p++) n += *p == '\n';
    if (lines && *lines) n++;
    box_h = 8 + 20 + (n ? 4 + 10 * n : 0) + 6;
    if (box_h > BOX_MAX_H) box_h = BOX_MAX_H;
    box_x = safe_x + (safe_w - BOX_W) / 2;
    box_y = safe_y + 40;
    gfx_buffer(&box_under, box_mem, BOX_W, box_h, GFX_COLOR);
    gfx_blit(&box_under, 0, 0, s, box_x, box_y, BOX_W, box_h);
    gfx_frect(s, box_x, box_y, BOX_W, box_h, 0);
    gfx_rect(s, box_x, box_y, BOX_W, box_h, C_LABEL);
    gfx_text_scale(s, 2, 2);
    gfx_text(s, box_x + (BOX_W - gfx_text_width(s, head)) / 2, box_y + 7, head, C_WHITE, GFX_CLEAR);
    gfx_text_scale(s, 1, 1);
    if (n) gfx_text(s, n == 1 ? box_x + (BOX_W - gfx_text_width(s, lines)) / 2 : box_x + 10, box_y + 32, lines, C_WHITE, GFX_CLEAR);
}

static void box_away(void)
{
    if (!box_h) return;
    gfx_blit(&pg[shown], box_x, box_y, &box_under, 0, 0, BOX_W, box_h);
    box_h = 0;
}

/* Wait some frames with the sound going. Ends early on Esc, and on Space, Enter or the
 * button if skip is set. */
static void wait_frames(int n, int skip)
{
    uint32_t t = sys_ticks();
    while (n > 0 && !ev_quit) {
        sys_wait_vblank();
        uint32_t now = sys_ticks();
        int went = (int)(now - t);
        t = now;
        if (went < 1) went = 1;
        snd_frame(went > 4 ? 4 : went);
        n -= went;
        input();
        if (demo && ev_any) ev_quit = 1;
        if (skip && ev_go) break;
    }
}

/* ---- a crash ----------------------------------------------------------------------------- */

/* The lander comes apart into ten of the lines it is drawn from. Each has its middle (in
 * half pixels from the lander's), its direction as one of the 24 tilts and half its length. */
static const int8_t part[10][4] = {
    { 0, -14, 0, 3 }, { 9, -11, 3, 2 }, { 12, -4, 6, 2 }, { 9, 2, 9, 2 }, { 0, 4, 0, 3 },
    { -9, 2, 3, 2 }, { -12, -4, 6, 2 }, { -9, -11, 9, 2 }, { -12, 10, 8, 2 }, { 12, 10, 4, 2 },
};
struct piece {
    int32_t x, y, vx, vy;
    uint8_t angle, half, spin, wait, rest;
    int8_t  way;
    int16_t bx, by, bw, bh;             /* the rectangle it was last drawn in; bw 0: not drawn */
};
static struct piece piece[10];

static void crash_show(const char *why)
{
    int other = !shown;
    gfx_sprite_erase(&sp, shown);
    gfx_sprite_erase(&sp, other);
    for (int i = 0; i < 10; i++) {
        struct piece *p = &piece[i];
        int32_t ox, oy;
        lander_turn(G.angle, part[i][0] * (ONE / 2), part[i][1] * (ONE / 2), &ox, &oy);
        p->x = G.x + ox;
        p->y = G.y + oy - 2 * ONE;
        p->angle = (uint8_t)((part[i][2] + G.angle) % LANDER_ANGLES);
        p->half = (uint8_t)part[i][3];
        p->vx = G.vx / 3 + ox + (int32_t)(star() % 5) * ONE - 2 * ONE;
        p->vy = -labs(G.vy) / 4 + oy / 2 - (int32_t)(4 + star() % 6) * ONE;
        p->spin = (uint8_t)(2 + star() % 5);
        p->way = (int8_t)(star() & 1 ? 1 : -1);
        p->wait = p->rest = 0;
        p->bw = 0;
    }
    snd_engine = 0;
    snd_crash = 50;
    box("CRASHED", why);
    struct gfx_surface d = full[shown];
    gfx_clip(&d, 0, box_y + box_h, LANDER_W, LANDER_H - box_y - box_h);     /* the pieces keep out of the box */
    uint32_t t = sys_ticks();
    for (int left = 170, moving = 1; left > 0 && !ev_quit; ) {
        sys_wait_vblank();
        uint32_t now = sys_ticks();
        int went = (int)(now - t);
        t = now;
        if (went < 1) went = 1;
        if (went > 4) went = 4;
        left -= went;
        snd_frame(went);
        input();
        if (demo && ev_any) ev_quit = 1;
        if (ev_go && left < 110) break;
        if (!moving) continue;
        moving = 0;
        for (int i = 0; i < 10; i++) {
            struct piece *p = &piece[i];
            if (p->bw) gfx_blit(&d, p->bx, p->by, &full[other], p->bx, p->by, p->bw, p->bh);
        }
        for (int i = 0; i < 10; i++) {
            struct piece *p = &piece[i];
            for (int k = 0; k < went && !p->rest; k++) {
                p->vy += G.world->gravity / 60;
                p->x += p->vx / 60;
                p->y += p->vy / 60;
                if (++p->wait >= p->spin) { p->wait = 0; p->angle = (uint8_t)((p->angle + LANDER_ANGLES + p->way) % LANDER_ANGLES); }
                int col = (int)(p->x >> 16);
                if (col < 0 || col >= LANDER_W) { p->rest = 2; break; }       /* gone off the side */
                if ((p->y >> 16) >= G.ground[col] - 1) { p->y = (int32_t)(G.ground[col] - 1) * ONE; p->angle = 0; p->rest = 1; }
            }
            if (p->rest == 2) { p->bw = 0; continue; }
            if (!p->rest) moving = 1;
            int32_t ox, oy;
            lander_turn(p->angle, p->half * ONE, 0, &ox, &oy);
            int x0 = (int)((p->x - ox) >> 16), y0 = (int)((p->y - oy) >> 16);
            int x1 = (int)((p->x + ox) >> 16), y1 = (int)((p->y + oy) >> 16);
            gfx_line(&d, x0, y0, x1, y1, C_HULL);
            p->bx = (int16_t)(x0 < x1 ? x0 : x1);
            p->by = (int16_t)(y0 < y1 ? y0 : y1);
            p->bw = (int16_t)(abs(x1 - x0) + 1);
            p->bh = (int16_t)(abs(y1 - y0) + 1);
        }
    }
    for (int i = 0; i < 10; i++) {
        struct piece *p = &piece[i];
        if (p->bw) gfx_blit(&d, p->bx, p->by, &full[other], p->bx, p->by, p->bw, p->bh);
    }
    box_away();
}

/* ---- the best scores --------------------------------------------------------------------- */

/* LANDER.DAT, in the directory the program was started from by name (C:LANDER.DAT for
 * C:LANDER.ELF), holds five names and scores for each world: "GJL1", then 15 entries of
 * three letters and a score of four bytes, high byte first. */
#define BEST 5
struct best { char name[4]; uint32_t score; };
static struct best best[LANDER_WORLDS][BEST];
static char best_path[80] = "LANDER.DAT";

static void best_where(const char *self)
{
    const char *end = NULL;
    if (!self) return;
    for (const char *p = self; *p; p++) if (*p == ':' || *p == '/' || *p == '\\') end = p + 1;
    if (!end || (size_t)(end - self) + 11 > sizeof best_path) return;
    memcpy(best_path, self, (size_t)(end - self));
    strcpy(best_path + (end - self), "LANDER.DAT");
}

static void best_load(void)
{
    uint8_t raw[4 + LANDER_WORLDS * BEST * 7];
    for (int w = 0; w < LANDER_WORLDS; w++)
        for (int i = 0; i < BEST; i++) { strcpy(best[w][i].name, "---"); best[w][i].score = 0; }
    int fd = sys_open(O_RDONLY, best_path);
    if (fd < 0) return;
    int n = sys_read(fd, sizeof raw, raw);
    sys_close(fd);
    if (n != (int)sizeof raw || memcmp(raw, "GJL1", 4)) return;
    const uint8_t *p = raw + 4;
    for (int w = 0; w < LANDER_WORLDS; w++)
        for (int i = 0; i < BEST; i++, p += 7) {
            for (int k = 0; k < 3; k++) best[w][i].name[k] = p[k] >= ' ' && p[k] < 127 ? (char)p[k] : '-';
            best[w][i].score = (uint32_t)p[3] << 24 | (uint32_t)p[4] << 16 | (uint32_t)p[5] << 8 | p[6];
        }
}

static void best_save(void)
{
    uint8_t raw[4 + LANDER_WORLDS * BEST * 7], *p = raw + 4;
    memcpy(raw, "GJL1", 4);
    for (int w = 0; w < LANDER_WORLDS; w++)
        for (int i = 0; i < BEST; i++, p += 7) {
            memcpy(p, best[w][i].name, 3);
            p[3] = (uint8_t)(best[w][i].score >> 24); p[4] = (uint8_t)(best[w][i].score >> 16);
            p[5] = (uint8_t)(best[w][i].score >> 8);  p[6] = (uint8_t)best[w][i].score;
        }
    int fd = sys_open(O_WRONLY | O_CREAT | O_TRUNC, best_path);
    if (fd < 0) return;                 /* a card that cannot be written: the scores last until the program ends */
    sys_write(fd, sizeof raw, raw);
    sys_close(fd);
}

/* The end of a game: the score, a name for it if it is one of the best five, and the
 * table. 1 to play again. */
static int game_over(void)
{
    struct best *b = best[G.world - lander_worlds];
    char text[200], name[4] = "";
    int place = BEST;
    snd_stop();
    instruments(shown);                 /* no lander is left */
    while (place > 0 && G.score > b[place - 1].score) place--;
    if (place < BEST && G.score) {
        while (sys_pollchar() >= 0) ;
        for (int n = 0;;) {
            snprintf(text, sizeof text, "%lu points: one of the best five.\nYour initials: %s_", (unsigned long)G.score, name);
            box("GAME OVER", text);
            int c;
            do { sys_wait_vblank(); while (sys_key_event() >= 0) ; c = sys_pollchar(); } while (c < 0);
            box_away();
            if (c == '\r' || c == '\n') break;
            if (c == 0x1B) { name[0] = 0; break; }
            if ((c == '\b' || c == 0x7F) && n) name[--n] = 0;
            else if (c > ' ' && c < 127 && n < 3) { name[n++] = (char)(c >= 'a' && c <= 'z' ? c - 32 : c); name[n] = 0; }
        }
        for (int i = BEST - 1; i > place; i--) b[i] = b[i - 1];
        memset(b[place].name, '-', 3);
        memcpy(b[place].name, name, strlen(name));
        b[place].name[3] = 0;
        b[place].score = G.score;
        best_save();
    }
    int n = snprintf(text, sizeof text, "%lu points, %u landing%s on %s\n", (unsigned long)G.score, G.landings,
                     G.landings == 1 ? "" : "s", G.world->name);
    for (int i = 0; i < BEST; i++)
        n += snprintf(text + n, sizeof text - (size_t)n, "   %d  %s  %6lu%s\n", i + 1, b[i].name, (unsigned long)b[i].score,
                      i == place ? "  <" : "");
    snprintf(text + n, sizeof text - (size_t)n, "Space: again   Esc: leave");
    box("GAME OVER", text);
    memset(held, 0, sizeof held);
    ev_quit = 0;
    do { sys_wait_vblank(); input(); } while (!ev_quit && !ev_go);
    box_away();
    return !ev_quit;
}

/* ---- the game ---------------------------------------------------------------------------- */

static const char *const why[] = { "", "", "Too fast", "Tilted", "Missed the pad" };

static void summary(void)
{
    printf("lander: %s, %u landing%s, %u crash%s, %lu points\n", G.world->name, G.landings, G.landings == 1 ? "" : "s",
           G.crashes, G.crashes == 1 ? "" : "es", (unsigned long)G.score);
}

/* fly until the lander is down; the state it came down in, or LS_FLYING if Esc ended it */
static int fly(void)
{
    uint32_t t = sys_ticks();
    unsigned count = 0;
    for (;;) {
        input();
        if (demo && ev_any) ev_quit = 1;
        if (ev_quit) return LS_FLYING;
        if (ev_pause && !demo) {
            snd_engine = 0;
            snd_stop();
            box("PAUSED", "P: go on   Esc: leave");
            do { sys_wait_vblank(); input(); } while (!ev_pause && !ev_quit);
            box_away();
            if (ev_quit) return LS_FLYING;
            t = sys_ticks();
        }
        if (ev_again && !demo) lander_start(&G);
        uint32_t now = sys_ticks();
        int went = (int)(now - t);
        t = now;
        if (went < 1) went = 1;
        if (went > 4) went = 4;
        int c = controls();
        for (int i = 0; i < went && G.state == LS_FLYING; i++) {
            lander_step(&G, demo ? lander_auto(&G) : c);
            if (G.fuel < LANDER_TANK / 10 && G.fuel > 0 && ++count % 60 == 0) snd_beep = 5;
        }
        snd_engine = G.burning;
        snd_frame(went);
        frame(G.burning ? 1 + (int)(now >> 1 & 1) : 0);
        if (G.state != LS_FLYING) return G.state;
    }
}

int main(int argc, char **argv)
{
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (!strcmp(a, "-m")) world = &lander_worlds[LANDER_MARS];
        else if (!strcmp(a, "-t")) world = &lander_worlds[LANDER_TITAN];
        else if (!strcmp(a, "-a")) demo = 1;
        else if (!strcmp(a, "-q")) quiet = 1;
        else if (a[0] >= '1' && a[0] <= '9' && strlen(a) <= 4 && strspn(a, "0123456789") == strlen(a)) first_site = atoi(a);
        else { printf("usage: lander [-m | -t] [-a] [-q] [SITE]\n  -m Mars  -t Titan  -a it flies itself  -q no sound\n"); return 1; }
    }
    if (gfx_mode(VIDEO_MODE_320) < 0) { printf("lander: cannot set the video mode\n"); return 1; }
    struct video_info vi;
    sys_video_info(&vi);
    shown = (int)vi.current_page;
    for (int i = 0; i < 2; i++) {
        gfx_screen(&pg[i], i);
        full[i] = pg[i];
        gfx_unclip(&full[i]);
    }
    safe_x = pg[0].cx0;
    safe_y = pg[0].cy0;
    safe_w = pg[0].cx1 - pg[0].cx0;
    make_pictures();
    if (gfx_sprite_init(&sp, &img_whole, KEY) != 0) { printf("lander: not enough memory\n"); return 1; }
    best_where(argc > 0 ? argv[0] : NULL);
    best_load();
    while (sys_key_event() >= 0) ;      /* keys from before the program started */

    for (int again = 1; again; ) {
        lander_new_game(&G, world, first_site);
        new_scene();
        again = 0;
        for (;;) {
            int how = fly();
            if (how == LS_FLYING) break;                /* Esc */
            if (how == LS_LANDED) {
                char text[60];
                snprintf(text, sizeof text, "%lu points, and %d%% of a tank of fuel", (unsigned long)G.gained, 5 * G.mult);
                snd_engine = 0;
                snd_thump = 10;
                box("LANDED", text);
                wait_frames(150, 1);
                box_away();
            } else crash_show(why[how]);
            if (ev_quit) break;
            if (demo) G.fuel = LANDER_TANK;             /* the demonstration never runs dry */
            int site = G.site;
            if (!lander_after(&G)) {
                if (demo) { lander_new_game(&G, world, first_site); new_scene(); continue; }
                again = game_over();
                break;
            }
            if (G.site != site) new_scene();
        }
    }
    snd_engine = snd_beep = snd_thump = snd_crash = 0;
    snd_stop();
    gfx_sprite_free(&sp);
    gfx_done();
    sys_con_clear();
    while (sys_key_event() >= 0) ;
    while (sys_pollchar() >= 0) ;
    summary();
    return 0;
}
