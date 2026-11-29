/* Video timing (CPLD1 counters), framebuffer rendering and the SDL window.
 *
 * Each scanline slice starts at the HSYNC leading edge, where CPLD1's V
 * counter advances.  Within the slice (CPU clocks from its start):
 *   [0, h_sync)                          HSYNC high
 *   [h_sync, h_sync + h_back)            back porch
 *   [.., + h_active)                     active video (DE high on lines < v_active)
 *   [.., + h_front) = line_clocks        front porch
 * Lines 0..v_active-1 are active, then v_bottom blank lines, v_sync lines of
 * VSYNC (the VBLANK flag sets at the first), then v_top blank lines.
 */
#include <stdio.h>
#include <string.h>
#include <SDL.h>

#include "hw.h"
#include "emu_map.h"
#include "palette.h"
#include "emu.h"
#include "bus.h"
#include "io.h"
#include "video.h"

static const struct video_timing ntsc = {
    "NTSC", VIDEO_NTSC_LINE_CLOCKS,
    VIDEO_NTSC_H_ACTIVE, VIDEO_NTSC_H_FRONT, VIDEO_NTSC_H_SYNC, VIDEO_NTSC_H_BACK,
    VIDEO_NTSC_LINES,
    VIDEO_NTSC_V_ACTIVE, VIDEO_NTSC_V_BOTTOM, VIDEO_NTSC_V_SYNC, VIDEO_NTSC_V_TOP,
    (double)CPU_CLOCK_HZ / (double)VIDEO_NTSC_FRAME_CLOCKS,
};

/* The picture handed to SDL is always as wide as the 640-wide mode (a 320 pixel is two
 * columns of it) and is shown at twice its height, so both modes fill the same 4:3 window. */
#define OUT_WIDTH    VIDEO_HIRES_WIDTH
#define OUT_ASPECT_H (2 * VIDEO_HEIGHT)

static const struct video_timing *cur = &ntsc;
static int cur_page;
static int cur_line;
static uint64_t line_start_cycle;

static uint32_t pixels[OUT_WIDTH * VIDEO_HEIGHT];
static uint32_t palette[256];
static uint32_t grey[16];           /* luminance alone: MONO, and the 640-wide mode */

static SDL_Window *window;
static SDL_Renderer *renderer;
static SDL_Texture *texture;
static int have_window;
static uint16_t title_leds = 0xFFFF;
static const struct video_timing *title_std;

/* A byte is hue (3 bits), saturation (1), luminance (4), and the board sends it to the
 * television as composite video with no encoder chip (spec "video"; hdl/cpld2_io.v).
 * What it looks like is video_rgb in generated/palette.h, which tools/gen.py makes from
 * the resistors of spec video.dac.  It is a MODEL of what an ideal NTSC receiver would
 * show, not a measurement: no such board exists yet.  The model and what a real set will
 * do differently are set out in gen.py ("palette"); nothing here computes a colour. */
static void build_palette(void)
{
    for (int i = 0; i < 256; i++)
        palette[i] = 0xFF000000u | ((uint32_t)video_rgb[i][0] << 16) | ((uint32_t)video_rgb[i][1] << 8) | video_rgb[i][2];
    for (int i = 0; i < 16; i++)
        grey[i] = palette[HSL(0, 0, i)];
}

int video_init(int scale, int headless)
{
    build_palette();
    if (headless)
        return 0;
    if (SDL_InitSubSystem(SDL_INIT_VIDEO) != 0) {
        fprintf(stderr, "m68k-emu: SDL video init failed: %s\n", SDL_GetError());
        return -1;
    }
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    window = SDL_CreateWindow("m68k-emu", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
                              VIDEO_WIDTH * scale, VIDEO_HEIGHT * scale, SDL_WINDOW_RESIZABLE);
    if (!window) {
        fprintf(stderr, "m68k-emu: SDL_CreateWindow: %s\n", SDL_GetError());
        return -1;
    }
    renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED);
    if (!renderer)
        renderer = SDL_CreateRenderer(window, -1, 0);
    if (!renderer) {
        fprintf(stderr, "m68k-emu: SDL_CreateRenderer: %s\n", SDL_GetError());
        return -1;
    }
    SDL_RenderSetLogicalSize(renderer, OUT_WIDTH, OUT_ASPECT_H);
    SDL_RenderSetIntegerScale(renderer, SDL_FALSE);
    texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING,
                                OUT_WIDTH, VIDEO_HEIGHT);
    if (!texture) {
        fprintf(stderr, "m68k-emu: SDL_CreateTexture: %s\n", SDL_GetError());
        return -1;
    }
    have_window = 1;
    return 0;
}

