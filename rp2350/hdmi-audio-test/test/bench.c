/* Counts the instructions the firmware's per-line work takes, by running src/scanout.c and
 * what it calls on an emulated Cortex-M3 (the RP2350's Cortex-M33 runs the same Thumb-2
 * code for this).  QEMU with -icount shift=0 advances its clock a nanosecond an
 * instruction, and the board's SysTick timer counts at 25 MHz, so a tick is 40
 * instructions: coarse for one line, exact enough over thousands.
 *
 * Instructions are not clocks.  On a Cortex-M33 a load or a store takes two clocks (one
 * after the first when several follow each other) and a taken branch two or three, so
 * this code runs at about 1.3 to 1.5 clocks an instruction.  The firmware measures the
 * real figure on the board; this is the estimate to compare it with.
 *
 *   make -C rp2350/hdmi-audio-test/test bench      (needs arm-none-eabi-gcc and qemu-system-arm) */
#include <stdint.h>
#include <string.h>
#include "scanout.h"
int sh_printf(const char *, ...);

#define SYST_CSR (*(volatile uint32_t *)0xE000E010)
#define SYST_RVR (*(volatile uint32_t *)0xE000E014)
#define SYST_CVR (*(volatile uint32_t *)0xE000E018)
static inline uint32_t since(uint32_t t) { return (t - SYST_CVR) & 0xffffff; }

static scanout_t sc;
static uint8_t fb[FB_H * FB_W];
static uint8_t rgb[256][3];

/* the firmware's tone, as in src/main.c */
static const int16_t sine48[48] = {
    0, 1069, 2120, 3135, 4096, 4987, 5793, 6499, 7094, 7568, 7913, 8122,
    8192, 8122, 7913, 7568, 7094, 6499, 5793, 4987, 4096, 3135, 2120, 1069,
    0, -1069, -2120, -3135, -4096, -4987, -5793, -6499, -7094, -7568, -7913, -8122,
    -8192, -8122, -7913, -7568, -7094, -6499, -5793, -4987, -4096, -3135, -2120, -1069,
};
static uint32_t tone_pos;
static unsigned tone_i;
static volatile unsigned tone_part;
static void tone(int16_t (*lr)[2], unsigned n)
{
    for (unsigned i = 0; i < n; i++) {
        uint32_t edge = tone_pos < 24000 ? tone_pos : 47999 - tone_pos;
        int32_t s = sine48[tone_i];
        if (edge < 240)
            s = s * (int32_t)edge / 240;
        unsigned part = tone_part;
        lr[i][0] = (int16_t)((part == 0 || part == 1) ? s : 0);
        lr[i][1] = (int16_t)((part == 0 || part == 2) ? s : 0);
        if (++tone_i == 48)
            tone_i = 0;
        if (++tone_pos == 48000) {
            tone_pos = 0;
            tone_part = (part + 1) & 3;
        }
    }
}

int main(void)
{
    enum { FRAMES = 20 };
    static uint64_t ticks[3][3], count[3][3];       /* by kind of line, and no packet / a fixed one / samples */
    static uint32_t longest;
    uint64_t next_ticks = 0, next_count = 0, all = 0, lines = 0;
    const uint32_t *w;
    uint32_t n;

    SYST_RVR = 0xffffff, SYST_CVR = 0, SYST_CSR = 5;
    for (int i = 0; i < 256; i++)
        rgb[i][0] = (uint8_t)i, rgb[i][1] = (uint8_t)(i * 3), rgb[i][2] = (uint8_t)(i * 7);
    for (unsigned i = 0; i < sizeof fb; i++)
        fb[i] = (uint8_t)(i * 31 + (i >> 8));
    scanout_init(&sc, fb, (const uint8_t (*)[3])rgb, tone);
    while (scanout_prepare(&sc))
        ;
    for (unsigned line = 0; line < FRAMES * MODE_V_TOTAL; line++) {
        /* a line goes out: one transfer, or two for an active line */
        do {
            uint32_t t = SYST_CVR;
            scanout_next(&sc, &w, &n);
            next_ticks += since(t), next_count++;
        } while (sc.scan_pixels_next);
        /* and one is prepared in its place */
        unsigned lif = sc.prep_lif;
        uint32_t a0 = sc.tx.n_audio_packets, f0 = sc.tx.n_acr + sc.tx.n_infoframes;
        int converts = lif >= MODE_V_BLANK && ((lif - MODE_V_BLANK) & 1) == 0;
        uint32_t t = SYST_CVR;
        scanout_prepare(&sc);
        uint32_t d = since(t);
        int kind = lif < MODE_V_BLANK ? 0 : converts ? 2 : 1;
        int pkt = sc.tx.n_audio_packets != a0 ? 2 : (sc.tx.n_acr + sc.tx.n_infoframes) != f0 ? 1 : 0;
        ticks[kind][pkt] += d, count[kind][pkt]++;
        if (d > longest)
            longest = d;
        all += d, lines++;
    }
    static const char *const kinds[3] = { "blanking line", "active line, row already converted", "active line, row converted" };
    static const char *const pkts[3] = { "no packet", "a clock packet or InfoFrame", "four samples" };
    sh_printf("instructions to prepare a line (averages over %d frames)\n", FRAMES);
    for (int k = 0; k < 3; k++)
        for (int p = 0; p < 3; p++)
            if (count[k][p])
                sh_printf("  %-36s %-28s %5lu   (%lu lines a second)\n", kinds[k], pkts[p],
                          (unsigned long)(ticks[k][p] * 40 / count[k][p]), (unsigned long)(count[k][p] * 60 / FRAMES));
    sh_printf("  longest single line about %lu\n", (unsigned long)longest * 40);
    sh_printf("preparing: %lu instructions a line on average, %lu a second\n",
              (unsigned long)(all * 40 / lines), (unsigned long)(all * 40 * 60 / FRAMES));
    sh_printf("handing over (scanout_next): %lu instructions a call, %lu calls a second, %lu a second\n",
              (unsigned long)(next_ticks * 40 / next_count), (unsigned long)(next_count * 60 / FRAMES),
              (unsigned long)(next_ticks * 40 * 60 / FRAMES));
    sh_printf("late %lu, jumps %lu (both should be 0)\n", (unsigned long)sc.late, (unsigned long)sc.skipped);
    return 0;
}
