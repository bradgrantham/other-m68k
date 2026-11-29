/* record: record from the audio input jack to a WAV file on the card.
 *
 *   record [--rate N] [--time SECONDS] FILE.WAV
 *
 *   record FILE.WAV                 7,850 samples a second, until a key is pressed
 *   record --rate 15700 FILE.WAV    the full rate, a sample every video line
 *   record --time 30 FILE.WAV       stop by itself after 30 seconds
 *
 * The BIOS stores a sample a video line (15,700 a second) in a ring here
 * (audio_in_stream); the loop below takes them out, writes them to the file a card block
 * at a time and shows how loud the input is. At 7,850 a second every other sample is
 * dropped after a low-pass filter (a half-band filter of seven taps), so that what lies
 * between 3.9 and 7.8 kHz does not fold down into the recording at full strength.
 *
 * The file is a WAV of unsigned 8-bit mono samples, which is the form the machine plays
 * (sdplay FILE.WAV) and which a PC reads as it is. Its header is written first with
 * lengths of zero and again at the end with the real ones. The first block carries the 44
 * bytes of header, so that every write is one whole block of the card.
 *
 * There is no gain control: the input takes line level, and a signal past that is cut off
 * at 0 and 255. The level line marks it. The audio output is silent while this records. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "syscalls.h"
#include "hw.h"                                 /* CPU_CLOCK_HZ, VIDEO_NTSC_LINE_CLOCKS */
#include "audioin.h"

#define BLOCK    512                            /* a card block */
#define HEADER   44
#define RING     65536u                         /* four seconds: what may arrive while the card is busy */
#define TAPS     6                              /* samples of history the filter needs */
#define BAR      14                             /* cells of the level bar, 3 dB each */
#define SHOW_EVERY 6                            /* frames between two drawings of the level line */

static uint8_t ring[RING];
static uint8_t in[TAPS + BLOCK];                /* the filter's history, then what was just taken */
static uint8_t out[BLOCK];
static unsigned out_n;
static int fd = -1;
static uint32_t written;                        /* sample bytes handed to the file */

/* the peak, as a distance from 128, that lights each cell of the bar: 3 dB apart, full
 * scale (127) at the right */
static const uint8_t bar_at[BAR] = { 1, 2, 3, 4, 6, 8, 11, 16, 23, 32, 45, 64, 90, 127 };

static void put16(uint8_t *p, unsigned v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v) { put16(p, (unsigned)(v & 0xFFFF)); put16(p + 2, (unsigned)(v >> 16)); }

static void wav_header(uint8_t *h, uint32_t rate, uint32_t bytes)
{
    memcpy(h, "RIFF", 4);      put32(h + 4, 36 + bytes + (bytes & 1));
    memcpy(h + 8, "WAVEfmt ", 8); put32(h + 16, 16);
    put16(h + 20, 1);          put16(h + 22, 1);            /* PCM, one channel */
    put32(h + 24, rate);       put32(h + 28, rate);         /* samples and bytes a second */
    put16(h + 32, 1);          put16(h + 34, 8);            /* bytes a sample, bits a sample */
    memcpy(h + 36, "data", 4); put32(h + 40, bytes);
}

/* Write the block that has gathered in out[]. 0, or -1 when the card took less than all of it. */
static int flush(void)
{
    if (!out_n) return 0;
    int n = sys_write(fd, out_n, out);
    if (n != (int)out_n) return -1;
    out_n = 0;
    return 0;
}

static int put(const uint8_t *p, unsigned n)
{
    while (n) {
        unsigned k = BLOCK - out_n;
        if (k > n) k = n;
        memcpy(out + out_n, p, k);
        out_n += k; p += k; n -= k; written += k;
        if (out_n == BLOCK && flush() < 0) return -1;
    }
    return 0;
}

static void show(uint32_t seconds, int peak, int over)
{
    char bar[BAR + 1];
    for (int i = 0; i < BAR; i++) bar[i] = peak >= bar_at[i] ? '#' : '.';
    bar[BAR] = 0;
    printf("\r%2lu:%02lu  [%s] %s", (unsigned long)(seconds / 60), (unsigned long)(seconds % 60), bar, over ? "too loud" : "        ");
    fflush(stdout);
}

static int usage(void)
{
    printf("usage: record [--rate N] [--time SECONDS] FILE.WAV\n"
           "  N is 7850 (as without --rate) or 15700 samples\n"
           "  a second; without --time, a key stops it\n");
    return 1;
}

