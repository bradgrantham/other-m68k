/* sdplay: stream a sound file from the SD card through the audio hand-off API.
 *
 *   sdplay FILE.PCM          unsigned 8-bit PCM at the line rate (15700 Hz), which is what
 *                            the audio stream takes
 *   sdplay -half FILE.PCM    unsigned 8-bit PCM at half the line rate (7850 Hz): each
 *                            sample is played for two lines
 *   (-pcm is accepted and does nothing: it was the switch for sample files while the
 *   board played bit patterns)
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

    uint8_t *buf = sys_audio_start(BUFSIZE);
    if (!buf) { printf("sdplay: audio_start failed\n"); return 1; }

    uint32_t bytes = 0, t0 = sys_ticks(), wait_ticks = 0;
    int n;
    for (;;) {
        if (half) {
            n = sys_read(fd, BUFSIZE / 2, pcm);
            if (n > 0) {
                if (n < BUFSIZE / 2) memset(pcm + n, 128, BUFSIZE / 2 - n);
                for (int i = 0; i < BUFSIZE / 2; i++) buf[2 * i] = buf[2 * i + 1] = pcm[i];
            }
        } else {
            n = sys_read(fd, BUFSIZE, buf);         /* straight into the BIOS buffer */
            if (n > 0 && n < BUFSIZE) memset(buf + n, 128, BUFSIZE - n);
        }
        if (n <= 0) break;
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
    printf("%lu bytes, ideal %lu ms, took %lu ms (%s%lu ms), %lu%% of the time waiting in audio_next\n",
           (unsigned long)bytes, (unsigned long)ideal_ms, (unsigned long)took_ms,
           took_ms >= ideal_ms ? "+" : "-",
           (unsigned long)(took_ms >= ideal_ms ? took_ms - ideal_ms : ideal_ms - took_ms),
           (unsigned long)(ticks ? wait_ticks * 100 / ticks : 0));
    if (n < 0) printf("sdplay: read error %d\n", n);
    return 0;
}