void video_shutdown(void)
{
    if (texture) SDL_DestroyTexture(texture);
    if (renderer) SDL_DestroyRenderer(renderer);
    if (window) SDL_DestroyWindow(window);
    texture = NULL;
    renderer = NULL;
    window = NULL;
    have_window = 0;
}

void video_reset(void)
{
    cur = &ntsc;
    cur_page = 0;
    cur_line = 0;
}

const struct video_timing *video_timing(void)
{
    return cur;
}

int video_page(void)
{
    return cur_page;
}

void video_line_start(int v, uint64_t cycle)
{
    if (v == 0) {
        /* VA reload happens at the start of the frame. */
        cur_page = io_pending_page();
    }
    cur_line = v;
    line_start_cycle = cycle;
    io_audio_line_start(cycle);
    uint16_t f = INTSTAT_HSYNC;
    if (v == cur->v_active + cur->v_bottom)
        f |= INTSTAT_VBLANK;        /* leading edge of VSYNC */
    io_set_flag(f);
}

uint16_t video_live_pins(void)
{
    uint64_t now = emu_cycles();
    int pos = (int)(now - line_start_cycle);
    if (pos < 0) pos = 0;
    if (pos >= cur->line_clocks) pos = cur->line_clocks - 1;
    uint16_t v = 0;
    if (pos < cur->h_sync)
        v |= INTSTAT_HSYNCPIN;
    int act0 = cur->h_sync + cur->h_back;
    if (cur_line < cur->v_active && pos >= act0 && pos < act0 + cur->h_active)
        v |= INTSTAT_DEPIN;
    int vs0 = cur->v_active + cur->v_bottom;
    if (cur_line >= vs0 && cur_line < vs0 + cur->v_sync)
        v |= INTSTAT_VSYNCPIN;
    return v;
}

void video_render(void)
{
    uint32_t base = cur_page ? FB_PAGE1_ADDR : FB_PAGE0_ADDR;
    const uint8_t *src = &bus_ram[base - RAM_BASE];
    uint32_t *dst = pixels;
    /* The mode bits are read once a frame, here: a program that changes them part of the
     * way down the screen gets the last setting for the whole picture.  The 640-wide mode
     * is shown in greys whatever MONO says; on a colour set with the burst on, its
     * patterns would come out as false colour, which this does not model. */
    uint16_t g = io_gpio();
    if (g & GPIO_HIRES) {
        for (int i = 0; i < VIDEO_WIDTH * VIDEO_HEIGHT; i++) {
            dst[2 * i]     = grey[src[i] >> 4];
            dst[2 * i + 1] = grey[src[i] & 15];
        }
    } else if (g & GPIO_MONO) {
        for (int i = 0; i < VIDEO_WIDTH * VIDEO_HEIGHT; i++)
            dst[2 * i] = dst[2 * i + 1] = grey[src[i] & 15];
    } else {
        for (int i = 0; i < VIDEO_WIDTH * VIDEO_HEIGHT; i++)
            dst[2 * i] = dst[2 * i + 1] = palette[src[i]];
    }
}

const uint32_t *video_pixels(void)
{
    return pixels;
}

int video_out_width(void)
{
    return OUT_WIDTH;
}

/* Write the last rendered frame as a binary PPM, as wide as video_out_width(). */
int video_screenshot(const char *path)
{
    FILE *f = fopen(path, "wb");
    if (!f)
        return -1;
    fprintf(f, "P6\n%d %d\n255\n", OUT_WIDTH, VIDEO_HEIGHT);
    for (int i = 0; i < OUT_WIDTH * VIDEO_HEIGHT; i++) {
        unsigned char rgb[3] = { (unsigned char)(pixels[i] >> 16), (unsigned char)(pixels[i] >> 8), (unsigned char)pixels[i] };
        fwrite(rgb, 1, 3, f);
    }
    return fclose(f);
}

/* Decode the BIOS's text console from framebuffer page 0 by matching cells against the
 * BIOS fonts: 6x10 cells of a byte a pixel (fw/font6x10.h), or with GPIO.HIRES 8x10 cells
 * of four bits a pixel (fw/font8x10.h); the leftmost pixel of a row is the font byte's top
 * bit in use. The cell's majority colour is taken as its background; an exact match of the
 * set pixels (or of their inverse, the cursor cell) names the character, a uniform cell is
 * a space and anything else is '?'. The console is no longer mirrored to serial after the
 * POST, so this is how headless runs read what a program printed.
 *
 * The console's cells start wherever the margins put them (the monitor's `margin`,
 * sys_set_video_safe), and the emulator cannot ask the BIOS where. So every place a grid
 * of cells can begin is tried (the first cell's left edge is on an even byte of the page)
 * and the one on which the most cells are characters is taken; with nothing on the screen,
 * or the whole page in use, that is the page's corner. The dump is every cell of the page
 * on that grid, so a margin of whole cells shows as blank lines above and spaces to the
 * left. */
