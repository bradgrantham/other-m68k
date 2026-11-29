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
 * What follows is a MODEL of what an ideal NTSC receiver would make of it, not a
 * measurement: no such board exists yet.
 *   luminance  the 16 codes as the four luminance resistors of spec video.dac weigh them
 *              (emu_video_luma: nearly even steps, black at the blanking level);
 *   chroma     a square wave whose size is CHROMA_OVER_BURST times the burst's, which is
 *              a ratio of the three chroma resistors.  The receiver scales everything so
 *              that the burst is 20 IRE of amplitude (40 peak to peak), and the burst is
 *              a square wave too, so the ratio is what counts: with the proposed values
 *              (1.49) the colour is 30 IRE of amplitude, 0.30 of white;
 *   hue        code n leads the burst by n eighths of a cycle, and the burst sits at 180
 *              degrees on the (B-Y, R-Y) plane, so the angle is 180 + 45 n degrees.
 * A real set will differ: the square wave has harmonics, a pixel is only half a
 * subcarrier cycle long (a single coloured pixel cannot show its hue; the model gives
 * every pixel its full colour), and R, G and B clip where a dark or bright colour asks
 * for more than the tube can give (modelled, by clamping). */
#define CHROMA_OVER_BURST EMU_VIDEO_CHROMA_OVER_BURST   /* from the resistors in spec video.dac */
#define BURST_AMPLITUDE   0.20      /* of white */
#include <math.h>

static uint32_t pack_rgb(double r, double g, double b)
{
    double c[3] = { r, g, b };
    unsigned v[3];
    for (int i = 0; i < 3; i++) {
        double x = c[i] < 0 ? 0 : c[i] > 1 ? 1 : c[i];
        v[i] = (unsigned)(x * 255.0 + 0.5);
    }
    return 0xFF000000u | (v[0] << 16) | (v[1] << 8) | v[2];
}

static void build_palette(void)
{
    const double pi = 3.14159265358979323846;
    for (int i = 0; i < 16; i++)
        grey[i] = pack_rgb(emu_video_luma[i], emu_video_luma[i], emu_video_luma[i]);
    for (int i = 0; i < 256; i++) {
        int hue = (i >> 5) & 7, sat = (i >> 4) & 1, lum = i & 15;
        double y = emu_video_luma[lum];                 /* the luminance resistors are not exact powers of two */
        double c = sat ? CHROMA_OVER_BURST * BURST_AMPLITUDE : 0.0;
        double th = (180.0 + 45.0 * hue) * pi / 180.0;
        double u = c * cos(th), v = c * sin(th);        /* B-Y and R-Y, scaled as broadcast */
        palette[i] = pack_rgb(y + 1.140 * v, y - 0.395 * u - 0.581 * v, y + 2.032 * u);
    }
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

/* Decode the BIOS's 53x24 text console from framebuffer page 0 by matching 6x10 cells
 * against the BIOS font (fw/font6x10.h, bit 5 of a row = leftmost pixel). The
 * cell's majority colour is taken as its background; an exact match of the set pixels
 * (or of their inverse, the cursor cell) names the character, a uniform cell is a
 * space and anything else is '?'. The console is no longer mirrored to serial after
 * the POST, so this is how headless runs read what a program printed. */
#include "../fw/font6x10.h"
#define CELL_W FONT6X10_W
#define CELL_H FONT6X10_H

void video_text_dump(FILE *out)
{
    const uint8_t *fb = &bus_ram[FB_PAGE0_ADDR - RAM_BASE];
    for (int cy = 0; cy < VIDEO_HEIGHT / CELL_H; cy++) {
        char line[VIDEO_WIDTH / CELL_W + 1];
        int len = 0;
        for (int cx = 0; cx < VIDEO_WIDTH / CELL_W; cx++) {
            const uint8_t *cell = fb + cy * CELL_H * VIDEO_BYTES_PER_LINE + cx * CELL_W;
            int count[256] = { 0 };
            for (int r = 0; r < CELL_H; r++)
                for (int x = 0; x < CELL_W; x++) count[cell[r * VIDEO_BYTES_PER_LINE + x]]++;
            int bg = 0;
            for (int c = 1; c < 256; c++) if (count[c] > count[bg]) bg = c;
            uint8_t rows[CELL_H];
            int uniform = 1;
            for (int r = 0; r < CELL_H; r++) {
                unsigned v = 0;
                for (int x = 0; x < CELL_W; x++)
                    if (cell[r * VIDEO_BYTES_PER_LINE + x] != bg) v |= 1u << (CELL_W - 1 - x);
                rows[r] = (uint8_t)v;
                if (v) uniform = 0;
            }
            char ch = '?';
            if (uniform) ch = ' ';
            else {
                for (int c = 0x20; c < 0x7F && ch == '?'; c++) {
                    int same = 1, inv = 1;
                    for (int r = 0; r < CELL_H; r++) {
                        if (rows[r] != font6x10[c][r]) same = 0;
                        if (rows[r] != (font6x10[c][r] ^ ((1u << CELL_W) - 1))) inv = 0;
                    }
                    if (same || inv) ch = (char)c;
                }
            }
            line[len++] = ch;
        }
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
