/* audioin.c: recording from the audio input of board revision 2 (see audioin.h and the
 * spec's audio_in).
 *
 * The BIOS does the work (sys_audio_rec_start): while it records, its line interrupt reads
 * the AUDIO register after each line's conversion and stores the sample that the count
 * stands for in the buffer given here, which may be a ring. What is here keeps track of how
 * much of a ring the program has taken. */
#include <string.h>
#include "syscalls.h"
#include "audioin.h"

static uint8_t *ring;
static uint32_t ring_size, taken, rd, lost;

int audio_in_start(uint8_t *buf, uint32_t n)
{
    ring = 0;
    return sys_audio_rec_start(buf, n, 0);
}

uint32_t audio_in_count(void)
{
    return sys_audio_rec_count();
}

uint32_t audio_in_stop(void)
{
    uint32_t n = sys_audio_rec_count();
    sys_audio_rec(0);
    return n;
}

int audio_in_stream(uint8_t *buf, uint32_t size)
{
    int rc = sys_audio_rec_start(buf, size, 1);
    if (rc < 0) return rc;
    ring = buf; ring_size = size; taken = rd = lost = 0;
    return 0;
}

/* Samples stored and not yet taken. More than the ring holds means the oldest have been
 * overwritten: they are counted as lost and the reading begins again from the newest. */
uint32_t audio_in_avail(void)
{
    if (!ring) return 0;
    uint32_t stored = sys_audio_rec_count(), have = stored - taken;
    if (have > ring_size) {
        lost += have;
        taken = stored;
        rd = stored % ring_size;
        have = 0;
    }
    return have;
}

uint32_t audio_in_take(uint8_t *dst, uint32_t max)
{
    uint32_t n = audio_in_avail();
    if (n > max) n = max;
    uint32_t first = ring_size - rd;
    if (first > n) first = n;
    memcpy(dst, ring + rd, first);
    memcpy(dst + first, ring, n - first);
    rd += n;
    if (rd >= ring_size) rd -= ring_size;
    taken += n;
    return n;
}

uint32_t audio_in_lost(void)
{
    return lost;
}
