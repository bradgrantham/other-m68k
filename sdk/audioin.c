/* audioin.c: recording from the audio input of board revision 2 (see audioin.h and the
 * spec's audio_in).
 *
 * While AUDCTL.REC is set (sys_audio_rec), CPLD2 runs one conversion a video line: it lets
 * a ramp rise and the AUDIO register counts fast clocks until a comparator says the ramp
 * has passed the input. The register is not cleared between conversions, so each line it
 * is further on by that line's count. The callback below runs in the line interrupt, after
 * the conversion is over: it reads the register, subtracts the last reading (the
 * arithmetic is modulo 256, as the register's is) and looks the count up in
 * audio_in_sample[], which tools/gen.py makes from the ramp's parts. */
#include "syscalls.h"
#include "hw.h"
#include "audio_in.h"
#include "audioin.h"

static uint8_t *dst;
static uint32_t want;
static volatile uint32_t got;
static uint8_t last, primed;

static void line(void)
{
    uint8_t now = (uint8_t)IO_AUDIO;
    uint8_t count = (uint8_t)(now - last);
    last = now;
    if (!primed) { primed = 1; return; }            /* the first reading has none before it */
    if (got < want) dst[got++] = audio_in_sample[count];
}

int audio_in_start(uint8_t *buf, uint32_t n)
{
    dst = buf; want = n; got = 0; primed = 0;
    int rc = sys_audio_rec(1);
    if (rc < 0) return rc;
    sys_set_audio_cb((void *)line);
    return 0;
}

uint32_t audio_in_count(void)
{
    return got;
}

uint32_t audio_in_stop(void)
{
    sys_set_audio_cb(0);
    sys_audio_rec(0);
    return got;
}