int main(int argc, char **argv)
{
    uint32_t line_hz = (CPU_CLOCK_HZ + VIDEO_NTSC_LINE_CLOCKS / 2) / VIDEO_NTSC_LINE_CLOCKS;   /* 15700 */
    uint32_t rate = line_hz / 2, limit = 0;
    const char *path = 0;
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (!strcmp(a, "--rate") && i + 1 < argc) {
            rate = (uint32_t)atol(argv[++i]);
            if (rate != line_hz && rate != line_hz / 2) {
                printf("record: the rate is %lu or %lu samples a second\n", (unsigned long)(line_hz / 2), (unsigned long)line_hz);
                return 1;
            }
        } else if (!strcmp(a, "--time") && i + 1 < argc) {
            limit = (uint32_t)atol(argv[++i]);
            if (!limit) return usage();
        } else if (a[0] == '-' || path) return usage();
        else path = a;
    }
    if (!path) return usage();
    int half = rate != line_hz;

    /* not to drive C:: the flash is programmed with interrupts off, a tenth of a second at a
     * time, and the recording cannot spare them; nor is there room there for much */
    char drive = 0, cwd[128];
    if (path[0] && path[1] == ':') drive = path[0];
    else if (sys_getcwd(sizeof cwd, cwd) > 0) drive = cwd[0];
    if (drive == 'c' || drive == 'C') { printf("record: %s: record to the card, drive D:\n", path); return 1; }

    fd = sys_open(O_WRONLY | O_CREAT | O_TRUNC, path);
    if (fd < 0) { printf("record: cannot make %s (%d)\n", path, fd); return 1; }
    wav_header(out, rate, 0);
    out_n = HEADER;

    memset(in, 128, TAPS);
    int rc = audio_in_stream(ring, RING);
    if (rc < 0) { printf("record: the audio input is busy (%d)\n", rc); sys_close(fd); return 1; }
    printf("Recording %s at %lu samples a second.\n", path, (unsigned long)rate);
    if (limit) printf("It stops after %lu second%s, or sooner at a key.\n", (unsigned long)limit, limit == 1 ? "" : "s");
    else printf("Press a key to stop.\n");

    uint32_t taken = 0, shown = sys_ticks();
    int lo = 128, hi = 128, over = 0, full = 0, hold = 0;
    show(0, 0, 0);
    for (;;) {
        /* an even number at a time, so that the halving keeps its step */
        uint32_t n = audio_in_avail() & ~1u;
        if (n > BLOCK) n = BLOCK;
        if (limit && taken + n > limit * line_hz) n = (limit * line_hz - taken) & ~1u;
        if (n) {
            audio_in_take(in + TAPS, n);
            taken += n;
            for (uint32_t i = 0; i < n; i++) {
                int s = in[TAPS + i];
                if (s < lo) lo = s;
                if (s > hi) hi = s;
            }
            if (half) {
                /* y = (16 x[0] + 9 (x[-1] + x[1]) - (x[-3] + x[3])) / 32 about every other sample */
                uint8_t y[BLOCK / 2];
                const uint8_t *c = in + 3;
                for (uint32_t j = 0; j < n / 2; j++, c += 2) {
                    int v = (16 * c[0] + 9 * (c[-1] + c[1]) - (c[-3] + c[3]) + 16) >> 5;
                    y[j] = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
                }
                rc = put(y, n / 2);
            } else rc = put(in + TAPS, n);
            memmove(in, in + n, TAPS);
            if (rc < 0) { full = 1; break; }
        } else sys_wait_vblank();

        uint32_t now = sys_ticks();
        if (now - shown >= SHOW_EVERY) {
            shown = now;
            int peak = hi - 128 > 128 - lo ? hi - 128 : 128 - lo;
            if (lo == 0 || hi == 255) hold = 10;             /* the mark stays a second */
            if (hold) { hold--; over = 1; }
            show(taken / line_hz, peak, hold > 0);
            lo = hi = 128;
        }
        if (limit && taken >= limit * line_hz) break;
        if (sys_pollchar() >= 0) break;
    }
    uint32_t lost = audio_in_lost();
    audio_in_stop();

    /* what is left of the last block, a pad byte if the length is odd, then the header again */
    if (!full) {
        if (written & 1) { out[out_n++] = 128; }
        if (flush() < 0) full = 1;
    }
    uint8_t h[HEADER];
    wav_header(h, rate, written);
    if (sys_lseek(fd, 0, SEEK_SET) != 0 || sys_write(fd, HEADER, h) != HEADER) { printf("\nrecord: cannot finish the file\n"); sys_close(fd); return 1; }
    sys_close(fd);

    /* the last line takes the level line's place */
    uint32_t tenths = written / (rate / 10);
    char line[80];
    snprintf(line, sizeof line, "%lu.%lu seconds in %s (%lu bytes)", (unsigned long)(tenths / 10), (unsigned long)(tenths % 10), path,
             (unsigned long)(written + (written & 1) + HEADER));
    printf("\r%-32s\n", line);
    if (full) printf("record: the card is full or cannot be written\n");
    if (over) printf("Too loud at times: turn the source down.\n");
    if (lost) printf("%lu samples were lost while the card was busy.\n", (unsigned long)lost);
    return full;
}