#include "../fw/font6x10.h"
#include "../fw/font8x10.h"
#define CELL_H FONT6X10_H
#define MAX_CELL_W FONT8X10_W

static int text_hires;

static unsigned text_pixel(const uint8_t *fb, int x, int y)
{
    const uint8_t *line = fb + y * VIDEO_BYTES_PER_LINE;
    if (!text_hires) return line[x];
    return (x & 1) ? (line[x >> 1] & 15u) : (line[x >> 1] >> 4);
}

static char text_cell(const uint8_t *fb, int x0, int y0)
{
    int w = text_hires ? FONT8X10_W : FONT6X10_W;
    int count[256] = { 0 };
    for (int r = 0; r < CELL_H; r++)
        for (int x = 0; x < w; x++) count[text_pixel(fb, x0 + x, y0 + r)]++;
    int bg = 0;
    for (int c = 1; c < 256; c++) if (count[c] > count[bg]) bg = c;
    uint8_t rows[CELL_H];
    int uniform = 1;
    for (int r = 0; r < CELL_H; r++) {
        unsigned v = 0;
        for (int x = 0; x < w; x++)
            if (text_pixel(fb, x0 + x, y0 + r) != (unsigned)bg) v |= 1u << (w - 1 - x);
        rows[r] = (uint8_t)v;
        if (v) uniform = 0;
    }
    if (uniform) return ' ';
    for (int c = 0x20; c < 0x7F; c++) {
        const unsigned char *g = text_hires ? font8x10[c] : font6x10[c];
        int same = 1, inv = 1;
        for (int r = 0; r < CELL_H; r++) {
            if (rows[r] != g[r]) same = 0;
            if (rows[r] != (g[r] ^ ((1u << w) - 1))) inv = 0;
        }
        if (same || inv) return (char)c;
    }
    return '?';
}

void video_text_dump(FILE *out)
{
    const uint8_t *fb = &bus_ram[FB_PAGE0_ADDR - RAM_BASE];
    text_hires = (io_gpio() & GPIO_HIRES) != 0;
    int w = text_hires ? FONT8X10_W : FONT6X10_W, width = text_hires ? VIDEO_HIRES_WIDTH : VIDEO_WIDTH;
    int step = text_hires ? 4 : 2;                  /* pixels in two bytes of the page */
    int best = 0, ox = 0, oy = 0;
    for (int y0 = 0; y0 < CELL_H; y0++)
        for (int x0 = 0; x0 < w; x0 += step) {
            int n = 0;
            for (int cy = 0; cy < (VIDEO_HEIGHT - y0) / CELL_H; cy++)
                for (int cx = 0; cx < (width - x0) / w; cx++) {
                    char ch = text_cell(fb, x0 + cx * w, y0 + cy * CELL_H);
                    if (ch != ' ' && ch != '?') n++;
                }
            if (n > best) { best = n; ox = x0; oy = y0; }
        }
    for (int cy = 0; cy < (VIDEO_HEIGHT - oy) / CELL_H; cy++) {
        char line[VIDEO_HIRES_WIDTH / FONT8X10_W + 1];
        int len = 0;
        for (int cx = 0; cx < (width - ox) / w; cx++)
            line[len++] = text_cell(fb, ox + cx * w, oy + cy * CELL_H);
        while (len > 0 && line[len - 1] == ' ') len--;
        line[len] = 0;
        fprintf(out, "%s\n", line);
    }
}

static void update_title(void)
{
    uint16_t g = io_gpio() & (GPIO_LED0 | GPIO_LED1);
    if (g == title_leds && cur == title_std)
        return;
    title_leds = g;
    title_std = cur;
    char title[128];
    snprintf(title, sizeof title, "m68k-emu  %s  LED0:%s LED1:%s%s", cur->name,
             (g & GPIO_LED0) ? "ON " : "off", (g & GPIO_LED1) ? "ON " : "off",
             opts.fast ? "  [fast]" : "");
    SDL_SetWindowTitle(window, title);
}

int video_present(void)
{
    if (!have_window)
        return -1;
    SDL_UpdateTexture(texture, NULL, pixels, OUT_WIDTH * sizeof(uint32_t));
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);
    SDL_RenderCopy(renderer, texture, NULL, NULL);
    SDL_RenderPresent(renderer);
    update_title();
    return 0;
}
