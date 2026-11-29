/* sdplay: stream a sound file from the SD card through the audio hand-off API.
 *
 *   sdplay FILE.WAV          a WAV of unsigned 8-bit mono samples at 15700 or 7850 a second
 *                            (within 3 %), which is what `record` writes; the file says
 *                            which rate it is
 *   sdplay FILE.PCM          a file with no header: unsigned 8-bit samples at the line rate
 *                            (15700 Hz), which is what the audio stream takes
 *   sdplay -half FILE.PCM    the same at half the line rate (7850 Hz): each sample is
 *                            played for two lines
 *   (-pcm is accepted and does nothing: it was the switch for sample files while the
 *   board played bit patterns)
 *
 * A file is a WAV if it begins RIFF....WAVE; its chunks are walked to "fmt " and "data",
 * and only the data chunk is played. Anything else is played from its first byte.
 *
 * At the full rate the file is read straight into the BIOS buffer (sys_read accepts a buffer
 * the program holds from audio_start/audio_next as its destination, spec rev 8).
 *
 * Reads 512-byte buffers with sys_read and hands them to sys_audio_next (blocking), so the
 * BIOS paces the program to the line rate. At the end it reports how long the stream took
 * against the ideal (bytes / line rate): any excess is time the hardware spent repeating a
 * sample because the card could not keep up (an underrun also switches the HSYNC interrupt
 * off until the next buffer is handed in, so the excess is a direct measure). It also shows
 * how much of the wall time was spent inside the blocking audio_next, which is the CPU left
 * over for other work. */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "syscalls.h"
#include "hw.h"                                 /* CPU_CLOCK_HZ, VIDEO_NTSC_LINE_CLOCKS */

#define BUFSIZE AUDIO_BUF_MAX           /* 512 bytes = 33 ms */

static uint8_t pcm[BUFSIZE / 2];

static uint32_t get32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static unsigned get16(const uint8_t *p) { return p[0] | (unsigned)p[1] << 8; }
static int near(uint32_t rate, uint32_t want) { return rate >= want - want / 32 && rate <= want + want / 32; }

/* If fd is a WAV: leave it at the first sample, set *left to the number of samples and
 * *half for the lower rate, and return 1. 0 for a file that is not a WAV (left at its
 * start), -1 with a message for a WAV this cannot play. */
static int wav_open(int fd, const char *path, uint32_t line_hz, uint32_t *left, int *half)
{
    uint8_t h[16];
    int have_fmt = 0;
    if (sys_read(fd, 12, h) != 12 || memcmp(h, "RIFF", 4) || memcmp(h + 8, "WAVE", 4)) {
        sys_lseek(fd, 0, SEEK_SET);
        return 0;
    }
    for (;;) {
        if (sys_read(fd, 8, h) != 8) { printf("sdplay: %s: no samples in this WAV\n", path); return -1; }
        uint32_t size = get32(h + 4);
        if (!memcmp(h, "data", 4)) {
            if (!have_fmt) { printf("sdplay: %s: no format in this WAV\n", path); return -1; }
            *left = size;
            return 1;
        }
        if (!memcmp(h, "fmt ", 4) && size >= 16) {
            if (sys_read(fd, 16, h) != 16) return -1;
            uint32_t rate = get32(h + 4);
            if (get16(h) != 1 || get16(h + 2) != 1 || get16(h + 14) != 8) {
                printf("sdplay: %s: only 8-bit mono WAV files play\n", path);
                return -1;
            }
            if (near(rate, line_hz)) *half = 0;
            else if (near(rate, line_hz / 2)) *half = 1;
            else {
                printf("sdplay: %s is at %lu samples a second\nsdplay: it plays %lu and %lu\n", path, (unsigned long)rate,
                       (unsigned long)line_hz, (unsigned long)(line_hz / 2));
                return -1;
            }
            have_fmt = 1;
            size -= 16;
        }
        if (sys_lseek(fd, (int)(size + (size & 1)), SEEK_CUR) < 0) return -1;      /* chunks are padded to even */
    }
}

int main(int argc, char **argv)
{
    int half = 0;
    const char *path = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-pcm")) ;                 /* the only form there is now */
        else if (!strcmp(argv[i], "-half")) half = 1;
        else path = argv[i];
    }
    if (!path) { printf("usage: sdplay [-half] FILE\n"); return 1; }

    uint32_t tps = 60;
    uint32_t line_hz = (CPU_CLOCK_HZ + VIDEO_NTSC_LINE_CLOCKS / 2) / VIDEO_NTSC_LINE_CLOCKS;   /* 15700 */

    int fd = sys_open(O_RDONLY, path);
    if (fd < 0) { printf("sdplay: cannot open %s (%d)\n", path, fd); return 1; }
    uint32_t left = 0xFFFFFFFFu;                    /* samples still to read: all of a file with no header */
    if (wav_open(fd, path, line_hz, &left, &half) < 0) { sys_close(fd); return 1; }

    uint8_t *buf = sys_audio_start(BUFSIZE);
    if (!buf) { printf("sdplay: audio_start failed\n"); return 1; }

    uint32_t bytes = 0, t0 = sys_ticks(), wait_ticks = 0;
    int n;
    for (;;) {
        unsigned want = half ? BUFSIZE / 2 : BUFSIZE;
        if (want > left) want = (unsigned)left;
        if (!want) { n = 0; break; }
        if (half) {
            n = sys_read(fd, want, pcm);
            if (n > 0) {
                if (n < BUFSIZE / 2) memset(pcm + n, 128, BUFSIZE / 2 - n);
                for (int i = 0; i < BUFSIZE / 2; i++) buf[2 * i] = buf[2 * i + 1] = pcm[i];
            }
        } else {
            n = sys_read(fd, want, buf);            /* straight into the BIOS buffer */
            if (n > 0 && n < BUFSIZE) memset(buf + n, 128, BUFSIZE - n);
        }
        if (n <= 0) break;
        left -= (uint32_t)n;
        bytes += BUFSIZE;
        uint32_t tw = sys_ticks();
        buf = sys_audio_next(buf, 1);            /* blocks until a buffer is free */
        wait_ticks += sys_ticks() - tw;
        if (!buf) { printf("sdplay: audio_next failed\n"); break; }
        if (sys_pollchar() >= 0) { printf("stopped\n"); break; }
    }
    sys_audio_last(0, 1);
    uint32_t ticks = sys_ticks() - t0;
    sys_close(fd);

    uint32_t ideal_ms = (uint32_t)((uint64_t)bytes * 1000 / line_hz);
    uint32_t took_ms = ticks * 1000 / tps;
    printf("%lu bytes, ideal %lu ms, took %lu ms (%s%lu ms)\n%lu%% of the time waiting in audio_next\n",
           (unsigned long)bytes, (unsigned long)ideal_ms, (unsigned long)took_ms,
           took_ms >= ideal_ms ? "+" : "-",
           (unsigned long)(took_ms >= ideal_ms ? took_ms - ideal_ms : ideal_ms - took_ms),
           (unsigned long)(ticks ? wait_ticks * 100 / ticks : 0));
    if (n < 0) printf("sdplay: read error %d\n", n);
    return 0;
}
