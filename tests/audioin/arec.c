/* arec SECONDS FILE: record from the audio input into memory and write the samples to a
 * file. A fixture of this test, not one of the machine's programs: it shows the least a
 * recorder has to do (sdk/audioin.h) and gives run.sh something to measure. */
#include <stdio.h>
#include <stdlib.h>
#include "syscalls.h"
#include "hw.h"
#include "audioin.h"

int main(int argc, char **argv)
{
    unsigned secs = argc > 1 ? (unsigned)atoi(argv[1]) : 2;
    const char *path = argc > 2 ? argv[2] : "D:REC.PCM";
    uint32_t n = (uint32_t)(secs * (CPU_CLOCK_HZ / VIDEO_NTSC_LINE_CLOCKS));
    uint8_t *buf = malloc(n);
    if (!buf) { printf("arec: no memory for %lu samples\n", (unsigned long)n); return 1; }
    int rc = audio_in_start(buf, n);
    if (rc) { printf("arec: cannot record (%d)\n", rc); return 1; }
    while (audio_in_count() < n) sys_wait_vblank();
    audio_in_stop();
    FILE *f = fopen(path, "wb");
    if (!f || fwrite(buf, 1, n, f) != n || fclose(f)) { printf("arec: cannot write %s\n", path); return 1; }
    printf("arec: %lu samples in %s\n", (unsigned long)n, path);
    return 0;
}
