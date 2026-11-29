/* plasma: double-buffered color effect in blocks of 4 pixels by 3 lines, 80 x 80 of them.
 * Draws into the page that is not displayed, flips with sys_video_set_page, waits for
 * VBLANK. Any key exits.
 * The colors are made in the screen's own terms, hue and luminance (HSL() in hw.h): see
 * make_colours. A block is four pixels wide, two cycles of the color subcarrier, so its
 * hue shows properly on a television.
 * The sine terms are tabulated per frame (see below). Measured at -O2 on the emulator's
 * cycle count at the board's 14.3 MHz: 5 VBLANKs a frame (12 frames a second) with blocks
 * 3 lines high; 4 VBLANKs with 4 lines (60 rows of blocks) and 6 with 2 lines (120 rows).
 * Three was chosen on 2026-11-28: the faster clock of revision 2 spent on a third more
 * blocks. (Revision C3 at 12 MHz did 4-line blocks in 5 VBLANKs.) */
#include <stdio.h>
#include <stdint.h>
#include "syscalls.h"
#include "hw.h"

#ifndef BLOCK_H
#define BLOCK_H 3                        /* lines in a block: 80 x 80 blocks on the screen */
#endif
#define BLOCK_W 4                        /* pixels across a block: one long word of the page */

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

/* Per-frame tables: each sine term depends on x, x+y or x-y alone, so it is computed once per
 * column (or diagonal) instead of once per block, and the palette is kept as the 4-byte word
 * a block row needs. The tables hold the sine values times 4 so the sum, masked, is the byte
 * offset into that word table. The inner loop is then three reads, adds, one lookup and four
 * stores; the stride is a constant so the stores are displacement-addressed. */
#define MAX_COLS 128
#define MAX_ROWS 128
#define STRIDE_L 80                      /* longwords per line: 320 bytes */
static int tx[MAX_COLS];                 /* 4 * sn(x*5 + t) */
static int txy[MAX_COLS + MAX_ROWS];     /* 4 * sn((x+y)*3 + t*3), y counted in block widths */
static int txmy[MAX_COLS + MAX_ROWS];    /* 4 * sn((x-y)*2 + t*2), index x - y + span */
static uint32_t pal4[256];

/* The 256 colours the effect steps through, as the four bytes of a block's row. Once round
 * is once round the screen's eight hues, 32 steps to each, with three waves of luminance
 * on the way (3 to 15 of 15): the hue says where on the wheel a block is and the luminance
 * shades it, so the eight hues do not show as eight flat bands. */
static void make_colours(void)
{
    for (unsigned i = 0; i < 256; i++) {
        unsigned hue = i >> 5;
        unsigned lum = 3 + (unsigned)((sn(i * 3) * 6 + 6 * 128 + 64) >> 7);
        uint32_t c = HSL(hue, 1, lum);
        pal4[i] = (c << 24) | (c << 16) | (c << 8) | c;
    }
}

int main(void)
{
    struct video_info vi;
    sys_video_mode(VIDEO_MODE_320);             /* a byte a pixel, in colour; the BIOS puts the console's mode back */
    if (sys_video_info(&vi) != 0) return 1;
    uint8_t *page[2] = { (uint8_t *)vi.page_addr[0], (uint8_t *)vi.page_addr[1] };
    unsigned cols = vi.width / BLOCK_W, rows = vi.height / BLOCK_H;
    unsigned span = vi.height / BLOCK_W;        /* the screen's height in block widths: the pattern is laid out square */
    unsigned back = 1, t = 0, frames = 0;
    uint32_t t0 = sys_ticks();

    if (cols > MAX_COLS || rows > MAX_ROWS || span > MAX_ROWS || vi.bytes_per_line != STRIDE_L * 4) {
        printf("plasma: unexpected video mode\n");
        return 1;
    }
    make_colours();
    printf("plasma: any key exits\n");
    while (sys_pollchar() < 0) {
        uint32_t *fb = (uint32_t *)page[back];
        for (unsigned x = 0; x < cols; x++) tx[x] = 4 * sn(x * 5 + t);
        for (unsigned s = 0; s < cols + span; s++) {
            txy[s] = 4 * sn(s * 3 + t * 3);
            txmy[s] = 4 * sn((s - span) * 2 + t * 2);
        }
        for (unsigned y = 0; y < rows; y++) {
            uint32_t *row = fb + y * BLOCK_H * STRIDE_L;
            unsigned yw = y * BLOCK_H / BLOCK_W;        /* this row's place, counted in block widths */
            unsigned yf = y * BLOCK_H;                  /* and in quarter widths, for the two terms in y alone */
            unsigned base = 4 * (512 + t + sn(yf * 7 / 4 - t * 2) + sn(yf * 3 / 4 + t));
            const int *px = tx, *pxy = txy + yw, *pxmy = txmy + span - yw;
            for (unsigned x = cols; x--; ) {
                uint32_t q = *(const uint32_t *)((const uint8_t *)pal4 + ((base + *px++ + *pxy++ + *pxmy++) & 0x3fc));
                row[0] = q;
#if BLOCK_H > 1
                row[STRIDE_L] = q;
#endif
#if BLOCK_H > 2
                row[2 * STRIDE_L] = q;
#endif
#if BLOCK_H > 3
                row[3 * STRIDE_L] = q;
#endif
                row++;
            }
        }
        sys_video_set_page((int)back);
        sys_wait_vblank();
        back ^= 1;
        t++;
        frames++;
    }
    uint32_t dt = sys_ticks() - t0;
    sys_video_set_page(0);
    sys_con_clear();
    printf("%u frames in %lu ticks\n", frames, (unsigned long)dt);
    return 0;
}
