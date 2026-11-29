/* memtest.c -- memcpy and memmove as a program built with the SDK gets them, at every
 * alignment of the two pointers and at lengths on both sides of 65,536. newlib's own
 * memcpy for the 68000 counts its byte loop in 16 bits, so from a pointer that is not on a
 * multiple of 4 it copied only the length modulo 65,536; the SDK's start-up object carries
 * the BIOS's routines in its place (sdk/crt0.S, fw/memops.S), and this is their test.
 * Each case is checked a byte at a time by loops written here, with 16 bytes either side
 * of the destination watched as well. Prints one line a group and a line of timings. */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "syscalls.h"

#define N     80000u
#define GUARD 16u
#define FILL  0xEEu

static uint32_t src_w[(N + 64) / 4], dst_w[(N + 64) / 4];
#define SRC ((uint8_t *)src_w)
#define DST ((uint8_t *)dst_w)

static unsigned shown;

static void wrong(const char *what, uint32_t n, unsigned d, unsigned s, const char *why, uint32_t at)
{
    if (shown++ < 8) printf("  %s n=%lu dst+%u src+%u: %s at %lu\n", what, (unsigned long)n, d, s, why, (unsigned long)at);
}

/* 0 if DST holds FILL except for n bytes at `to`, which equal the n bytes at `from` */
static int same(const char *what, const uint8_t *to, const uint8_t *from, uint32_t n, unsigned d, unsigned s)
{
    const uint8_t *p = to, *q = from;
    uint32_t i;
    for (i = 0; i < n; i++)
        if (*p++ != *q++) { wrong(what, n, d, s, "byte differs", i); return 1; }
    for (i = 1; i <= GUARD; i++)
        if (to[-(int32_t)i] != FILL) { wrong(what, n, d, s, "wrote before the start", i); return 1; }
    for (i = 0; i < GUARD; i++)
        if (to[n + i] != FILL) { wrong(what, n, d, s, "wrote past the end", i); return 1; }
    return 0;
}

static void fill_dst(void)
{
    uint32_t *p = dst_w, *e = dst_w + sizeof dst_w / 4;
    while (p < e) *p++ = FILL * 0x01010101u;
}

static void copy_src_to_dst(void)
{
    uint32_t *p = dst_w, *q = src_w, *e = dst_w + sizeof dst_w / 4;
    while (p < e) *p++ = *q++;
}

int main(void)
{
    static const uint32_t big[] = { 65535, 65536, 65537, 76800 };
    static const int32_t shift[] = { 1, 2, 3, 4, 16, 1000, -1, -2, -3, -4, -16, -1000 };
    static const uint32_t mlen[] = { 1, 15, 16, 17, 40, 66000 };
    unsigned cases = 0, bad = 0, d, s, k, j;
    uint32_t n, i, t0, t1, t2, t3;

    for (i = 0; i < N + 64; i++) SRC[i] = (uint8_t)(i + (i >> 8) * 3u + (i >> 16) * 7u + 1u);

    /* memcpy: short lengths, every pair of alignments */
    for (d = 0; d < 4; d++)
        for (s = 0; s < 4; s++) {
            fill_dst();
            for (n = 0; n <= 40; n++) {
                uint8_t *to = DST + 32 + d + n * 64;
                cases++;
                if (memcpy(to, SRC + s + n, n) != to) { wrong("memcpy", n, d, s, "return value", 0); bad++; continue; }
                bad += same("memcpy", to, SRC + s + n, n, d, s);
            }
        }
    /* long ones */
    for (k = 0; k < sizeof big / sizeof big[0]; k++)
        for (d = 0; d < 4; d++)
            for (s = 0; s < 4; s++) {
                uint8_t *to = DST + 32 + d;
                n = big[k];
                fill_dst();
                cases++;
                if (memcpy(to, SRC + s, n) != to) { wrong("memcpy", n, d, s, "return value", 0); bad++; continue; }
                bad += same("memcpy", to, SRC + s, n, d, s);
            }
    printf("memcpy: %u cases, %u wrong\n", cases, bad);

    /* memmove inside one buffer, both directions, the two blocks overlapping (and not, for
     * the short ones); what is outside the destination must be left as it was */
    cases = 0;
    shown = 0;
    {
        unsigned mbad = 0;
        for (k = 0; k < sizeof mlen / sizeof mlen[0]; k++)
            for (j = 0; j < sizeof shift / sizeof shift[0]; j++)
                for (s = 0; s < 2; s++) {
                    uint8_t *from = DST + 2000 + s, *to = from + shift[j];
                    const uint8_t *was = SRC + 2000 + s;        /* what `from` held */
                    const uint8_t *p, *q;
                    int fail = 0;
                    n = mlen[k];
                    if (n > 40 && (shift[j] == 3 || shift[j] == -3 || shift[j] == 16 || shift[j] == -16)) continue;
                    copy_src_to_dst();
                    cases++;
                    if (memmove(to, from, n) != to) { wrong("memmove", n, (unsigned)shift[j], s, "return value", 0); mbad++; continue; }
                    for (i = 0, p = to, q = was; i < n; i++)
                        if (*p++ != *q++) { wrong("memmove", n, (unsigned)shift[j], s, "byte differs", i); fail = 1; break; }
                    for (i = 1; i <= GUARD && !fail; i++)
                        if (to[-(int32_t)i] != (to - DST + SRC)[-(int32_t)i]) { wrong("memmove", n, (unsigned)shift[j], s, "wrote before the start", i); fail = 1; }
                    for (i = 0; i < GUARD && !fail; i++)
                        if (to[n + i] != (to - DST + SRC)[n + i]) { wrong("memmove", n, (unsigned)shift[j], s, "wrote past the end", i); fail = 1; }
                    mbad += fail;
                }
        printf("memmove: %u cases, %u wrong\n", cases, mbad);
        bad += mbad;
    }

    /* how long a page takes (frames for 20 copies of 76,800 bytes): both pointers on a
     * multiple of 4, both 2 past one, and one of them odd */
    t0 = sys_ticks();
    for (k = 0; k < 20; k++) memcpy(DST, SRC, 76800);
    t1 = sys_ticks();
    for (k = 0; k < 20; k++) memcpy(DST + 2, SRC + 2, 76800);
    t2 = sys_ticks();
    for (k = 0; k < 20; k++) memcpy(DST + 1, SRC, 76800);
    t3 = sys_ticks();
    printf("20 pages: %lu, %lu, %lu frames\n", (unsigned long)(t1 - t0), (unsigned long)(t2 - t1), (unsigned long)(t3 - t2));
    printf(bad ? "memtest: FAILED\n" : "memtest: all right\n");
    return bad != 0;
}
