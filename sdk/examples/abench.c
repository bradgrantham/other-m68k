/* abench: how much CPU the HSYNC audio paths leave for the program (spec rev 6).
 * Counts iterations of a fixed loop over a few VBLANK ticks for: no audio; an empty
 * callback; a C callback that writes a sample to IO_AUDIO and pops the next from a ring;
 * the same in asm; and the BIOS stream (irq_hsync.S fast path) playing three queued
 * 512-byte buffers. The stream case runs over 5 ticks = 1310 lines, inside the 1536
 * queued bytes, so nothing else touches the BIOS during the window. */
#include <stdio.h>
#include <stdint.h>
#include "syscalls.h"
#include "hw.h"

#define TICKS 12
#define LINES_PER_TICK 262                   /* NTSC */

static uint8_t buf[4096];
static volatile uint32_t samples;
uint16_t ab_idx;

static void cb_empty(void) { }

/* Both callbacks write first and fetch afterwards: the sample for this line was fetched on
 * the line before. A write to AUDIO has to land in the 100 clocks between two of the
 * hardware's counts or it waits for the next gap (up to 128 clocks); the gap is placed where
 * a callback's first instruction falls, and a write made after some work would miss it. */
uint16_t ab_next = 128;

static void cb_c(void)
{
    IO_AUDIO = ab_next;
    ab_next = buf[ab_idx++ & 4095];
    samples++;
}

/* d0/d1/a0/a1 may be used freely: the BIOS saves what the call clobbers. */
__asm__(
"    .text\n"
"    .globl cb_asm\n"
"cb_asm:\n"
"    move.w  ab_next,0xF0000A\n"
"    move.w  ab_idx,%d0\n"
"    addq.w  #1,ab_idx\n"
"    and.w   #4095,%d0\n"
"    lea     buf,%a0\n"
"    moveq   #0,%d1\n"
"    move.b  (%a0,%d0.w),%d1\n"
"    move.w  %d1,ab_next\n"
"    rts\n");
extern void cb_asm(void);

static uint32_t measure(int ticks)
{
    uint32_t t0 = sys_ticks(), n = 0;
    while (sys_ticks() == t0) ;
    t0 = sys_ticks();
    while (sys_ticks() - t0 < (uint32_t)ticks) {
        for (int i = 0; i < 64; i++) buf[(n + i) & 4095] += (uint8_t)i;   /* touch memory, a little arithmetic */
        n++;
    }
    return n;
}

static void report(const char *name, uint32_t base, uint32_t r)
{
    uint32_t lost = base - r;
    uint32_t permille = (uint32_t)((uint64_t)lost * 1000 / base);
    uint32_t clocks = (uint32_t)((uint64_t)lost * VIDEO_NTSC_LINE_CLOCKS * 10 / base);
    printf("%s: %lu iterations (%lu.%lu%% left), %lu.%lu clocks per line\n", name, (unsigned long)r,
           (unsigned long)((1000 - permille) / 10), (unsigned long)((1000 - permille) % 10),
           (unsigned long)(clocks / 10), (unsigned long)(clocks % 10));
}

int main(void)
{
    for (int i = 0; i < 4096; i++) buf[i] = (uint8_t)(i * 37);
    sys_set_audio_cb(0);
    uint32_t base = measure(TICKS);
    printf("no audio      : %lu iterations / %d ticks (100.0%%)\n", (unsigned long)base, TICKS);
    struct { const char *name; void (*fn)(void); } cases[] = {
        { "empty callback", cb_empty }, { "C callback    ", cb_c }, { "asm callback  ", cb_asm } };
    for (unsigned k = 0; k < 3; k++) {
        samples = 0;
        sys_set_audio_cb(cases[k].fn);
        uint32_t r = measure(TICKS);
        sys_set_audio_cb(0);
        report(cases[k].name, base, r);
    }
    /* BIOS stream: queue all three buffers of silence, measure while the fast
     * handler plays them (5 ticks fit inside the 1536 queued lines), then let it finish. */
    uint32_t base5 = measure(5);
    uint8_t *b = sys_audio_start(AUDIO_BUF_MAX);
    for (int k = 0; k < AUDIO_NBUF && b; k++) {
        for (int i = 0; i < AUDIO_BUF_MAX; i++) b[i] = 128;
        b = sys_audio_next(b, 0);                /* the last hand-in returns NULL: none free */
    }
    uint32_t r = measure(5);
    report("BIOS stream   ", base5, r);
    sys_audio_last(0, 1);
    return 0;
}
