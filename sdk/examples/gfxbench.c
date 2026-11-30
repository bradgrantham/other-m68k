/* gfxbench: how long the graphics library's calls take (gfx.h). Each is repeated for a
 * second on page 1, out of sight, and the time one call takes is printed in thousandths
 * of a frame (a frame is 1/60 second, about 239,000 clocks of the processor). Not on C: or the card; the figures it gave in the emulator
 * are in docs/programmers-guide.md ("How fast it is").
 *
 *   gfxbench          the 320-wide color mode
 *   gfxbench 640      the 640-wide mode */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "syscalls.h"
#include "hw.h"
#include "gfx.h"

static struct gfx_surface pg, other, img;
static struct gfx_sprite sp;
static struct gfx_point poly[6] = { { 40, 30 }, { 150, 20 }, { 200, 90 }, { 140, 110 }, { 90, 70 }, { 30, 120 } };
static int wide, k;                     /* k: how many pixels across make the same distance as one at 320 */

/* positions across are doubled at 640, so each test covers the same part of the screen;
 * worked out once (X()), since a multiplication here would be timed with the call */
static int x8, x10, x16, x20, x30, x32, x50, x60, x100, x101, x120, x158, x160;
static void t_clear(void)   { gfx_clear(&pg, 3); }
static void t_copy(void)    { gfx_blit(&pg, 0, 0, &other, 0, 0, pg.w, pg.h); }
static void t_frect(void)   { gfx_frect(&pg, x50, 50, x32, 32, 5); }
static void t_pixel(void)   { for (int i = 0; i < 100; i++) gfx_pixel(&pg, i, 100, 7); }
static void t_hline(void)   { gfx_hline(&pg, 10, 60, x100, 9); }
static void t_vline(void)   { gfx_vline(&pg, 10, 60, 100, 9); }
static void t_line(void)    { gfx_line(&pg, 20, 20, x120, 90, 9); }
static void t_line2(void)   { gfx_pen(&pg, 2, 1); gfx_line(&pg, 20, 20, x120, 90, 9); gfx_pen(&pg, 1, 1); }
static void t_circle(void)  { gfx_circle(&pg, x160, 120, 20, 9); }
static void t_fcircle(void) { gfx_fcircle(&pg, x160, 120, 20, 9); }
static void t_fcircle2(void){ gfx_fcircle(&pg, x160, 120, 100, 9); }
static void t_ftri(void)    { gfx_ftri(&pg, x30, 40, x158, 60, x60, 160, 11); }      /* a tenth of the page */
static void t_fpoly(void)   { gfx_fpoly(&pg, poly, 6, 12); }
static void t_text(void)    { gfx_text(&pg, 8, 8, "Twenty letters here.", 15, 0); }
static void t_text2(void)   { gfx_text(&pg, 8, 8, "Twenty letters here.", 15, GFX_CLEAR); }
static void t_text3(void)   { gfx_text_scale(&pg, 2, 2); gfx_text(&pg, 8, 8, "Twenty letters here.", 15, GFX_CLEAR); gfx_text_scale(&pg, 1, 1); }
static void t_blit(void)    { gfx_blit(&pg, x100, 100, &img, 0, 0, x16, 16); }
static void t_key(void)     { gfx_blit_key(&pg, x100, 100, &img, 0, 0, x16, 16, 0); }
static void t_keyodd(void)  { gfx_blit_key(&pg, x101, 100, &img, 0, 0, x16, 16, 0); }
static void t_sprite(void)  { gfx_sprite_draw(&sp, 1, &pg, x100, 100); gfx_sprite_erase(&sp, 1); }
static void t_flood(void)   { static int c = 1; gfx_flood(&pg, 5, 5, c ^= 3); }

static void t_nothing(void) { }

/* Calls in a second, less what the loop itself costs (measured first, with a call that
 * does nothing), as millionths of a frame a call. */
static uint32_t loop_cost;                      /* millionths of a frame */

static void run(const char *name, void (*fn)(void))
{
    uint32_t t0 = sys_ticks(), n = 0;
    while (sys_ticks() == t0) ;                 /* start on a frame */
    t0 = sys_ticks();
    do { fn(); n++; } while (sys_ticks() - t0 < 60);
    uint32_t frames = sys_ticks() - t0;         /* 60, or more if one call is longer than that */
    uint32_t each = (uint32_t)((uint64_t)frames * 1000000 / n);
    if (!name) { loop_cost = each; return; }
    each = each > loop_cost ? each - loop_cost : 0;
    printf("%-27s%7lu.%03lu\n", name, (unsigned long)(each / 1000), (unsigned long)(each % 1000));
}

int main(int argc, char **argv)
{
    wide = argc > 1 && !strcmp(argv[1], "640");
    k = wide ? 2 : 1;
    if (wide) gfx_mode(VIDEO_MODE_640);
    gfx_screen(&pg, 1);
    gfx_screen(&other, 0);
    gfx_unclip(&pg);
    static uint8_t imem[32 * 16];
#define X(n) x##n = n * k
    X(8); X(10); X(16); X(20); X(30); X(32); X(50); X(60); X(100); X(120); X(158); X(160);
    x101 = x100 + 1;
    gfx_buffer(&img, imem, x16, 16, pg.format);
    gfx_clear(&img, 0);
    gfx_fcircle(&img, x8, 8, 7, 9);          /* a ball: about three quarters of the square */
    gfx_sprite_init(&sp, &img, 0);
    if (wide) for (int i = 0; i < 6; i++) poly[i].x *= 2;
    printf("gfxbench, %d wide: thousandths of a frame\n", pg.w);
    run(NULL, t_nothing);
    run("clear the page", t_clear);
    run("copy a page", t_copy);
    run("frect 32 x 32", t_frect);
    run("100 x pixel", t_pixel);
    run("hline 100", t_hline);
    run("vline 100", t_vline);
    run("line 100 long", t_line);
    run("  with a 2 x 1 pen", t_line2);
    run("circle r 20", t_circle);
    run("fcircle r 20", t_fcircle);
    run("fcircle r 100", t_fcircle2);
    run("ftri, 1/10 of the page", t_ftri);
    run("fpoly, 6 corners", t_fpoly);
    run("text, 20 letters, solid", t_text);
    run("  over the picture", t_text2);
    run("  twice the size", t_text3);
    run("blit 16 x 16", t_blit);
    run("  with a key", t_key);
    if (wide) run("  with a key, odd x", t_keyodd);
    run("sprite 16 x 16, draw+erase", t_sprite);
    gfx_clear(&pg, 0);
    run("flood the empty page", t_flood);
    return 0;
}
